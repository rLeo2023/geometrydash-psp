#include <stdlib.h>
#include <stdbool.h>
#include "level_loading.h"
#include "menus/settings.h"
#include <zlib.h>
#include <ctype.h>
#include <string.h>
#include <stdio.h>
#include "color_channels.h"
#include "main.h"
#include "objects.h"
#include "mp3_player.h"
#include "graphics.h"
#include "math_helpers.h"
#include "particles/object_particles.h"
#include "utils/json_config.h"
#include "state.h"
#include "save/saving.h"
#include "menus/level_select.h"

#include "utils/string_helpers.h"

#include "player/collision.h"
#include "triggers_v2.h"
#include "fonts/level_fonts.h"
#ifdef __PSP__
void psp_log_memory(const char *when);
size_t psp_max_free_block(void);
#endif

ObjectsArray objects = { 0 };

Section empty_section = { 0 };

Section *section_hash[SECTION_HASH_SIZE] = {0};

static int coin_count;
static int coin_ids[3];

int channelCount = 0;
GDColorChannel *colorChannels = NULL;

LoadedLevelInfo level_info;
static bool ldm_overridden = false;
static bool ldm_saved = false;

static inline unsigned int section_hash_func(unsigned int x, unsigned int y) {
    return ((unsigned int)x * 73856093u ^ (unsigned int)y * 19349663u) & (SECTION_HASH_SIZE - 1);
}

Section *get_section(int x, int y) {
    unsigned int h = section_hash_func(x, y);
    Section *sec = section_hash[h];
    while (sec) {
        if (sec->x == x && sec->y == y) return sec;
        sec = sec->next;
    }
    return &empty_section;
}

Section *get_or_create_section(int x, int y) {
    unsigned int h = section_hash_func(x, y);
    Section *sec = section_hash[h];
    while (sec) {
        if (sec->x == x && sec->y == y) return sec;
        sec = sec->next;
    }
    sec = malloc(sizeof(Section));
    sec->objects = malloc(sizeof(int) * 8);
    sec->object_count = 0;
    sec->object_capacity = 8;
    sec->x = x;
    sec->y = y;
    sec->next = section_hash[h];
    section_hash[h] = sec;
    return sec;
}

void free_sections(void) {
    for (int i = 0; i < SECTION_HASH_SIZE; i++) {
        Section *sec = section_hash[i];
        while (sec) {
            Section *next = sec->next;
            free(sec->objects);
            free(sec);
            sec = next;
        }
        section_hash[i] = NULL;
    }
}

void assign_object_to_section(int obj) {
    int sx = (int)(objects.x[obj] / SECTION_SIZE);
    int sy = (int)(objects.y[obj] / SECTION_SIZE);
    Section *sec = get_or_create_section(sx, sy);
    if (sec->object_count >= sec->object_capacity) {
        sec->object_capacity *= 2;
        sec->objects = realloc(sec->objects, sizeof(int) * sec->object_capacity);
    }
    sec->objects[sec->object_count++] = obj;
}

#ifdef __PSP__
// An object moved (2.0 move triggers): into the section of where it is now,
// if that's another one, so drawing and collisions still find it
void move_object_section(int obj, float old_x, float old_y) {
    int ox = (int)(old_x / SECTION_SIZE), oy = (int)(old_y / SECTION_SIZE);
    int nx = (int)(objects.x[obj] / SECTION_SIZE), ny = (int)(objects.y[obj] / SECTION_SIZE);
    if (ox == nx && oy == ny) return;

    Section *sec = get_section(ox, oy);
    for (int i = 0; i < sec->object_count; i++) {
        if (sec->objects[i] == obj) {
            sec->objects[i] = sec->objects[--sec->object_count];
            break;
        }
    }
    assign_object_to_section(obj);
}
#endif

