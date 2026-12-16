/*
mp3_me_psp.c - the music's MP3 decoded by the PSP's Media Engine

libmpg123 decoded it on the CPU, which the PSP has only one of: a slice of
every frame, and a step of the physics now and then made late by it. The
Media Engine (sceAudiocodec) decodes one MP3 frame per call instead; this
file finds the frames itself (their headers give their sizes), which also
makes seeking a lookup.

One stream at a time (the music). The song comes either from memory
(mp3_player.c read it whole, the menu's music) or streamed from a file:
the file's frames are read through a small window (32 KB, about 5 seconds
of a 128 kbps song), so a 5 MB song no longer takes 5 MB of RAM, which a
PSP-1000 doesn't have to spare. The PCM always comes out stereo 16 bit.
*/
#include <pspkernel.h>
#include <pspaudiocodec.h>
#include <psputility.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>

#include "psp_port.h"
#include "mp3_me_psp.h"
#include "me_mist_psp.h"

#define MAX_FRAME_BYTES 2048
#define MAX_FRAME_SAMPLES 1152

static unsigned long codec[65] __attribute__(( aligned( 64 )));
static bool codec_ready;

static const u8 *song;
static size_t song_size;

// streaming mode: the song stays on the memory stick, read through this
#define WIN_SIZE ( 32 * 1024 )
static FILE *sfile;      // the open song, when streaming
static size_t sfile_size;
static u8 *win;          // WIN_SIZE bytes read around the current position
static size_t win_off;   // the file offset win[0] came from
static size_t win_len;   // valid bytes in win

// the file bytes at off..off+need through the window, or NULL at EOF/error
static const u8 *win_get( size_t off, size_t need )
{
	if( off >= win_off && off + need <= win_off + win_len )
		return win + ( off - win_off );
	if( !sfile || fseek( sfile, (long)off, SEEK_SET ) != 0 )
		return NULL;
	win_off = off;
	win_len = fread( win, 1, WIN_SIZE, sfile );
	if( win_len < need )
		return NULL;
	return win;
}

static u32 *frames;      // where each frame starts
static int num_frames;
static int frame_samples; // per frame: 1152 (MPEG 1) or 576 (MPEG 2, 2.5)
static int sample_rate;

static int next_frame;   // the next one to decode
static u8 *in_buf;       // a frame, aligned for the ME
static s16 *pcm;         // its samples, stereo
static int pcm_count;    // samples (stereo pairs) in pcm
static int pcm_pos;      // ... already handed out

static const u16 bitrates[2][16] = {
	{ 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 }, // MPEG 1
	{ 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 },     // MPEG 2, 2.5
};
static const u16 rates[3] = { 44100, 48000, 32000 };

// a layer III frame header at p: its size in bytes, 0 if it isn't one
static int MP3_FrameSize( const u8 *p, int *rate, int *samples )
{
	int version, layer, br, sr, pad, mpeg1;

	if( p[0] != 0xff || ( p[1] & 0xe0 ) != 0xe0 )
		return 0;
	version = ( p[1] >> 3 ) & 3; // 3 MPEG 1, 2 MPEG 2, 0 MPEG 2.5
	layer = ( p[1] >> 1 ) & 3;   // 1 layer III
	br = p[2] >> 4;
	sr = ( p[2] >> 2 ) & 3;
	pad = ( p[2] >> 1 ) & 1;
	if( version == 1 || layer != 1 || br == 0 || br == 15 || sr == 3 )
		return 0;

	mpeg1 = version == 3;
	*rate = rates[sr] >> ( mpeg1 ? 0 : version == 2 ? 1 : 2 );
	*samples = mpeg1 ? 1152 : 576;
	return ( mpeg1 ? 144 : 72 ) * bitrates[mpeg1 ? 0 : 1][br] * 1000 / *rate + pad;
}

