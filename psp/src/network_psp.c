/*
network_psp.c - Lightweight HTTP/1.0 client for GD 2.1 online levels on PSP.
Uses PSP SDK sockets (sceNet/sceNetInet/sceNetApctl/sceNetResolver) directly
over plain HTTP (port 80) to www.boomlings.com, keeping RAM overhead minimal
for PSP-1000 (Fat).
*/
#include <pspkernel.h>
#include <psputility.h>
#include <pspnet.h>
#include <pspnet_inet.h>
#include <pspnet_apctl.h>
#include <pspnet_resolver.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "../../source/utils/network.h"

extern void psp_log(const char *fmt, ...);

#define GD_HOST "www.boomlings.com"
#define GD_PORT 80
#define GD_SECRET "Wmfd2893gb7"
#define MAX_HTTP_RESPONSE (2 * 1024 * 1024) // 2 MB cap for safety on PSP-1000

static bool net_inited = false;
static bool net_connected = false;

int soc_init(void) {
    if (net_connected) return 0;

    if (!net_inited) {
        sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON);
        sceUtilityLoadNetModule(PSP_NET_MODULE_INET);

        int ret = sceNetInit(128 * 1024, 42, 4 * 1024, 42, 4 * 1024);
        if (ret < 0 && ret != (int)0x80410101) {
            psp_log("net: sceNetInit failed 0x%08x\n", ret);
            return -1;
        }
        ret = sceNetInetInit();
        if (ret < 0 && ret != (int)0x80410201) {
            psp_log("net: sceNetInetInit failed 0x%08x\n", ret);
            return -1;
        }
        ret = sceNetResolverInit();
        if (ret < 0 && ret != (int)0x80410401) {
            psp_log("net: sceNetResolverInit failed 0x%08x\n", ret);
            return -1;
        }
        ret = sceNetApctlInit(0x8000, 48);
        if (ret < 0 && ret != (int)0x80410a01) {
            psp_log("net: sceNetApctlInit failed 0x%08x\n", ret);
            return -1;
        }
        net_inited = true;
    }

    int state = 0;
    if (sceNetApctlGetState(&state) == 0 && state == PSP_NET_APCTL_STATE_GOT_IP) {
        net_connected = true;
        return 0;
    }

    // Connect to the first configured Wi-Fi profile (works in PPSSPP & real PSP)
    int ret = sceNetApctlConnect(1);
    if (ret < 0) {
        psp_log("net: sceNetApctlConnect(1) failed 0x%08x\n", ret);
        return -1;
    }

    // Wait up to ~8 seconds for IP
    for (int tries = 0; tries < 160; tries++) {
        if (sceNetApctlGetState(&state) < 0) break;
        if (state == PSP_NET_APCTL_STATE_GOT_IP) {
            net_connected = true;
            psp_log("net: connected (GOT_IP)\n");
            return 0;
        }
        if (state == PSP_NET_APCTL_STATE_DISCONNECTED && tries > 10) break;
        sceKernelDelayThread(50 * 1000);
    }

    psp_log("net: apctl timeout (state=%d)\n", state);
    return -1;
}

void soc_exit(void) {
    if (net_connected) {
        sceNetApctlDisconnect();
        net_connected = false;
    }
}

static int psp_resolve_host(const char *host, struct in_addr *out_addr) {
    if (inet_aton(host, out_addr)) return 0;

    static char resolver_buf[1024];
    int rid = 0;
    if (sceNetResolverCreate(&rid, resolver_buf, sizeof(resolver_buf)) < 0)
        return -1;
    int ret = sceNetResolverStartNtoA(rid, host, out_addr, 3, 2);
    sceNetResolverDelete(rid);
    return (ret < 0) ? -1 : 0;
}