char *read_file(const char *filepath, size_t *out_size) {
    FILE *f = fopen(filepath, "rb");
    if (!f) {
        output_log("Failed to open file: %s\n", filepath);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    size_t size = ftell(f);
    rewind(f);

    char *buffer = malloc(size + 1);
    if (!buffer) {
        output_log("Failed to allocate file\n");
        fclose(f);
        return NULL;
    }
    fread(buffer, 1, size, f);
    buffer[size] = '\0'; // Null-terminate for text files
    fclose(f);

    if (out_size) *out_size = size;
    return buffer;
}

char *extract_gmd_key(const char *data, const char *key, const char *type) {
    char key_tag[32];
    snprintf(key_tag, sizeof(key_tag), "<k>%s</k>", key);
    
    char *key_pos = strstr(data, key_tag);
    if (!key_pos) {
        return NULL;
    }

    // Move past the key tag
    char *start = key_pos + strlen(key_tag);

    // Skip whitespace (spaces, tabs, newlines, etc.)
    while (*start && isspace((unsigned char)*start)) {
        start++;
    }

    char type_start_tag[16];
    snprintf(type_start_tag, sizeof(type_start_tag), "<%s>", type);

    // Confirm that the type start tag is here
    if (strncmp(start, type_start_tag, strlen(type_start_tag)) != 0) {
        output_log("Expected start tag '%s' not found after key\n", type_start_tag);
        return NULL;
    }

    // Move past the type start tag
    start += strlen(type_start_tag);

    // Find the end tag
    char type_end_tag[16];
    snprintf(type_end_tag, sizeof(type_end_tag), "</%s>", type);
    char *end = strstr(start, type_end_tag);
    if (!end) {
        output_log("Could not find end tag '%s'\n", type_end_tag);
        return NULL;
    }

    // Allocate and copy value
    int len = end - start;
    char *value = malloc(len + 1);
    if (!value) {
        output_log("malloc for gmd key %s failed\n", key);
        return NULL;
    }
    strncpy(value, start, len);
    value[len] = '\0';
    return value;
}

bool is_ascii(const unsigned char *data, int len) {
    for (int i = 0; i < len; i++) {
        if (data[i] > 0x7F) {
            return false; // Non-ASCII byte found
        }
    }
    return true;
}

int b64_char(char c) {
    if ('A' <= c && c <= 'Z') return c - 'A';
    if ('a' <= c && c <= 'z') return c - 'a' + 26;
    if ('0' <= c && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

void fix_base64_url(char *b64) {
    for (int i = 0; b64[i]; i++) {
        if (b64[i] == '-') b64[i] = '+';
        else if (b64[i] == '_') b64[i] = '/';
    }
}

int base64_decode(const char *in, unsigned char *out) {
    int len = 0;
    unsigned char buf[4];
    int got = 0;
    for (int i = 0; in[i]; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        buf[got++] = c;
        if (got == 4) {
            int a = b64_char((char)buf[0]);
            int b = b64_char((char)buf[1]);
            int cv = buf[2] == '=' ? 0 : b64_char((char)buf[2]);
            int d = buf[3] == '=' ? 0 : b64_char((char)buf[3]);
            if (a == -1 || b == -1 || cv == -1 || d == -1) return -1;
            out[len++] = (a << 2) | (b >> 4);
            if (buf[2] != '=') out[len++] = (b << 4) | (cv >> 2);
            if (buf[3] != '=') out[len++] = (cv << 6) | d;
            got = 0;
        }
    }
    return len;
}

uLongf get_uncompressed_size(unsigned char *data, int data_len) {
    z_stream strm;
    memset(&strm, 0, sizeof(strm));
    strm.next_in = data;
    strm.avail_in = data_len;

    if (inflateInit2(&strm, 15 | 32) != Z_OK) {  // auto-detect gzip/zlib
        return 0;
    }

    uLongf total_out = 0;
    unsigned char buf[4096];

    do {
        strm.next_out = buf;
        strm.avail_out = sizeof(buf);
        int ret = inflate(&strm, Z_NO_FLUSH);
        if (ret == Z_STREAM_ERROR || ret == Z_DATA_ERROR || ret == Z_MEM_ERROR) {
            inflateEnd(&strm);
            return 0;
        }
        total_out += sizeof(buf) - strm.avail_out;
        if (ret == Z_STREAM_END) break;
    } while (strm.avail_in > 0);

    inflateEnd(&strm);
    return total_out;
}


char *decompress_data(unsigned char *data, int data_len, uLongf *out_len) {
    uLongf final_size = get_uncompressed_size(data, data_len);
    printf("Decompressing to a final size of %lu bytes...\n", (unsigned long)final_size);

    z_stream strm = {0};
    strm.next_in = data;
    strm.avail_in = data_len;

    if (inflateInit2(&strm, 15 | 32) != Z_OK) {   // auto-detect gzip/zlib
        output_log("Failed to initialize zlib stream for GZIP\n");
        return NULL;
    }

    // Allocate exactly enough memory (+1 for null terminator if needed)
    char *out = malloc(final_size + 1);
    if (!out) {
        output_log("malloc failed for %lu bytes\n", (unsigned long)final_size);
        inflateEnd(&strm);
        return NULL;
    }

    strm.next_out = (Bytef *)out;
    strm.avail_out = final_size;

    int ret = inflate(&strm, Z_FINISH);
    if (ret != Z_STREAM_END) {
        output_log("inflate failed with code %d\n", ret);
        free(out);
        inflateEnd(&strm);
        return NULL;
    }

    *out_len = strm.total_out;
    out[*out_len] = '\0'; // Null-terminate if treating as string

    inflateEnd(&strm);

    printf("Decompressed %lu bytes successfully\n", (unsigned long)*out_len);
    return out;
}

char *get_metadata_value(const char *levelString, const char *key) {
    if (!levelString || !key) return NULL;

    // Find the first semicolon, which separates metadata from objects
    const char *end = strchr(levelString, ';');
    if (!end) return NULL;

    // We'll scan only the metadata portion
    size_t metadataLen = end - levelString;
    char *metadata = malloc(metadataLen + 1);
    if (!metadata) return NULL;

    strncpy(metadata, levelString, metadataLen);
    metadata[metadataLen] = '\0';

    // Tokenize metadata by comma
    char *token = strtok(metadata, ",");
    while (token) {
        if (strcmp(token, key) == 0) {
            char *value = strtok(NULL, ",");  // get value after key
            if (!value) break;

            // Copy and return value
            char *result = strdup(value);
            free(metadata);
            return result;
        }
        token = strtok(NULL, ",");
    }
    
    free(metadata);
    return NULL;
}

static char *decompress_gdlvl_data(char *b64) {
    fix_base64_url(b64);
    unsigned char *decoded = malloc(strlen(b64));
    if (!decoded) return NULL;
    int decoded_len = base64_decode(b64, decoded);
    if (decoded_len <= 0) {
        output_log("Failed to decode base64\n");
        free(decoded);
        return NULL;
    }
    uLongf decompressed_len;
    char *decompressed = decompress_data(decoded, decoded_len, &decompressed_len);
    free(decoded);
    if (!decompressed) {
        output_log("Decompression failed (check zlib error above)\n");
        return NULL;
    }
    return decompressed;
}

char *decompress_level(char *data) {
    printf("Loading level data...\n");

    // .gdlvl: file is base64(gzip(inner xml/plist))
    // detect by missing <plist header and base64-looking content
    if (strncmp(data, "<?xml", 5) != 0 && strncmp(data, "<plist", 6) != 0 && strncmp(data, "<d>", 3) != 0) {
        char *b64 = strdup(data);
        if (!b64) return NULL;
        char *decompressed = decompress_gdlvl_data(b64);
        free(b64);
        if (decompressed) {
            // decompressed is inner plist/xml; recurse to extract k4
            char *result = decompress_level(decompressed);
            if (result == decompressed) {
                // no k4 found, return as-is
                return decompressed;
            }
            free(decompressed);
            return result;
        }
        // not gdlvl, fall through
    }
    
    char *b64 = extract_gmd_key((const char *) data, "k4", "s");
    if (!b64) {
        // Empty level
        return data;
    }

    const char *semicolon = strchr(b64, ';');
    if (semicolon) return b64; // Rare uncompressed gmd found

    fix_base64_url(b64);
    // some 2.1 exports include whitespace/newlines or stray chars in k4
    // (gd3ds strips these); keep our decoder tolerant too
    for (char *p = b64; *p; ) {
        unsigned char c = (unsigned char)*p;
        if (c==' '||c=='\n'||c=='\r'||c=='\t'||c==',') { memmove(p, p+1, strlen(p)); continue; }
        p++;
    }

    unsigned char *decoded = malloc(strlen(b64));
    if (!decoded) { free(b64); return NULL; }
    int decoded_len = base64_decode(b64, decoded);
    if (decoded_len <= 0) {
        output_log("Failed to decode base64 (len=%d head=%.16s)\n", (int)strlen(b64), b64);
        free(b64);
        free(decoded);
        return NULL;
    }

    uLongf decompressed_len;
    char *decompressed = decompress_data(decoded, decoded_len, &decompressed_len);
    if (!decompressed) {
        output_log("Decompression failed (check zlib error above)\n");
        free(decoded);
        free(b64);
        return NULL;
    }

    free(decoded);
    free(b64);
    
    return decompressed;
}

char **split_string_str_del(const char *str, const char *delimiter, int *outCount, bool ignoreZeroLength) {
    char **result = NULL;
    int count = 0;
    const char *start = str;
    const char *ptr = str;
    size_t delimiterLen = strlen(delimiter);

    while (*ptr) {
        if (strncmp(ptr, delimiter, delimiterLen) == 0) {
            int len = ptr - start;

            if (len > (ignoreZeroLength ? -1 : 0)) {
                char *token = malloc(len + 1);
                strncpy(token, start, len);
                token[len] = '\0';
                result = (char **)realloc(result, sizeof(char *) * (count + 1));
                result[count++] = token;
            }

            ptr += delimiterLen;
            start = ptr;
            continue;
        }
        ptr++;
    }

    if (ptr > start) {
        int len = ptr - start;
        if (len > (ignoreZeroLength ? -1 : 0)) {
            char *token = malloc(len + 1);
            strncpy(token, start, len);
            token[len] = '\0';
            result = realloc(result, sizeof(char *) * (count + 1));
            result[count++] = token;
        }
    }

    *outCount = count;
    return result;
}

char **split_string(const char *str, char delimiter, int *outCount, bool ignoreZeroLength) {
    char **result = NULL;
    int count = 0;
    const char *start = str;
    const char *ptr = str;

    while (*ptr) {
        if (*ptr == delimiter) {
            int len = ptr - start;
            if (len > (ignoreZeroLength ? -1 : 0)) {
                char *token = (char *)malloc(len + 1);
                strncpy(token, start, len);
                token[len] = '\0';

                result = (char **)realloc(result, sizeof(char*) * (count + 1));
                result[count++] = token;
            }
            start = ptr + 1;
        }
        ptr++;
    }
    if (ptr > start) {
        int len = ptr - start;
        if (len > (ignoreZeroLength ? -1 : 0)) {
            char *token = (char *)malloc(len + 1);
            strncpy(token, start, len);
            token[len] = '\0';
            result = realloc(result, sizeof(char*) * (count + 1));
            result[count++] = token;
        }
    }

    *outCount = count;
    return result;
}

void free_string_array(char **arr, int count) {
    for (int i = 0; i < count; i++) free(arr[i]);
    free(arr);
}

#ifdef __PSP__
HSV parse_hsv_string(const char *string) {
    int count = 0;
    char **hsv_string = split_string(string, 'a', &count, false);
    HSV obtained = { 0 };
    if (count >= 5) {
        obtained.h = (float)atoi(hsv_string[0]);
        obtained.s = atof(hsv_string[1]);
        obtained.v = atof(hsv_string[2]);
        obtained.sChecked = parse_bool(hsv_string[3]);
        obtained.vChecked = parse_bool(hsv_string[4]);
    }
    free_string_array(hsv_string, count);
    return obtained;
}
#endif

void parse_color_channel(GDColorChannel *channels, int i, char *channel_string) {
    GDColorChannel channel = {0};  // Zero-initialize
    int kvCount = 0;
    char **kvs = split_string(channel_string, '_', &kvCount, false);

#ifdef __PSP__
    channel.v2 = true;
    channel.opacity = 1.f;
    channel.s = channel.v = 1.f;
#endif

    for (int j = 0; j + 1 < kvCount; j += 2) {
        int key = atoi(kvs[j]);
        const char *valStr = kvs[j + 1];

        switch (key) {
            case 1:  channel.fromRed = atoi(valStr); break;
            case 2:  channel.fromGreen = atoi(valStr); break;
            case 3:  channel.fromBlue = atoi(valStr); break;
            case 4:  channel.playerColor = atoi(valStr); break;
            case 5:  channel.blending = atoi(valStr) != 0; break;
            case 6:  channel.channelID = atoi(valStr); break;
            case 11: channel.toRed = atoi(valStr); break;
            case 12: channel.toGreen = atoi(valStr); break;
            case 13: channel.toBlue = atoi(valStr); break;
#ifdef __PSP__
            case 7:  channel.opacity = atof(valStr); break;
            case 9:  channel.copy_id = atoi(valStr); break;
            case 10: {
                float f[5] = { 0, 1, 1, 0, 0 };
                const char *p = valStr;
                for (int k = 0; k < 5 && *p; k++) {
                    f[k] = atof(p);
                    while (*p && *p != 'a') p++;
                    if (*p == 'a') p++;
                }
                channel.h = f[0]; channel.s = f[1]; channel.v = f[2];
                channel.s_add = f[3] != 0; channel.v_add = f[4] != 0;
                break;
            }
#endif
        }
    }

    channels[i] = channel;
    free_string_array(kvs, kvCount);
}

int parse_old_channels(char *level_string, GDColorChannel **outArray) {
    GDColorChannel *channels = malloc(sizeof(GDColorChannel) * 2);
    if (!channels) {
        output_log("Couldn't alloc initial pre 2.0 color channels\n");
        return 0;
    }

    char *v19_bg = get_metadata_value(level_string, "kS29");

    int i = 0;

    if (v19_bg) { // 1.9 only
        parse_color_channel(channels, i, v19_bg);
        channels[i].channelID = CHANNEL_BG;
        i++;

        parse_color_channel(channels, i, get_metadata_value(level_string, "kS30"));
        channels[i].channelID = CHANNEL_GROUND;
        i++;

        char *line = get_metadata_value(level_string, "kS31");
        if (line) {
            channels = realloc(channels, sizeof(GDColorChannel) * (i + 1));
            parse_color_channel(channels, i, line);
            channels[i].channelID = CHANNEL_LINE;
            i++;
        }
        
        char *obj = get_metadata_value(level_string, "kS32");
        if (obj) {
            channels = realloc(channels, sizeof(GDColorChannel) * (i + 1));
            parse_color_channel(channels, i, obj);
            channels[i].channelID = CHANNEL_OBJ;
            i++;
        }

        char *col1 = get_metadata_value(level_string, "kS33");
        if (col1) {
            channels = realloc(channels, sizeof(GDColorChannel) * (i + 1));
            parse_color_channel(channels, i, col1);
            channels[i].channelID = 1;
            i++;
        }

        char *col2 = get_metadata_value(level_string, "kS34");
        if (col2) {
            channels = realloc(channels, sizeof(GDColorChannel) * (i + 1));
            parse_color_channel(channels, i, col2);
            channels[i].channelID = 2;
            i++;
        }

        char *col3 = get_metadata_value(level_string, "kS35");
        if (col3) {
            channels = realloc(channels, sizeof(GDColorChannel) * (i + 1));
            parse_color_channel(channels, i, col3);
            channels[i].channelID = 3;
            i++;
        }

        char *col4 = get_metadata_value(level_string, "kS36");
        if (col4) {
            channels = realloc(channels, sizeof(GDColorChannel) * (i + 1));
            parse_color_channel(channels, i, col4);
            channels[i].channelID = 4;
            i++;
        }

        char *dl3 = get_metadata_value(level_string, "kS37");
        if (dl3) {
            channels = realloc(channels, sizeof(GDColorChannel) * (i + 1));
            parse_color_channel(channels, i, dl3);
            channels[i].channelID = CHANNEL_3DL;
            i++;
        }
        
        *outArray = channels;
        return i;
    }

    // Pre 1.9
    int bg_r = atoi(get_metadata_value(level_string, "kS1"));
    int bg_g = atoi(get_metadata_value(level_string, "kS2"));
    int bg_b = atoi(get_metadata_value(level_string, "kS3"));

    GDColorChannel bg_channel = {0};
    bg_channel.channelID = CHANNEL_BG;
    bg_channel.fromRed = bg_r;
    bg_channel.fromGreen = bg_g;
    bg_channel.fromBlue = bg_b;

    char *bg_player_color = get_metadata_value(level_string, "kS16");
    if (bg_player_color) {
       bg_channel.playerColor = atoi(bg_player_color);
    }

    channels[i] = bg_channel;

    i++;

    int g_r = atoi(get_metadata_value(level_string, "kS4"));
    int g_g = atoi(get_metadata_value(level_string, "kS5"));
    int g_b = atoi(get_metadata_value(level_string, "kS6"));

    GDColorChannel g_channel = {0};
    g_channel.channelID = CHANNEL_GROUND;
    g_channel.fromRed = g_r;
    g_channel.fromGreen = g_g;
    g_channel.fromBlue = g_b;

    char *g_player_color = get_metadata_value(level_string, "kS17");
    if (g_player_color) {
        g_channel.playerColor = atoi(g_player_color);
    }
    
    channels[i] = g_channel;
    i++;

    char *line_r = get_metadata_value(level_string, "kS7");
    char *line_g = get_metadata_value(level_string, "kS8");
    char *line_b = get_metadata_value(level_string, "kS9");

    if (line_r && line_g && line_b) {
        GDColorChannel line_channel = {0};
        line_channel.channelID = CHANNEL_LINE;
        line_channel.fromRed = atoi(line_r);
        line_channel.fromGreen = atoi(line_g);
        line_channel.fromBlue = atoi(line_b);
        
        char *line_player_color = get_metadata_value(level_string, "kS18");
        if (line_player_color) {
            line_channel.playerColor = atoi(line_player_color);
        }

        channels = realloc(channels, sizeof(GDColorChannel) * (i + 1));
        channels[i] = line_channel;
        i++;
    }

    char *obj_r = get_metadata_value(level_string, "kS10");
    char *obj_g = get_metadata_value(level_string, "kS11");
    char *obj_b = get_metadata_value(level_string, "kS12");

    if (obj_r && obj_g && obj_b) {
        GDColorChannel obj_channel = {0};
        obj_channel.channelID = CHANNEL_OBJ;
        obj_channel.fromRed = atoi(obj_r);
        obj_channel.fromGreen = atoi(obj_g);
        obj_channel.fromBlue = atoi(obj_b);

        char *obj_player_color = get_metadata_value(level_string, "kS19");
        if (obj_player_color) {
            obj_channel.playerColor = atoi(obj_player_color);
        }
        
        channels = realloc(channels, sizeof(GDColorChannel) * (i + 1));
        channels[i] = obj_channel;
        i++;
    }

    char *obj_2_r = get_metadata_value(level_string, "kS13");
    char *obj_2_g = get_metadata_value(level_string, "kS14");
    char *obj_2_b = get_metadata_value(level_string, "kS15");

    if (obj_2_r && obj_2_g && obj_2_b) {
        GDColorChannel obj_2_channel = {0};
        obj_2_channel.channelID = 1;
        obj_2_channel.fromRed = atoi(obj_2_r);
        obj_2_channel.fromGreen = atoi(obj_2_g);
        obj_2_channel.fromBlue = atoi(obj_2_b);
        
        char *obj_2_player_color = get_metadata_value(level_string, "kS20");
        if (obj_2_player_color) {
            obj_2_channel.playerColor = atoi(obj_2_player_color);
        }

        char *obj_2_blending = get_metadata_value(level_string, "kA5");
        if (obj_2_blending) {
            obj_2_channel.blending = atoi(obj_2_blending) != 0;
        }

        channels = realloc(channels, sizeof(GDColorChannel) * (i + 1));
        channels[i] = obj_2_channel;
        i++;
    }

    *outArray = channels;

    return i;
}

int parse_color_channels(const char *colorString, GDColorChannel **outArray) {
    if (!colorString || !outArray) return 0;

    int count = 0;
    // Split string into each channel
    char **entries = split_string(colorString, '|', &count, false);
    if (!entries) return 0;

    GDColorChannel *channels = malloc(sizeof(GDColorChannel) * count);
    if (!channels) {
        output_log("Couldn't alloc color channels\n");
        free_string_array(entries, count);
        return 0;
    }

    for (int i = 0; i < count; i++) {
        parse_color_channel(channels, i, entries[i]);
    }

    *outArray = channels;
    free_string_array(entries, count);
    return count;
}

GDValueType get_value_type_for_key(int key) {
    switch (key) {
        case 1:  return GD_VAL_INT;    // Object ID
        case 2:  return GD_VAL_FLOAT;  // X Position
        case 3:  return GD_VAL_FLOAT;  // Y Position
        case 4:  return GD_VAL_BOOL;   // Flipped Horizontally
        case 5:  return GD_VAL_BOOL;   // Flipped Vertically
        case 6:  return GD_VAL_FLOAT;  // Rotation
        case 7:  return GD_VAL_INT;    // (Color/Pulse trigger) Red
        case 8:  return GD_VAL_INT;    // (Color/Pulse trigger) Green
        case 9:  return GD_VAL_INT;    // (Color/Pulse trigger) Blue
        case 10: return GD_VAL_FLOAT;  // (Color trigger) Duration
        case 11: return GD_VAL_BOOL;   // (Triggers) Touch Triggered
        case 14: return GD_VAL_BOOL;   // (Color trigger) Tint ground
        case 15: return GD_VAL_BOOL;   // (Color trigger) Player 1 color
        case 16: return GD_VAL_BOOL;   // (Color trigger) Player 2 color
        case 17: return GD_VAL_BOOL;   // (Color trigger) Blending
        case 19: return GD_VAL_INT;    // 1.9 color channel
        case 21: return GD_VAL_INT;    // Main col channel
        case 22: return GD_VAL_INT;    // Detail col channel
        case 23: return GD_VAL_INT;    // (Color trigger) Target color ID
        case 24: return GD_VAL_INT;    // Zlayer
        case 25: return GD_VAL_INT;    // Zorder
#ifdef __PSP__
        case 41: return GD_VAL_BOOL;   // main_col_HSV_enabled
        case 42: return GD_VAL_BOOL;   // detail_col_HSV_enabled
        case 43: return GD_VAL_HSV;    // main_col_HSV
        case 44: return GD_VAL_HSV;    // detail_col_HSV
        case 64: return GD_VAL_BOOL;   // Don't Fade
        case 67: return GD_VAL_BOOL;   // Don't Enter
#endif
        default:
            return GD_VAL_INT; // Default fallback
    }
}

// Convert some 2.1 objects into the 1.9 ones, blame robtop for making GD convert those to 2.1
int convert_object(int id) {
    switch (id) {
        case V2_0_LINE_TRIGGER:
            return LINE_TRIGGER;
#ifndef __PSP__
        // Saws (2.1 colorable saws exist natively in objects_2p1_rows.inc on PSP;
        // downgrading them to 1.9 COLOR_TYPE_BLACK broke colors and alpha=0 invisibility)
        case 1734:
            return 675;
        case 1735:
            return 676;
        case 1736:
            return 677;
        case 1705:
            return 88;
        case 1706:
            return 89;
        case 1707:
            return 98;
        case 1708:
            return 397;
        case 1709:
            return 398;
        case 1710:
            return 399;
#endif

        // User coin
        case 1329:
            return SECRET_COIN;

        // Slopes
        case 1743:
            return 289;
        case 1744:
            return 291;

        case 1745:
            return 299;
        case 1746:
            return 301;

        case 1747:
            return 309;
        case 1748:
            return 311;

        case 1749:
            return 315;
        case 1750:
            return 317;
        
        case 1338:
            return 665;
        case 1339:
            return 666;

#ifndef __PSP__
        // Ground spikes & fake spikes (2.1 colorable versions exist natively in objects_2p1_rows.inc on PSP)
        case 1715:
            return 9;

        case 1719:
            return 61;

        case 1720:
            return 243;
        case 1721:
            return 244;
        
        case 1716:
            return 365;
        case 1717:
            return 363;
        case 1718:
            return 364;

        case 1722:
            return 368;
        case 1723:
            return 366;
        case 1724:
            return 367;

        case 1725:
            return 421;
        case 1726:
            return 422;
        
        case 1728:
            return 446;
        case 1729:
            return 447;
        
        case 1730:
            return 667;
        case 1731:
            return 720;

        // Fake spikes
        case 1889:
            return 191;
        case 1890:
            return 198;
        case 1891:
            return 199;
        case 1892:
            return 393;
#endif

        // Default slabs
        case 1903:
            return 40;

        case 1904:
            return 369;

        case 1905:
            return 370;

        case 1910:
            return 195;

        case 1911:
            return 196;
        
    }
    return id;
}

#ifdef __PSP__
static void *hsv_arena = NULL;
static void ensure_hsv_arrays(void) {
    if (hsv_arena) return;
    size_t n = (size_t)(objects.count > 0 ? objects.count : 1);
    size_t a1 = (n + 3) & ~(size_t)3;
    size_t a2 = (n * 2 + 3) & ~(size_t)3;
    hsv_arena = calloc(1, 2 * a1 + 2 * a2);
    if (!hsv_arena) return;
    u8 *p = (u8 *)hsv_arena;
    objects.main_col_HSV_enabled   = (bool *)p; p += a1;
    objects.detail_col_HSV_enabled = (bool *)p; p += a1;
    objects.main_col_HSV_idx       = (u16 *)p;  p += a2;
    objects.detail_col_HSV_idx     = (u16 *)p;
}

static u16 hsv_pool_add(HSV c) {
    if (objects.hsv_pool_count >= 65535u) return 0;
    if (objects.hsv_pool_count >= objects.hsv_pool_cap) {
        u32 new_cap = objects.hsv_pool_cap ? objects.hsv_pool_cap * 2u : 256u;
        if (new_cap > 65535u) new_cap = 65535u;
        CompactHSV *np = realloc(objects.hsv_pool, new_cap * sizeof(CompactHSV));
        if (!np) return 0;
        objects.hsv_pool = np;
        objects.hsv_pool_cap = new_cap;
    }
    objects.hsv_pool[objects.hsv_pool_count] = hsv_pack(c);
    objects.hsv_pool_count++;
    return (u16)objects.hsv_pool_count; // 1-based
}
#endif

void fill_object_data(int object, int key, GDValueType type, GDValue val) {
    // Default members
    switch (key) {
        case 1:  // ID
            if (type == GD_VAL_INT) objects.id[object] = convert_object(val.i);
            break;
        case 2:  // X
            if (type == GD_VAL_FLOAT) objects.x[object] = val.f;
            break;
        case 3:  // Y
            if (type == GD_VAL_FLOAT) objects.y[object] = val.f;
            break;
        case 4:  // FlippedH
            if (type == GD_VAL_BOOL) objects.flippedH[object] = val.b;
            break;
        case 5:  // FlippedV
            if (type == GD_VAL_BOOL) objects.flippedV[object] = val.b;
            break;
        case 6:  // Rotation
            if (type == GD_VAL_FLOAT) objects.rotation[object] = val.f;
            break;
        case 7:  // Color R
            if (type == GD_VAL_INT) objects.trig_colorR[object] = val.i;
            break;
        case 8:  // Color G
            if (type == GD_VAL_INT) objects.trig_colorG[object] = val.i;
            break;
        case 9:  // Color B
            if (type == GD_VAL_INT) objects.trig_colorB[object] = val.i;
            break;
        case 10: // Duration
            if (type == GD_VAL_FLOAT) objects.trig_duration[object] = val.f;
            break;
        case 11: // Touch triggered
            if (type == GD_VAL_BOOL) objects.touch_triggered[object] = val.b;
            break;
        case 14: // Tint Ground
            if (type == GD_VAL_BOOL) objects.tintGround[object] = val.b;
            break;
        case 15: // Player 1 color
            if (type == GD_VAL_BOOL) objects.p1_color[object] = val.b;
            break;
        case 16: // Player 2 color
            if (type == GD_VAL_BOOL) objects.p2_color[object] = val.b;
            break;
        case 17: // Blending
            if (type == GD_VAL_BOOL) objects.blending[object] = val.b;
            break;
        case 19: // 1.9 channel id
            if (type == GD_VAL_INT) objects.v1p9_col_channel[object] = convert_one_point_nine_channel(val.i);
            break;
#ifdef __PSP__
        // 2.0 saves some objects (the sludge) with -1: their default color
        case 21: // Main col channel
            if (type == GD_VAL_INT && val.i > 0) objects.col_channel[object] = val.i;
            col_note_used(val.i);
            break;
        case 22: // Detail col channel
            if (type == GD_VAL_INT && val.i > 0) objects.detail_col_channel[object] = val.i;
            col_note_used(val.i);
            break;
#else
        case 21: // Main col channel
            if (type == GD_VAL_INT) objects.col_channel[object] = val.i;
            break;
        case 22: // Detail col channel
            if (type == GD_VAL_INT) objects.detail_col_channel[object] = val.i;
            break;
#endif
        case 23: // Target color ID
            if (type == GD_VAL_INT) objects.target_color_id[object] = val.i;
#ifdef __PSP__
            col_note_used(val.i);
#endif
            break;
        case 24: // Z layer
            if (type == GD_VAL_INT) objects.zlayer[object] = val.i;
            break;
        case 25: // Z order
            if (type == GD_VAL_INT) objects.zorder[object] = val.i;
            break;
#ifdef __PSP__
        case 41: // main_col_HSV_enabled
            if (type == GD_VAL_BOOL) { ensure_hsv_arrays(); if (objects.main_col_HSV_enabled) objects.main_col_HSV_enabled[object] = val.b; }
            break;
        case 42: // detail_col_HSV_enabled
            if (type == GD_VAL_BOOL) { ensure_hsv_arrays(); if (objects.detail_col_HSV_enabled) objects.detail_col_HSV_enabled[object] = val.b; }
            break;
        case 43: // main_col_HSV
            if (type == GD_VAL_HSV) { ensure_hsv_arrays(); if (objects.main_col_HSV_idx) objects.main_col_HSV_idx[object] = hsv_pool_add(val.hsv); }
            break;
        case 44: // detail_col_HSV
            if (type == GD_VAL_HSV) { ensure_hsv_arrays(); if (objects.detail_col_HSV_idx) objects.detail_col_HSV_idx[object] = hsv_pool_add(val.hsv); }
            break;
        case 64: // Don't Fade
            if (type == GD_VAL_BOOL && val.b && objects.obj_flags) objects.obj_flags[object] |= OBJ_FLAG_DONT_FADE;
            break;
        case 67: // Don't Enter
            if (type == GD_VAL_BOOL && val.b && objects.obj_flags) objects.obj_flags[object] |= OBJ_FLAG_DONT_ENTER;
            break;
#endif
    }
}

bool obj_has_main(const GameObject *obj) {
    if (obj->color_type == COLOR_TYPE_BASE) return true;
    
    for (int i = 0; i < obj->child_count; i++) {
        if (obj->children[i].color_type == COLOR_TYPE_BASE) return true;
    }
    return false;
}

bool obj_has_detail(const GameObject *obj) {
    if (obj->color_type == COLOR_TYPE_DETAIL) return true;
    
    for (int i = 0; i < obj->child_count; i++) {
        if (obj->children[i].color_type == COLOR_TYPE_DETAIL) return true;
    }
    return false;
}

#ifdef __PSP__
// gd3ds-2.1's getColorType: a detail part of an object with no main, and whose
// own detail is not swapped to the main, draws with the detail color (the
// monsters' white body with the color in a detail child)
int get_color_type(const GameObject *obj, int col_type) {
    if (col_type == COLOR_TYPE_DETAIL && !obj_has_main(obj)) {
        return obj->swap_base_detail ? COLOR_TYPE_BASE : COLOR_TYPE_ONLY_DETAIL;
    }
    return col_type;
}
#endif

#ifdef __PSP__
// GD 2.0 teleport portals: the level saves only the way in (747) and how far
// above it the way out is (54); the 749 is made at load, as GD (and wiidash)
// do, right after the level's own objects
#define MAX_TELEPORTS 128
static int tp_in[MAX_TELEPORTS], tp_out[MAX_TELEPORTS];
static float tp_dy[MAX_TELEPORTS];
static int tp_count;

int teleport_exit(int obj) {
    for (int i = 0; i < tp_count; i++)
        if (tp_in[i] == obj) return tp_out[i];
    return -1;
}

static void note_teleport(int obj, char **tokens, int count) {
    if (tp_count >= MAX_TELEPORTS) return;
    float dy = 0;
    for (int i = 0; i + 1 < count; i += 2)
        if (atoi(tokens[i]) == 54) dy = atof(tokens[i + 1]);
    tp_in[tp_count] = obj;
    tp_out[tp_count] = -1;
    tp_dy[tp_count] = dy;
    tp_count++;
}

// how many 747s the level string has (GD saves the id first: "1,747,...")
static int count_teleports(char **sections, int count) {
    int n = 0;
    for (int i = 0; i < count; i++)
        if (!strncmp(sections[i], "1,747,", 6)) n++;
    return n < MAX_TELEPORTS ? n : MAX_TELEPORTS;
}
#endif

#ifdef __PSP__
// The tokens point INTO str, and its commas become '\0': the level already
// holds every object's text, so splitting one must not copy it. A level of
// 27k objects made ~270k small mallocs this way; a 100k one, ~1.2M, and on a
// PSP-1000 that heap is what runs out first. The caller owns str and frees
// it once; the array is the only allocation.
static char **split_inplace(char *str, int *out_count) {
    if (!str) { *out_count = 0; return NULL; }
    int n = 1;
    for (char *p = str; *p; p++) if (*p == ',') n++;
    char **arr = malloc(sizeof(char *) * n);
    if (!arr) { *out_count = 0; return NULL; }
    int k = 0;
    char *tok = str;
    arr[k++] = tok;
    for (char *p = str; ; p++) {
        if (*p == ',') { *p = '\0'; arr[k++] = p + 1; }
        else if (!*p) break;
    }
    *out_count = k;
    return arr;
}
#endif

int parse_gd_object(const char *objStr, int obj) {
    int count = 0;
    // Split object into each key
#ifdef __PSP__
    // this object's text is its own to write over: no per-token copy
    size_t olen = strlen(objStr);
    char *obuf = malloc(olen + 1);
    char **tokens = NULL;
    if (obuf) { memcpy(obuf, objStr, olen + 1); tokens = split_inplace(obuf, &count); }
    if (!tokens) { free(obuf); count = 0; }
#else
    char **tokens = split_string(objStr, ',', &count, false);
#endif
    if (count < 1) {
#ifdef __PSP__
        free(tokens); free(obuf);
#else
        free_string_array(tokens, count);
#endif
        return 0;
    }

    // Iterate through all keys
    for (int i = 0; i + 1 < count; i += 2) {
        int key = atoi(tokens[i]);
        const char *valStr = tokens[i + 1];
#ifdef __PSP__
        if (key == 103 && settingsState.lowDetailMode && parse_bool(valStr)) {
            objects.id[obj] = 0;
            free(tokens); free(obuf);
            return 1;
        }
#endif
        GDValueType type = get_value_type_for_key(key);
        GDValue val;

        switch (type) {
            case GD_VAL_INT:
                val.i = atoi(valStr);
                fill_object_data(obj, key, GD_VAL_INT, val);
                break;
            case GD_VAL_FLOAT:
                val.f = atof(valStr);
                fill_object_data(obj, key, GD_VAL_FLOAT, val);
                break;
            case GD_VAL_BOOL:
                val.b = parse_bool(valStr);
                fill_object_data(obj, key, GD_VAL_BOOL, val);
                break;
            case GD_VAL_HSV:
                val.hsv = parse_hsv_string(valStr);
                fill_object_data(obj, key, GD_VAL_HSV, val);
                break;
            default:
                break;
        }
    }

    int obj_id = objects.id[obj];

#ifdef __PSP__
    // a text object: its text (31, base64) and size (32), drawn by graphics.c
    if (obj_id == TEXT_OBJECT) {
        // (2.2 saves its width and height apart: 128, 129)
        const char *text = NULL;
        float scale = 1.f, sx = 1.f, sy = 1.f;
        for (int i = 0; i + 1 < count; i += 2) {
            int key = atoi(tokens[i]);
            if (key == 31) text = tokens[i + 1];
            else if (key == 32) scale = atof(tokens[i + 1]);
            else if (key == 128) sx = atof(tokens[i + 1]);
            else if (key == 129) sy = atof(tokens[i + 1]);
        }
        if (text) text_object_add(obj, text, scale * sx, scale * sy);
    }
    // a GD 2.1 counter label (1615): a text showing an item's count (80)
    if (obj_id == 1615) {
        int item_id = 0;
        float scale = 1.f, sx = 1.f, sy = 1.f;
        for (int i = 0; i + 1 < count; i += 2) {
            int key = atoi(tokens[i]);
            if (key == 80) item_id = atoi(tokens[i + 1]);
            else if (key == 32) scale = atof(tokens[i + 1]);
            else if (key == 128) sx = atof(tokens[i + 1]);
            else if (key == 129) sy = atof(tokens[i + 1]);
        }
        text_object_add_counter(obj, item_id, scale * sx, scale * sy);
    }
#endif

    if (is_valid_object(obj_id)) {
        // Get coins
        if (obj_id == SECRET_COIN) {
            if (coin_count < 3) {
                coin_ids[coin_count++] = obj;
            }
        }
        
        const GameObject *game_object = &game_objects[objects.id[obj]];

        // Get proper color channels
        if (game_object->swap_base_detail) {
            if (!obj_has_main(game_object)) {
                if (!objects.col_channel[obj]) objects.col_channel[obj] = game_object->base_color;
            } else {
                if (!objects.detail_col_channel[obj]) objects.detail_col_channel[obj] = game_object->base_color;
            }
        } else {
            if (!objects.col_channel[obj]) objects.col_channel[obj] = game_object->base_color;
#ifdef __PSP__
            if (!objects.detail_col_channel[obj])
                objects.detail_col_channel[obj] = game_object->detail_color ? game_object->detail_color : 1;
#else
            if (!objects.detail_col_channel[obj]) objects.detail_col_channel[obj] = 1;
#endif
        }

        // Give each object its own random value
        objects.random[obj] = rand();

        const ObjectHitbox *hitbox = game_object->hitbox;
        if (hitbox) {
            objects.width[obj] = hitbox->width;
            objects.height[obj] = hitbox->height;
            
            // If object is and slope, calculate orientation
            if (hitbox->type == COLLISION_SLOPE) {
                int orientation = objects.rotation[obj] / 90;
                if (objects.flippedH[obj] && objects.flippedV[obj]) orientation += 2;
                else if (objects.flippedH[obj]) orientation += 1;
                else if (objects.flippedV[obj]) orientation += 3;
                
                orientation = orientation % 4;
                if (orientation < 0) orientation += 4;

                objects.orientation[obj] = orientation;
            }

            if (hitbox->collision_type == HITBOX_SOLID) {
                // Modify height and width depending on rotation
                if ((int) fabsf(objects.rotation[obj]) % 180 != 0) {
                    objects.width[obj] = hitbox->height;
                    objects.height[obj] = hitbox->width;
                } else {
                    objects.width[obj] = hitbox->width;
                    objects.height[obj] = hitbox->height;
                }
            }
        }

        // Modify level ending pos
        if (objects.x[obj] > level_info.last_obj_x) {
            level_info.last_obj_x = objects.x[obj];
        }
    } else if (obj_id != COL_TRIGGER) { // Do not replace 2.0 col trigger
        // Invalid object
        objects.id[obj] = 0;
    }

#ifdef __PSP__
    // its groups and, for a 2.0 trigger, what it does
    trig2_parse_object(obj, tokens, count);
    if (objects.id[obj] == BLUE_TP_PORTAL) note_teleport(obj, tokens, count);
#endif

#ifdef __PSP__
    free(tokens);
    free(obuf);
#else
    free_string_array(tokens, count);
#endif
    return 1;
}

#ifdef __PSP__
static void *objects_arena = NULL;
#endif

void free_arrays() {
#ifdef __PSP__
    if (objects_arena) { free(objects_arena); objects_arena = NULL; }
    if (hsv_arena)     { free(hsv_arena);     hsv_arena = NULL; }
    objects.main_col_HSV_enabled = objects.detail_col_HSV_enabled = NULL;
    free(objects.hsv_pool);
    objects.hsv_pool = NULL;
    objects.hsv_pool_count = objects.hsv_pool_cap = 0;
    objects.main_col_HSV_idx = objects.detail_col_HSV_idx = NULL;
    objects.random = NULL;
    objects.id = NULL;
    objects.x = objects.y = objects.rotation = NULL;
    objects.zlayer = NULL;
    objects.zorder = NULL;
    objects.trig_duration = objects.opacity = objects.width = objects.height = NULL;
    objects.v1p9_col_channel = objects.col_channel = objects.detail_col_channel = objects.target_color_id = NULL;
    objects.hitbox_counter = objects.transition_applied = NULL;
    objects.trig_colorR = objects.trig_colorG = objects.trig_colorB = objects.orientation = NULL;
    objects.tintGround = objects.p1_color = objects.p2_color = objects.blending = NULL;
    objects.touch_triggered = objects.flippedH = objects.flippedV = objects.toggled = NULL;
    objects.obj_flags = objects.activated = objects.collided = NULL;
#else
    if (objects.random)             { free(objects.random);             objects.random = NULL; }
    if (objects.id)                 { free(objects.id);                 objects.id = NULL; }
    if (objects.x)                  { free(objects.x);                  objects.x = NULL; }
    if (objects.y)                  { free(objects.y);                  objects.y = NULL; }
    if (objects.rotation)           { free(objects.rotation);           objects.rotation = NULL; }
    if (objects.zlayer)             { free(objects.zlayer);             objects.zlayer = NULL; }
    if (objects.zorder)             { free(objects.zorder);             objects.zorder = NULL; }
    if (objects.trig_duration)      { free(objects.trig_duration);      objects.trig_duration = NULL; }
    if (objects.opacity)            { free(objects.opacity);            objects.opacity = NULL; }
    if (objects.width)              { free(objects.width);              objects.width = NULL; }
    if (objects.height)             { free(objects.height);             objects.height = NULL; }
    if (objects.v1p9_col_channel)   { free(objects.v1p9_col_channel);   objects.v1p9_col_channel = NULL; }
    if (objects.col_channel)        { free(objects.col_channel);        objects.col_channel = NULL; }
    if (objects.detail_col_channel) { free(objects.detail_col_channel); objects.detail_col_channel = NULL; }
    if (objects.target_color_id)    { free(objects.target_color_id);    objects.target_color_id = NULL; }
    if (objects.hitbox_counter)     { free(objects.hitbox_counter);     objects.hitbox_counter = NULL; }
    if (objects.transition_applied) { free(objects.transition_applied); objects.transition_applied = NULL; }
    if (objects.trig_colorR)        { free(objects.trig_colorR);        objects.trig_colorR = NULL; }
    if (objects.trig_colorG)        { free(objects.trig_colorG);        objects.trig_colorG = NULL; }
    if (objects.trig_colorB)        { free(objects.trig_colorB);        objects.trig_colorB = NULL; }
    if (objects.orientation)        { free(objects.orientation);        objects.orientation = NULL; }
    if (objects.tintGround)         { free(objects.tintGround);         objects.tintGround = NULL; }
    if (objects.p1_color)           { free(objects.p1_color);           objects.p1_color = NULL; }
    if (objects.p2_color)           { free(objects.p2_color);           objects.p2_color = NULL; }
    if (objects.blending)           { free(objects.blending);           objects.blending = NULL; }
    if (objects.touch_triggered)    { free(objects.touch_triggered);    objects.touch_triggered = NULL; }
    if (objects.flippedH)           { free(objects.flippedH);           objects.flippedH = NULL; }
    if (objects.flippedV)           { free(objects.flippedV);           objects.flippedV = NULL; }
    if (objects.toggled)            { free(objects.toggled);            objects.toggled = NULL; }
    if (objects.activated)          { free(objects.activated);          objects.activated = NULL; }
    if (objects.collided)           { free(objects.collided);           objects.collided = NULL; }
#endif
}

bool init_arrays(int count) {
#ifdef __PSP__
    // Single contiguous arena for all object arrays: eliminates 31-way heap
    // fragmentation across level loads/unloads and cuts ~12 bytes/object.
    size_t n = (size_t)count;
    size_t a4 = (n * 4 + 3) & ~(size_t)3;
    size_t a2 = (n * 2 + 3) & ~(size_t)3;
    size_t a1 = (n * 1 + 3) & ~(size_t)3;
    size_t total = 7 * a4 + 7 * a2 + 18 * a1;
    objects_arena = calloc(1, total);
    if (!objects_arena) return false;
    u8 *p = (u8 *)objects_arena;
    objects.x                  = (float *)p; p += a4;
    objects.y                  = (float *)p; p += a4;
    objects.rotation           = (float *)p; p += a4;
    objects.trig_duration      = (float *)p; p += a4;
    objects.opacity            = (float *)p; p += a4;
    objects.width              = (float *)p; p += a4;
    objects.height             = (float *)p; p += a4;
    objects.random             = (u16 *)p;   p += a2;
    objects.id                 = (u16 *)p;   p += a2;
    objects.zorder             = (s16 *)p;   p += a2;
    objects.v1p9_col_channel   = (unsigned short *)p; p += a2;
    objects.col_channel        = (unsigned short *)p; p += a2;
    objects.detail_col_channel = (unsigned short *)p; p += a2;
    objects.target_color_id    = (unsigned short *)p; p += a2;
    objects.zlayer             = (s8 *)p;             p += a1;
    objects.hitbox_counter     = (unsigned char *)p;  p += a1;
    objects.transition_applied = (unsigned char *)p;  p += a1;
    objects.trig_colorR        = (unsigned char *)p;  p += a1;
    objects.trig_colorG        = (unsigned char *)p;  p += a1;
    objects.trig_colorB        = (unsigned char *)p;  p += a1;
    objects.orientation        = (unsigned char *)p;  p += a1;
    objects.tintGround         = (bool *)p;           p += a1;
    objects.p1_color           = (bool *)p;           p += a1;
    objects.p2_color           = (bool *)p;           p += a1;
    objects.blending           = (bool *)p;           p += a1;
    objects.touch_triggered    = (bool *)p;           p += a1;
    objects.flippedH           = (bool *)p;           p += a1;
    objects.flippedV           = (bool *)p;           p += a1;
    objects.toggled            = (bool *)p;           p += a1;
    objects.activated          = (u8 *)p;             p += a1;
    objects.collided           = (u8 *)p;             p += a1;
    objects.obj_flags          = (u8 *)p;             p += a1;
    return true;
#else
    objects.random = malloc(sizeof(u16) * count);
    if (!objects.random) return false;

    objects.id = malloc(sizeof(int) * count);
    if (!objects.id) return false;
    
    objects.x = malloc(sizeof(float) * count);
    if (!objects.x) return false;
    
    objects.y = malloc(sizeof(float) * count);
    if (!objects.y) return false;

    objects.rotation = malloc(sizeof(float) * count);
    if (!objects.rotation) return false;

    objects.zlayer = malloc(sizeof(int) * count);
    if (!objects.zlayer) return false;
    
    objects.zorder = malloc(sizeof(int) * count);
    if (!objects.zorder) return false;
    
    objects.trig_duration = malloc(sizeof(float) * count);
    if (!objects.trig_duration) return false;
    
    objects.opacity = malloc(sizeof(float) * count);
    if (!objects.opacity) return false;
    
    objects.width = malloc(sizeof(float) * count);
    if (!objects.width) return false;
    
    objects.height = malloc(sizeof(float) * count);
    if (!objects.height) return false;

    objects.v1p9_col_channel = malloc(sizeof(unsigned short) * count);
    if (!objects.v1p9_col_channel) return false;
    
    objects.col_channel = malloc(sizeof(unsigned short) * count);
    if (!objects.col_channel) return false;
    
    objects.detail_col_channel = malloc(sizeof(unsigned short) * count);
    if (!objects.detail_col_channel) return false;
    
    objects.target_color_id = malloc(sizeof(unsigned short) * count);
    if (!objects.target_color_id) return false;
    
    objects.hitbox_counter = malloc(sizeof(unsigned short) * count);
    if (!objects.hitbox_counter) return false;

    objects.transition_applied = malloc(sizeof(unsigned char) * count);
    if (!objects.transition_applied) return false;
    
    objects.trig_colorR = malloc(sizeof(unsigned char) * count);
    if (!objects.trig_colorR) return false;
    
    objects.trig_colorG = malloc(sizeof(unsigned char) * count);
    if (!objects.trig_colorG) return false;
    
    objects.trig_colorB = malloc(sizeof(unsigned char) * count);
    if (!objects.trig_colorB) return false;
    
    objects.orientation = malloc(sizeof(unsigned char) * count);
    if (!objects.orientation) return false;
    
    objects.tintGround = malloc(sizeof(bool) * count);
    if (!objects.tintGround) return false;
    
    objects.p1_color = malloc(sizeof(bool) * count);
    if (!objects.p1_color) return false;
    
    objects.p2_color = malloc(sizeof(bool) * count);
    if (!objects.p2_color) return false;
    
    objects.blending = malloc(sizeof(bool) * count);
    if (!objects.blending) return false;
    
    objects.touch_triggered = malloc(sizeof(bool) * count);
    if (!objects.touch_triggered) return false;
    
    objects.flippedH = malloc(sizeof(bool) * count);
    if (!objects.flippedH) return false;
    
    objects.flippedV = malloc(sizeof(bool) * count);
    if (!objects.flippedV) return false;
    
    objects.toggled = malloc(sizeof(bool) * count);
    if (!objects.toggled) return false;
    
    objects.activated = malloc(sizeof(u8) * count);
    if (!objects.activated) return false;
    
    objects.collided = malloc(sizeof(u8) * count);
    if (!objects.collided) return false;
#ifdef __PSP__
    objects.obj_flags = calloc(count, sizeof(u8));
    if (!objects.obj_flags) return false;
#endif

    // Initialize the values
    memset(objects.random,             0, sizeof(int) * count);
    memset(objects.id,                 0, sizeof(int) * count);
    memset(objects.x,                  0, sizeof(float) * count);
    memset(objects.y,                  0, sizeof(float) * count);
    memset(objects.rotation,           0, sizeof(float) * count);
    memset(objects.zlayer,             0, sizeof(int) * count);
    memset(objects.zorder,             0, sizeof(int) * count);
    memset(objects.trig_duration,      0, sizeof(float) * count);
    memset(objects.opacity,            0, sizeof(float) * count);
    memset(objects.width,              0, sizeof(float) * count);
    memset(objects.height,             0, sizeof(float) * count);
    memset(objects.v1p9_col_channel,   0, sizeof(unsigned short) * count);
    memset(objects.col_channel,        0, sizeof(unsigned short) * count);
    memset(objects.detail_col_channel, 0, sizeof(unsigned short) * count);
    memset(objects.target_color_id,    0, sizeof(unsigned short) * count);
    memset(objects.hitbox_counter,     0, sizeof(unsigned short) * count);
    memset(objects.transition_applied, 0, sizeof(unsigned char) * count);
    memset(objects.trig_colorR,        0, sizeof(unsigned char) * count);
    memset(objects.trig_colorG,        0, sizeof(unsigned char) * count);
    memset(objects.trig_colorB,        0, sizeof(unsigned char) * count);
    memset(objects.orientation,        0, sizeof(unsigned char) * count);
    memset(objects.tintGround,         0, sizeof(bool) * count);
    memset(objects.p1_color,           0, sizeof(bool) * count);
    memset(objects.p2_color,           0, sizeof(bool) * count);
    memset(objects.blending,           0, sizeof(bool) * count);
    memset(objects.touch_triggered,    0, sizeof(bool) * count);
    memset(objects.flippedH,           0, sizeof(bool) * count);
    memset(objects.flippedV,           0, sizeof(bool) * count);
    memset(objects.toggled,            0, sizeof(bool) * count);
    memset(objects.activated,          0, sizeof(u8) * count);
    memset(objects.collided,           0, sizeof(u8) * count);

    return true;
#endif
}

int compare_coins(const void *a, const void *b) {
    const int *c1 = (const int *)a;
    const int *c2 = (const int *)b;

    return objects.x[*c1] - objects.x[*c2];
}

#ifdef __PSP__
extern int psp_counter_probe;
#endif

int parse_string(const char *levelString) {
    int sectionCount = 0;

    // Split the string in object sections
#ifdef __PSP__
    // one copy of the level, split in place: the tokenizer here used to make
    // a separate block for every section (one per object), which on a big
    // level is a heap full of small blocks of the same total size
    char *section_buf = NULL;
    char **sections = NULL;
    if (levelString) {
        size_t n = strlen(levelString);
        section_buf = malloc(n + 1);
        if (section_buf) {
            memcpy(section_buf, levelString, n + 1);
            char *end = section_buf + n;
            for (char *q = section_buf; q < end; q++) if (*q == ';') *q = '\0';
            // the sections, skipping the empty ones (the tokenizer this
            // replaces dropped them too: the indices must not move)
            int cnt = 1;
            for (char *q = section_buf; q < end; q++) if (!*q && q + 1 < end) cnt++;
            sections = malloc(sizeof(char *) * cnt);
            if (sections) {
                int k = 0;
                char *q = section_buf;
                while (q < end) {
                    if (*q) {
                        sections[k++] = q;
                        while (q < end && *q) q++;
                    } else {
                        q++;
                    }
                }
                sectionCount = k;
            }
        }
    }
    if (!sections) sectionCount = 0;
#else
    char **sections = split_string(levelString, ';', &sectionCount, false);
#endif

    if (sectionCount < 1) {
        output_log("Level string missing sections!\n");
        #ifdef __PSP__
        free(sections); free(section_buf);
#else
        free_string_array(sections, sectionCount);
#endif
        return 3;
    }
    
    int objectCount = sectionCount - 1;
    int totalCount = objectCount;
#ifdef __PSP__
    // room for the teleports' ways out
    tp_count = 0;
    totalCount += count_teleports(sections + 1, objectCount);
    text_objects_clear();
#endif

    printf("%d\n", objectCount);

#ifdef __PSP__
    // Safe RAM guard (especially for PSP-1000 / 24 MB user RAM):
    // Probe the actual malloc heap (psp_max_free_block), not kernel memory,
    // and refuse to allocate if the level's estimated footprint won't fit.
    {
        size_t est_bytes = (size_t)totalCount * 95u + 1536u * 1024u;
        size_t max_free = psp_max_free_block();
        if (max_free < est_bytes) {
            output_log("Level too large for available RAM: %d objs (est %u KB, max free %u KB)\n",
                       totalCount, (unsigned)(est_bytes / 1024u), (unsigned)(max_free / 1024u));
            free(sections); free(section_buf);
            return 4;
        }
    }
#endif

    if (!init_arrays(totalCount)) {
        output_log("Failed to allocate object array\n");
#ifdef __PSP__
        free(sections); free(section_buf);
#else
        free_string_array(sections, sectionCount);
#endif
        return 4;
    }

    objects.count = totalCount;

    // Auto-LDM for heavy levels on PSP (or when GMD requests it via kA15)
    {
        bool gmd_ldm = false;
        char *ldm_data = get_metadata_value(levelString, "kA15");
        if (ldm_data) { gmd_ldm = atoi(ldm_data) != 0; free(ldm_data); }
        // gd3ds-2.1: the player chooses LDM per level (the level options'
        // checkbox; here the pause menu's Performance toggle writes it). An
        // explicit choice wins; only a level without one gets the heuristic
        const LevelData *ld = state.custom_level ? &level_data : &main_level_data[curr_level_id];
        bool force;
        if (ld->ldm_set > 0) force = true;
        else if (ld->ldm_set < 0) force = false;
        else force = gmd_ldm || (objects.count > 35000);
        level_info.force_low_detail = force;
        if (level_info.force_low_detail) {
            if (!ldm_overridden) { ldm_saved = settingsState.lowDetailMode; ldm_overridden = true; }
            settingsState.lowDetailMode = true;
            output_log("LDM forced (gmd=%d choice=%d objects=%d)\n", gmd_ldm, ld->ldm_set, objects.count);
        }
    }


    printf("Parsing string and converting objects...\n");
    printf("Aproximately %d bytes of pure objects\n", sizeof(ObjectsArray) * objectCount);
    
    coin_count = 0;
#ifdef __PSP__
    col_reset_used();
#endif

    for (int i = 0; i < objectCount; i++) {
        // Parse
        if (!parse_gd_object(sections[i + 1], i)) {
            output_log("Failed to parse object %d\n", i);
            #ifdef __PSP__
        free(sections); free(section_buf);
#else
        free_string_array(sections, sectionCount);
#endif
            return 5;
        }

        assign_object_to_section(i);
    }

#ifdef __PSP__
    // each teleport's way out: the way in's keys (its groups, colors, ...),
    // then its own id and place. As wiidash: a bit behind it, facing the
    // other way (the way in mirrored: turned 180 it came out upside down)
    int out = objectCount;
    for (int k = 0; k < tp_count && out < totalCount; k++) {
        int in = tp_in[k];
        float rot = objects.rotation[in];
        float x = objects.x[in] - 10 * fabsf(cosf(DegToRad(rot)));
        float y = objects.y[in] + tp_dy[k];
        const char *src = sections[in + 1];
        size_t len = strlen(src) + 96;
        char *str = malloc(len);
        if (!str) break;
        snprintf(str, len, "%s,1,%d,2,%.3f,3,%.3f,6,%.3f,4,%d,5,%d", src, ORANGE_TP_PORTAL, x, y, rot,
                 !objects.flippedH[in], objects.flippedV[in]);
        int ok = parse_gd_object(str, out);
        free(str);
        if (!ok) break;
        tp_out[k] = out;
        assign_object_to_section(out);
        out++;
    }
#endif

    qsort(coin_ids, coin_count, sizeof(int), compare_coins);

    // Set IDs here
    for (int i = 0; i < coin_count; i++) {
        objects.coin_id[coin_ids[i]] = i;
        //output_log("Le coin %d on objeto %d\n", i, coin_ids[i]);
    }

#ifdef __PSP__
#ifdef __PSP__
    psp_counter_probe = 60;
#endif
    trig2_level_loaded();
#endif
    
    level_info.last_obj_x += (11 * 30.f);

    #ifdef __PSP__
        free(sections); free(section_buf);
#else
        free_string_array(sections, sectionCount);
#endif

    return 0;
}

void set_color_channels() {
#ifdef __PSP__
    bool has_ground_2 = false;
#endif

    for (int i = 0; i < channelCount; i++) {
        GDColorChannel colorChannel = colorChannels[i];
#ifdef __PSP__
        // 2.0's ids: 1009 is the grounds' second layer, 1010-1012 the
        // black/white/lighter ones (this game numbers those elsewhere)
        int id = v2_channel(colorChannel.channelID);
#else
        int id = colorChannel.channelID;
#endif

        switch (id) {
            case CHANNEL_P1:
            case CHANNEL_P2:
                break;
#ifdef __PSP__
            // GD's own black, white and lighter (1010-1012): fixed colors.
            // Levels save them too, as a placeholder white, which GD ignores
            // (Fingerdash's: its black monsters and bat came out white)
            case CHANNEL_V2_BLACK:
            case CHANNEL_V2_WHITE:
            case CHANNEL_V2_LIGHTER:
                break;
#endif

            default:
#ifdef __PSP__
                // every channel a 2.0 level can set: 1-999, and the 1000+
                // ones too (P1/P2 aside: those come from the profile)
                if (id > 0 && id < COL_CHANNEL_LAST) {
                    if (id == CHANNEL_GROUND_2) has_ground_2 = true;
#else
                if (!(id > COL_4 && id < CHANNEL_BG) && id < CHANNEL_P1) {
#endif
                    int chan = get_col_channel_index(id);

                    memset(&channels[chan], 0, sizeof(ColorChannel));
                    Color color;
                    color.r = colorChannel.fromRed;
                    color.g = colorChannel.fromGreen;
                    color.b = colorChannel.fromBlue;

                    channels[chan].blending = colorChannel.blending;

                    channels[chan].color = color;

                    if (colorChannel.playerColor == 1) channels[chan].color = get_p2_if_black(p1_color);
                    if (colorChannel.playerColor == 2) channels[chan].color = get_p1_if_black(p2_color); 

                    if (id == CHANNEL_OBJ) {
                        channels[get_col_channel_index(CHANNEL_OBJ_BLENDING)].color = color;
                    }

#ifdef __PSP__
                    col_note_used(id);
                    channels[chan].alpha = 255;
                    if (colorChannel.v2) {
                        channels[chan].alpha = (u8)(CLAMP(colorChannel.opacity, 0.f, 1.f) * 255);
                        if (colorChannel.copy_id > 0) {
                            col_set_copy(id, v2_channel(colorChannel.copy_id), colorChannel.h, colorChannel.s,
                                         colorChannel.v, colorChannel.s_add, colorChannel.v_add);
                        }
                    }
#endif
                }
        }
    }

#ifdef __PSP__
    // a level that colors only the ground still needs the second layer's: its
    // top strip would be the default blue
    if (!has_ground_2) {
        int g1 = get_col_channel_index(CHANNEL_GROUND);
        int g2 = get_col_channel_index(CHANNEL_GROUND_2);
        channels[g2].color = channels[g1].color;
        channels[g2].alpha = channels[g1].alpha;
    }
#endif
}

const char *default_name = "Unknown";

void load_level_info(char *data, char *level_string) {
    char *gdlvl_xml = NULL;
    const char *xml_data = data;
    if (data && strncmp(data, "<?xml", 5) != 0 && strncmp(data, "<plist", 6) != 0 && strncmp(data, "<d>", 3) != 0) {
        char *b64 = strdup(data);
        if (b64) {
            for (char *p = b64; *p; ) {
                unsigned char c = (unsigned char)*p;
                if (c==' '||c=='\n'||c=='\r'||c=='\t'||c==',') { memmove(p, p+1, strlen(p)); continue; }
                p++;
            }
            gdlvl_xml = decompress_gdlvl_data(b64);
            free(b64);
            if (gdlvl_xml) xml_data = gdlvl_xml;
        }
    }

    char *gmd_song_id = extract_gmd_key(xml_data, "k8", "i");
    if (!gmd_song_id) {
        level_info.song_id = 0; // Stereo Madness
    } else {
        level_info.song_id = atoi(gmd_song_id); // Official song id
        free(gmd_song_id);
    }

    char *gmd_custom_song_id = extract_gmd_key(xml_data, "k45", "i");
    if (!gmd_custom_song_id) {
        level_info.custom_song_id = -1;
    } else {
        level_info.custom_song_id = atoi(gmd_custom_song_id); // Custom song id
        free(gmd_custom_song_id);
    }
    
    char *gmd_song_offset = get_metadata_value(level_string, "kA13");
    if (gmd_song_offset) {
        level_info.song_offset = atof(gmd_song_offset);
        free(gmd_song_offset);
    } else {
        level_info.song_offset = 0;
    }

    char *background_data = get_metadata_value(level_string, "kA6");
    if (background_data) {
        level_info.background_id = CLAMP(atoi(background_data) - 1, 0, BG_COUNT - 1);
        free(background_data);
    } else {
        level_info.background_id = 0;
    }

    char *ground_data = get_metadata_value(level_string, "kA7");
    if (ground_data) {
        level_info.ground_id = CLAMP(atoi(ground_data) - 1, 0, G_COUNT - 1);
        free(ground_data);
    } else {
        level_info.ground_id = 0;
    }

    // the ground line's style: 0 is 1.9's, 1 and 2 are the ones 2.0 added
    // (missing on older levels, which are 0)
    char *line_data = get_metadata_value(level_string, "kA17");
    if (line_data) {
        level_info.ground_line_id = CLAMP(atoi(line_data), 0, GROUND_LINES - 1);
        free(line_data);
    } else {
        level_info.ground_line_id = 0;
    }
    
    char *gamemode_data = get_metadata_value(level_string, "kA2");
#ifdef __PSP__
    level_info.initial_robot = false;
    level_info.initial_spider = false;
    if (gamemode_data) {
        int gm = atoi(gamemode_data);
        if (gm == 5) {
            level_info.initial_gamemode = GAMEMODE_PLAYER;
            level_info.initial_robot = true;
        } else if (gm >= 6) {
            // 6 spider (and any later cube-variant, for now)
            level_info.initial_gamemode = GAMEMODE_PLAYER;
            level_info.initial_spider = true;
        } else {
            level_info.initial_gamemode = CLAMP(gm, 0, GAMEMODE_COUNT - 1);
        }
        free(gamemode_data);
    } else {
        level_info.initial_gamemode = GAMEMODE_PLAYER;
    }
#else
    if (gamemode_data) {
        level_info.initial_gamemode = CLAMP(atoi(gamemode_data), 0, GAMEMODE_COUNT - 1);
        free(gamemode_data);
    } else {
        level_info.initial_gamemode = GAMEMODE_PLAYER;
    }
#endif

    char *mini_data = get_metadata_value(level_string, "kA3");
    if (mini_data) {
        level_info.initial_mini = atoi(mini_data) != 0;    
        free(mini_data);
    } else {
        level_info.initial_mini = 0; 
    }

    char *speed_data = get_metadata_value(level_string, "kA4");
    if (speed_data) {
        level_info.initial_speed = CLAMP(atoi(speed_data), 0, SPEED_COUNT - 1);
        if (level_info.initial_speed == 0) level_info.initial_speed = SPEED_NORMAL;
        else if (level_info.initial_speed == 1) level_info.initial_speed = SPEED_SLOW;
        free(speed_data);
    } else {
        level_info.initial_speed = SPEED_NORMAL;
    }

    char *dual_data = get_metadata_value(level_string, "kA8");
    if (dual_data) {
        level_info.initial_dual = atoi(dual_data) != 0;
        free(dual_data);
    } else {
        level_info.initial_dual = 0; 
    }

    char *upsidedown_data = get_metadata_value(level_string, "kA11");
    if (upsidedown_data) {
        level_info.initial_upsidedown = atoi(upsidedown_data) != 0;
        free(upsidedown_data);
    } else {
        level_info.initial_upsidedown = 0; 
    }

    // level font (kA18): 0 = Pusab/bigFont, 1..12 = gjFont01..12 (GD 2.0/2.1)
    char *font_data = get_metadata_value(level_string, "kA18");
    int font_index = 0;
    if (font_data) {
        font_index = CLAMP(atoi(font_data), 0, LEVEL_FONT_COUNT - 1);
        free(font_data);
    }
    level_fonts_load(font_index);

    char *level_name_data = extract_gmd_key(xml_data, "k2", "s");
    if (level_name_data) {
        snprintf(level_info.level_name, sizeof(level_info.level_name), "%s", level_name_data);
        free(level_name_data);
    } else {
        snprintf(level_info.level_name, sizeof(level_info.level_name), "%s", default_name);
    }

    char *creator_name_data = extract_gmd_key(xml_data, "k5", "s");
    if (creator_name_data) {
        snprintf(level_info.creator_name, sizeof(level_info.creator_name), "%s", creator_name_data);
        free(creator_name_data);
    } else {
        snprintf(level_info.creator_name, sizeof(level_info.creator_name), "%s", default_name);
    }
    if (gdlvl_xml) free(gdlvl_xml);
}

int load_level(char *path) {
    size_t out;
#ifdef __PSP__
    psp_log_memory("load start");
#endif
    char *level = read_file(path, &out);
    if (!level) return 1;

    char *data = decompress_level(level);
    if (!data) {
        // don't leak the file (a failed open left the heap smaller each time)
        free(level);
#ifdef __PSP__
        psp_log_memory("load failed (decompress)");
#endif
        return 2;
    }

    // Get level starting colors
    char *metaStr = get_metadata_value(data, "kS38");
    channelCount = parse_color_channels(metaStr, &colorChannels);

    // Fallback to pre 2.0 color keys
    if (!channelCount) {
        channelCount = parse_old_channels(data, &colorChannels);
    }

    load_level_info(level, data);
    // Free raw .gmd file buffer before parsing objects to cut peak RAM by 1-2 MB
    free(level);
    level = NULL;

    // Minimum size
    level_info.last_obj_x = 570.f;

    int returned = parse_string(data);

    free(data);
    free(metaStr);

    if (returned) {
        // free the half-built level, so opening another one starts clean
        unload_level();
#ifdef __PSP__
        psp_log_memory("load failed (parse)");
#endif
        return returned;
    }

    init_col_channels();
    set_color_channels();

#ifdef __PSP__
    // the 2.0 sheet only for a level with 2.0 objects or the robot (before
    // the pulse rods' sprites below: loading it redoes the sprites)
    bool v2 = level_info.initial_robot;
    for (int i = 0; i < objects.count && !v2; i++) v2 = objects.id[i] >= ROBOT_PORTAL;
    v2_sheet_need(v2);

    // the spiders' sheet only for a level with the 2.1 spider (its portal or
    // the level starting in it)
    bool spider = level_info.initial_spider;
    for (int i = 0; i < objects.count && !spider; i++) spider = objects.id[i] == SPIDER_PORTAL;
    spiders_sheet_need(spider);

    // 2.1 object/animation sheets only when the level actually uses 2.1 ids
    bool p21 = false;
    for (int i = 0; i < objects.count && !p21; i++) p21 = objects.id[i] >= 914;
    p21_sheet_need(p21);
#endif

    // Set pulserod pulse ball image
    current_pulserod_ball_image = game_objects[15].children[0].texture + (rand() % 3);

    C2D_SpriteFromSheet(&sprite_templates[15].child_templates[0], spriteSheet, current_pulserod_ball_image);
    C2D_SpriteSetCenter(&sprite_templates[15].child_templates[0], 0.5f, 0.5f);
    
    C2D_SpriteFromSheet(&sprite_templates[16].child_templates[0], spriteSheet, current_pulserod_ball_image);
    C2D_SpriteSetCenter(&sprite_templates[16].child_templates[0], 0.5f, 0.5f);

    C2D_SpriteFromSheet(&sprite_templates[17].child_templates[0], spriteSheet, current_pulserod_ball_image);
    C2D_SpriteSetCenter(&sprite_templates[17].child_templates[0], 0.5f, 0.5f);

#ifdef __PSP__
    psp_log_memory("level loaded");
#endif
    return 0;
}

void reload_level() {
    for (int i = 0; i < objects.count; i++) {
        objects.activated[i] = false;
        objects.collided[i] = false;
        objects.hitbox_counter[i] = 0;
        objects.transition_applied[i] = FADE_NONE;
        objects.toggled[i] = false;
        objects.opacity[i] = 1.f;
    }

    accumulator = 0.f;
    fixed_dt = true;

    init_col_channels();
    set_color_channels();
#ifdef __PSP__
    trig2_reset(); // groups back where they started
#endif
}

void unload_level() {
#ifdef __PSP__
    if (ldm_overridden) { settingsState.lowDetailMode = ldm_saved; ldm_overridden = false; }
    level_info.force_low_detail = false;
#endif
#ifdef __PSP__
    trig2_free();
    v2_sheet_need(false);
    spiders_sheet_need(false);
    p21_sheet_need(false);
#endif
    text_objects_clear();
    level_fonts_free();
    stop_mp3();
    free_arrays();
    free_sections();
    free_object_particles();
    
    channelCount = 0;
    if (colorChannels) {
        free(colorChannels);
        colorChannels = NULL;
    }
#ifdef __PSP__
    psp_log_memory("level unloaded");
#endif
}

char *get_level_name(char *data_ptr) {
    // .gdlvl files are base64(gzip(inner xml/plist)), so k2 isn't in raw data
    if (strncmp(data_ptr, "<?xml", 5) != 0 && strncmp(data_ptr, "<plist", 6) != 0 && strncmp(data_ptr, "<d>", 3) != 0) {
        char *b64 = strdup(data_ptr);
        if (b64) {
            // strip whitespace/newlines like the level loader does
            for (char *p = b64; *p; ) {
                unsigned char c = (unsigned char)*p;
                if (c==' '||c=='\n'||c=='\r'||c=='\t'||c==',') { memmove(p, p+1, strlen(p)); continue; }
                p++;
            }
            char *decompressed = decompress_gdlvl_data(b64);
            free(b64);
            if (decompressed) {
                char *name = extract_gmd_key((const char *)decompressed, "k2", "s");
                free(decompressed);
                if (name) return name;
            }
        }
    }
    return extract_gmd_key((const char *) data_ptr, "k2", "s");
}

char *load_user_song(int id, size_t *out_size) {
    char full_path[273];
    snprintf(full_path, sizeof(full_path), "%s/%d.mp3", USER_SONGS_DIR, id);
    return read_file(full_path, out_size);
}

bool check_song(int id) {
    char full_path[273];
    snprintf(full_path, sizeof(full_path), "%s/%d.mp3", USER_SONGS_DIR, id);
    return access(full_path, F_OK) == 0;
}