static bool ME_Init( void )
{
	int ret;

	if( codec_ready )
		return true;

	// already loaded is fine too
	ret = sceUtilityLoadModule( PSP_MODULE_AV_AVCODEC );
	if( ret < 0 && ret != (int)0x80111102 )
		psp_log( "mp3: avcodec module: %08x\n", ret );

	memset( codec, 0, sizeof( codec ));
	if(( ret = sceAudiocodecCheckNeedMem( codec, PSP_CODEC_MP3 )) < 0
		|| ( ret = sceAudiocodecGetEDRAM( codec, PSP_CODEC_MP3 )) < 0
		|| ( ret = sceAudiocodecInit( codec, PSP_CODEC_MP3 )) < 0 )
	{
		psp_log( "mp3: the Media Engine decoder didn't start (%08x), using the CPU\n", ret );
		return false;
	}

	in_buf = memalign( 64, MAX_FRAME_BYTES );
	pcm = memalign( 64, MAX_FRAME_SAMPLES * 4 );
	if( !in_buf || !pcm )
		return false;

	codec_ready = true;
	return true;
}

// the same scan as me_mp3_open, but the frames read through the window:
// the song never sits whole in RAM
bool me_mp3_open_file( const char *path, int *rate, int *channels )
{
	size_t pos = 0;
	int cap = 0;

	me_mp3_close();
	if( !ME_Init())
		return false;

	sfile = fopen( path, "rb" );
	if( !sfile )
		return false;
	fseek( sfile, 0, SEEK_END );
	long n = ftell( sfile );
	fseek( sfile, 0, SEEK_SET );
	if( n <= 0 )
	{
		fclose( sfile );
		sfile = NULL;
		return false;
	}
	sfile_size = (size_t)n;

	win = memalign( 64, WIN_SIZE );
	if( !win )
	{
		fclose( sfile );
		sfile = NULL;
		return false;
	}
	win_off = win_len = 0;

	// an ID3v2 tag first: its size is in 7 bit bytes
	const u8 *head = win_get( 0, 10 );
	if( head && !memcmp( head, "ID3", 3 ))
		pos = 10 + (( head[6] & 0x7f ) << 21 | ( head[7] & 0x7f ) << 14 | ( head[8] & 0x7f ) << 7 | ( head[9] & 0x7f ));

	// every frame, by its header; between frames (junk, tags) one byte at a time
	sample_rate = 0;
	while( pos + 4 <= sfile_size )
	{
		const u8 *p = win_get( pos, 4 );
		if( !p )
			break;
		int fr, fs, m = MP3_FrameSize( p, &fr, &fs );

		if( !m || m > MAX_FRAME_BYTES || pos + m > sfile_size || ( sample_rate && fr != sample_rate ))
		{
			pos++;
			continue;
		}
		// the whole frame has to be in the window to record it (it fits:
		// the window is much bigger than any frame)
		if( !win_get( pos, m ))
			break;
		if( num_frames == cap )
		{
			cap = cap ? cap * 2 : 4096;
			frames = realloc( frames, cap * sizeof( *frames ));
			if( !frames )
				return false;
		}
		frames[num_frames++] = (u32)pos;
		sample_rate = fr;
		frame_samples = fs;
		pos += m;
	}

	if( !num_frames )
	{
		psp_log( "mp3: no frames found\n" );
		return false;
	}

	next_frame = 0;
	pcm_count = pcm_pos = 0;
	*rate = sample_rate;
	*channels = 2;
	return true;
}