static int psp_http_post(const char *host, int port, const char *path,
                         const char *post_body, char **out_data) {
    if (!out_data) return -1;
    *out_data = NULL;

    if (soc_init() < 0) return -1;

    struct in_addr addr;
    if (psp_resolve_host(host, &addr) < 0) {
        psp_log("net: resolve failed for %s\n", host);
        return -1;
    }

    int sock = sceNetInetSocket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        psp_log("net: socket failed\n");
        return -1;
    }

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr = addr;

    if (sceNetInetConnect(sock, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        psp_log("net: connect failed\n");
        sceNetInetClose(sock);
        return -1;
    }

    int body_len = (int)strlen(post_body);
    char req[1024];
    int req_len = snprintf(req, sizeof(req),
        "POST %s HTTP/1.0\r\n"
        "Host: %s\r\n"
        "User-Agent: \r\n"
        "Content-Type: application/x-www-form-urlencoded\r\n"
        "Content-Length: %d\r\n"
        "Connection: close\r\n"
        "\r\n"
        "%s",
        path, host, body_len, post_body);

    if (req_len <= 0 || req_len >= (int)sizeof(req)) {
        sceNetInetClose(sock);
        return -1;
    }

    int sent = 0;
    while (sent < req_len) {
        int n = sceNetInetSend(sock, req + sent, req_len - sent, 0);
        if (n <= 0) {
            sceNetInetClose(sock);
            return -1;
        }
        sent += n;
    }

    int rcvbuf = 65536;
    sceNetInetSetsockopt(sock, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));

    size_t cap = 32768;
    size_t len = 0;
    char *buf = malloc(cap);
    if (!buf) {
        sceNetInetClose(sock);
        return -1;
    }

    for (;;) {
        if (len + 16384 + 1 > cap) {
            size_t new_cap = cap * 2;
            if (new_cap > MAX_HTTP_RESPONSE) {
                free(buf);
                sceNetInetClose(sock);
                return -1;
            }
            char *nb = realloc(buf, new_cap);
            if (!nb) {
                free(buf);
                sceNetInetClose(sock);
                return -1;
            }
            buf = nb;
            cap = new_cap;
        }
        int n = sceNetInetRecv(sock, buf + len, 16384, 0);
        if (n <= 0) break;
        len += (size_t)n;
    }
    sceNetInetClose(sock);
    buf[len] = '\0';

    char *body = strstr(buf, "\r\n\r\n");
    if (!body) {
        free(buf);
        return -1;
    }
    body += 4;
    size_t out_len = len - (size_t)(body - buf);
    memmove(buf, body, out_len);
    buf[out_len] = '\0';

    *out_data = buf;
    return (int)out_len;
}

int get_level_from_id(char **out_data, int id) {
    char post[128];
    snprintf(post, sizeof(post), "secret=%s&levelID=%d&inc=0&extras=0", GD_SECRET, id);
    return psp_http_post(GD_HOST, GD_PORT, "/database/downloadGJLevel22.php", post, out_data);
}

int net_search_levels(char **out_data, int type, const char *query, int page,
                      const char *diff, const char *len, int star, int featured,
                      int demon_filter) {
    char post[512];
    int n = snprintf(post, sizeof(post),
        "secret=%s&gameVersion=21&binaryVersion=35&gdw=0&type=%d&str=%s&diff=%s&len=%s&page=%d&total=0&uncompleted=0&onlyCompleted=0&featured=%d&original=0&twoPlayer=0&coins=0&epic=0&star=%d",
        GD_SECRET, type, query ? query : "", diff ? diff : "-", len ? len : "-",
        page, featured ? 1 : 0, star ? 1 : 0);
    if (demon_filter >= 1 && demon_filter <= 5 && n > 0 && n < (int)sizeof(post) - 24) {
        snprintf(post + n, sizeof(post) - (size_t)n, "&demonFilter=%d", demon_filter);
    }
    return psp_http_post(GD_HOST, GD_PORT, "/database/getGJLevels21.php", post, out_data);
}

int net_get_song_info(char **out_data, int song_id) {
    char post[128];
    snprintf(post, sizeof(post), "secret=%s&songID=%d", GD_SECRET, song_id);
    return psp_http_post(GD_HOST, GD_PORT, "/database/getGJSongInfo.php", post, out_data);
}

static void url_decode_inplace(char *s) {
    char *r = s, *w = s;
    while (*r) {
        if (r[0] == '%' && r[1] && r[2]) {
            char hex[3] = { r[1], r[2], 0 };
            *w++ = (char)strtol(hex, NULL, 16);
            r += 3;
        } else {
            *w++ = *r++;
        }
    }
    *w = '\0';
}