bool me_mp3_open( const void *data, size_t size, int *rate, int *channels )
{
	size_t pos = 0;
	int cap = 0;

	me_mp3_close();
	if( !ME_Init())
		return false;

	song = data;
	song_size = size;

	// an ID3v2 tag first: its size is in 7 bit bytes
	if( size > 10 && !memcmp( song, "ID3", 3 ))
		pos = 10 + (( song[6] & 0x7f ) << 21 | ( song[7] & 0x7f ) << 14 | ( song[8] & 0x7f ) << 7 | ( song[9] & 0x7f ));

	// every frame, by its header; between frames (junk, tags) one byte at a time
	sample_rate = 0;
	while( pos + 4 <= size )
	{
		int fr, fs, n = MP3_FrameSize( song + pos, &fr, &fs );

		if( !n || pos + n > size || n > MAX_FRAME_BYTES || ( sample_rate && fr != sample_rate ))
		{
			pos++;
			continue;
		}
		if( num_frames == cap )
		{
			cap = cap ? cap * 2 : 4096;
			frames = realloc( frames, cap * sizeof( *frames ));
			if( !frames )
				return false;
		}
		frames[num_frames++] = pos;
		sample_rate = fr;
		frame_samples = fs;
		pos += n;
	}

	if( !num_frames )
	{
		psp_log( "mp3: no frames found\n" );
		return false;
	}

	next_frame = 0;
	pcm_count = pcm_pos = 0;
	*rate = sample_rate;
	*channels = 2;
	return true;
}

// the next frame into pcm; false at the end
static bool ME_DecodeFrame( void )
{
	int rate, samples, n;

	if( next_frame >= num_frames )
		return false;

	// streaming: the frame comes from the file through the window
	size_t off = frames[next_frame++];
	const u8 *p = sfile ? win_get( off, 4 ) : song + off;
	if( !p )
		return false;
	n = MP3_FrameSize( p, &rate, &samples );
	if( sfile )
	{
		p = win_get( off, n );
		if( !p )
			return false;
	}
	else
	{
		p = song + off;
	}
	memcpy( in_buf, p, n );
	sceKernelDcacheWritebackInvalidateRange( in_buf, MAX_FRAME_BYTES );
	sceKernelDcacheWritebackInvalidateRange( pcm, MAX_FRAME_SAMPLES * 4 );

	codec[6] = (unsigned long)in_buf;
	codec[7] = codec[10] = n;
	codec[8] = (unsigned long)pcm;
	codec[9] = samples * 4;
	psp_me_lock();
	int dec_ret = sceAudiocodecDecode( codec, PSP_CODEC_MP3 );
	psp_me_unlock();
	if( dec_ret < 0 )
	{
		// a bad frame: silence instead of stopping the song
		memset( pcm, 0, samples * 4 );
	}
	sceKernelDcacheInvalidateRange( pcm, MAX_FRAME_SAMPLES * 4 );

	pcm_count = samples;
	pcm_pos = 0;
	return true;
}

size_t me_mp3_read( void *out, size_t bytes )
{
	size_t done = 0;
	u8 *dst = out;

	while( done + 4 <= bytes )
	{
		int n;

		if( pcm_pos >= pcm_count && !ME_DecodeFrame())
			break;

		n = pcm_count - pcm_pos;
		if( n > (int)(( bytes - done ) / 4 ))
			n = ( bytes - done ) / 4;
		memcpy( dst + done, pcm + pcm_pos * 2, n * 4 );
		pcm_pos += n;
		done += n * 4;
	}
	return done;
}

void me_mp3_seek( long sample )
{
	int frame, skip;

	if( !num_frames )
		return;
	if( sample < 0 )
		sample = 0;

	frame = sample / frame_samples;
	skip = sample % frame_samples;
	if( frame >= num_frames )
	{
		frame = 0;
		skip = 0;
	}

	// a frame can lean on the one before it (the bit reservoir): decode
	// that one first and drop it
	pcm_count = pcm_pos = 0;
	if( frame > 0 )
	{
		next_frame = frame - 1;
		ME_DecodeFrame();
	}
	next_frame = frame;
	if( ME_DecodeFrame())
		pcm_pos = skip;
}

long me_mp3_length( void )
{
	return (long)num_frames * frame_samples;
}

void me_mp3_close( void )
{
	free( frames );
	frames = NULL;
	num_frames = 0;
	song = NULL;
	song_size = 0;
	free( win );
	win = NULL;
	win_off = win_len = 0;
	if( sfile )
	{
		fclose( sfile );
		sfile = NULL;
	}
	sfile_size = 0;
	pcm_count = pcm_pos = 0;
	next_frame = 0;
}