int net_get_comments(char **out_data, int level_id, int page, int mode) {
    char post[160];
    snprintf(post, sizeof(post), "secret=%s&levelID=%d&page=%d&mode=%d&count=10",
             GD_SECRET, level_id, page, mode ? 1 : 0);
    return psp_http_post(GD_HOST, GD_PORT, "/database/getGJComments21.php", post, out_data);
}

// Stream an HTTP URL directly to a file in 4 KB chunks (minimal RAM for PSP-1000)
int net_download_file_cb(const char *url_in, const char *dest_path, net_progress_cb cb, void *ud) {
    if (!url_in || !dest_path) return -1;
    if (soc_init() < 0) return -1;

    char url[512];
    strncpy(url, url_in, sizeof(url) - 1);
    url[sizeof(url) - 1] = '\0';
    url_decode_inplace(url);

    // Strip http:// or https:// (PSP plain HTTP on port 80)
    char *p = url;
    if (strncmp(p, "http://", 7) == 0) p += 7;
    else if (strncmp(p, "https://", 8) == 0) p += 8;

    char *slash = strchr(p, '/');
    char host[128];
    const char *path = slash ? slash : "/";
    size_t hlen = slash ? (size_t)(slash - p) : strlen(p);
    if (hlen >= sizeof(host)) hlen = sizeof(host) - 1;
    memcpy(host, p, hlen);
    host[hlen] = '\0';

    struct in_addr addr;
    if (psp_resolve_host(host, &addr) < 0) return -1;

    int sock = sceNetInetSocket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return -1;

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(80);
    sa.sin_addr = addr;

    if (sceNetInetConnect(sock, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        sceNetInetClose(sock);
        return -1;
    }

    char req[768];
    int req_len = snprintf(req, sizeof(req),
        "GET %s HTTP/1.0\r\n"
        "Host: %s\r\n"
        "User-Agent: \r\n"
        "Connection: close\r\n\r\n",
        path, host);
    if (sceNetInetSend(sock, req, req_len, 0) <= 0) {
        sceNetInetClose(sock);
        return -1;
    }

    int rcvbuf = 65536;
    sceNetInetSetsockopt(sock, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));

    FILE *f = fopen(dest_path, "wb");
    if (!f) {
        sceNetInetClose(sock);
        return -1;
    }
    setvbuf(f, NULL, _IOFBF, 32768);

    const size_t BUF_SZ = 16384;
    char *buf = malloc(BUF_SZ);
    if (!buf) {
        fclose(f);
        sceNetInetClose(sock);
        return -1;
    }
    bool header_done = false;
    int total_written = 0;
    int content_len = 0;
    int last_cb = 0;
    for (;;) {
        int n = sceNetInetRecv(sock, buf, (int)BUF_SZ, 0);
        if (n <= 0) break;
        if (!header_done) {
            for (int i = 0; i + 3 < n; i++) {
                if (buf[i] == '\r' && buf[i+1] == '\n' && buf[i+2] == '\r' && buf[i+3] == '\n') {
                    buf[i] = '\0';
                    const char *cl = strstr(buf, "Content-Length:");
                    if (!cl) cl = strstr(buf, "content-length:");
                    if (cl) content_len = atoi(cl + 15);
                    header_done = true;
                    int body_off = i + 4;
                    if (body_off < n) {
                        fwrite(buf + body_off, 1, (size_t)(n - body_off), f);
                        total_written += (n - body_off);
                    }
                    break;
                }
            }
        } else {
            fwrite(buf, 1, (size_t)n, f);
            total_written += n;
        }
        if (cb && total_written - last_cb >= 65536) {
            last_cb = total_written;
            cb(total_written, content_len, ud);
        }
    }
    if (cb && total_written > 0) cb(total_written, content_len > 0 ? content_len : total_written, ud);
    free(buf);
    fclose(f);
    sceNetInetClose(sock);
    return (total_written > 0) ? total_written : -1;
}

int net_download_file(const char *url_in, const char *dest_path) {
    return net_download_file_cb(url_in, dest_path, NULL, NULL);
}
