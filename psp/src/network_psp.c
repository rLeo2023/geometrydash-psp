/*
network_psp.c - Lightweight HTTP/1.0 client for GD 2.1 online levels on PSP.
Uses PSP SDK sockets (sceNet/sceNetInet/sceNetApctl/sceNetResolver) directly
over plain HTTP (port 80) to www.boomlings.com, keeping RAM overhead minimal
for PSP-1000 (Fat).
*/
#include <pspkernel.h>
#include <psputility.h>
#include <psputility_netconf.h>
#include <pspnet.h>
#include <pspnet_inet.h>
#include <pspnet_apctl.h>
#include <pspnet_resolver.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <sys/time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "../../source/utils/network.h"

extern void psp_log(const char *fmt, ...);
extern void psp_utility_frame(void (*update_cb)(void));

#define GD_HOST "www.boomlings.com"
#define GD_PORT 80
#define GD_SECRET "Wmfd2893gb7"
#define MAX_HTTP_RESPONSE (2 * 1024 * 1024) // 2 MB cap for safety on PSP-1000

static bool net_inited = false;
static bool net_connected = false;

int soc_init(void) {
    if (net_inited) {
        int st = 0;
        if (sceNetApctlGetState(&st) == 0 && st == PSP_NET_APCTL_STATE_GOT_IP) {
            net_connected = true;
            return 0;
        }
        net_connected = false;
    }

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
            // Brief settle delay so gateway ARP/DNS is ready for the first request
            sceKernelDelayThread(250 * 1000);
            psp_log("net: connected (GOT_IP)\n");
            return 0;
        }
        if (state == PSP_NET_APCTL_STATE_DISCONNECTED && tries > 10) break;
        sceKernelDelayThread(50 * 1000);
    }

    psp_log("net: apctl timeout (state=%d)\n", state);
    return -1;
}

static bool netconf_done_flag = false;
static void netconf_update_cb(void) {
    switch (sceUtilityNetconfGetStatus()) {
        case PSP_UTILITY_DIALOG_VISIBLE:
            sceUtilityNetconfUpdate(1);
            break;
        case PSP_UTILITY_DIALOG_QUIT:
            sceUtilityNetconfShutdownStart();
            break;
        case PSP_UTILITY_DIALOG_NONE:
        case PSP_UTILITY_DIALOG_FINISHED:
            netconf_done_flag = true;
            break;
        default:
            break;
    }
}

int net_open_wifi_dialog(void) {
    if (!net_inited) {
        sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON);
        sceUtilityLoadNetModule(PSP_NET_MODULE_INET);
        int ret = sceNetInit(128 * 1024, 42, 4 * 1024, 42, 4 * 1024);
        if (ret < 0 && ret != (int)0x80410101) return -1;
        ret = sceNetInetInit();
        if (ret < 0 && ret != (int)0x80410201) return -1;
        ret = sceNetResolverInit();
        if (ret < 0 && ret != (int)0x80410401) return -1;
        ret = sceNetApctlInit(0x8000, 48);
        if (ret < 0 && ret != (int)0x80410a01) return -1;
        net_inited = true;
    }

    pspUtilityNetconfData data;
    memset(&data, 0, sizeof(data));
    data.base.size = sizeof(data);
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &data.base.language);
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_UNKNOWN, &data.base.buttonSwap);
    data.base.graphicsThread = 17;
    data.base.accessThread = 19;
    data.base.fontThread = 18;
    data.base.soundThread = 16;
    data.action = PSP_NETCONF_ACTION_CONNECTAP;

    if (sceUtilityNetconfInitStart(&data) < 0) return -1;
    netconf_done_flag = false;
    while (!netconf_done_flag)
        psp_utility_frame(netconf_update_cb);

    int state = 0;
    if (sceNetApctlGetState(&state) == 0 && state == PSP_NET_APCTL_STATE_GOT_IP) {
        net_connected = true;
        union SceNetApctlInfo ip_info, gw_info, dns_info;
        memset(&ip_info, 0, sizeof(ip_info));
        memset(&gw_info, 0, sizeof(gw_info));
        memset(&dns_info, 0, sizeof(dns_info));
        sceNetApctlGetInfo(PSP_NET_APCTL_INFO_IP, &ip_info);
        sceNetApctlGetInfo(PSP_NET_APCTL_INFO_GATEWAY, &gw_info);
        sceNetApctlGetInfo(PSP_NET_APCTL_INFO_PRIMDNS, &dns_info);
        psp_log("net: wifi dialog connected (GOT_IP) ip=%s gw=%s dns=%s\n",
                ip_info.ip, gw_info.gateway, dns_info.primaryDns);
        return 0;
    }
    net_connected = false;
    return -1;
}

void soc_exit(void) {
    if (net_connected) {
        sceNetApctlDisconnect();
        net_connected = false;
    }
}

// Minimal RFC 1035 DNS A-record resolver over UDP (8.8.8.8 / 1.1.1.1) with
// 3s select timeout and small in-memory cache. Avoids sceNetResolver hangs
// on real PSP 6.61 after sceUtilityNetconf.
typedef struct {
    char host[128];
    struct in_addr addr;
} DnsCacheEntry;

static DnsCacheEntry dns_cache[8];
static int dns_cache_count = 0;

static int psp_dns_query_udp(const char *host, const char *dns_ip, struct in_addr *out_addr) {
    uint8_t pkt[512];
    memset(pkt, 0, sizeof(pkt));
    // Header: ID=0x1234, Flags=0x0100 (RD), QDCOUNT=1
    pkt[0] = 0x12; pkt[1] = 0x34;
    pkt[2] = 0x01; pkt[3] = 0x00;
    pkt[4] = 0x00; pkt[5] = 0x01;

    int pos = 12;
    const char *p = host;
    while (*p && pos < 240) {
        const char *dot = strchr(p, '.');
        int len = dot ? (int)(dot - p) : (int)strlen(p);
        if (len <= 0 || len > 63 || pos + 1 + len >= 240) return -1;
        pkt[pos++] = (uint8_t)len;
        memcpy(pkt + pos, p, (size_t)len);
        pos += len;
        if (!dot) break;
        p = dot + 1;
    }
    pkt[pos++] = 0;
    // QTYPE = A (1), QCLASS = IN (1)
    pkt[pos++] = 0x00; pkt[pos++] = 0x01;
    pkt[pos++] = 0x00; pkt[pos++] = 0x01;

    int sock = sceNetInetSocket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) {
        psp_log("dns: socket err %d\n", sock);
        return -1;
    }

    struct sockaddr_in local_sa;
    memset(&local_sa, 0, sizeof(local_sa));
    local_sa.sin_len = sizeof(local_sa);
    local_sa.sin_family = AF_INET;
    local_sa.sin_port = 0;
    local_sa.sin_addr.s_addr = INADDR_ANY;
    int bret = sceNetInetBind(sock, (struct sockaddr *)&local_sa, sizeof(local_sa));

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_len = sizeof(sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons(53);
    inet_aton(dns_ip, &sa.sin_addr);

    int sret = sceNetInetSendto(sock, pkt, pos, 0, (struct sockaddr *)&sa, sizeof(sa));
    if (sret < 0) {
        psp_log("dns: sendto %s err %d (errno=%d)\n", dns_ip, sret, sceNetInetGetErrno());
        sceNetInetClose(sock);
        return -1;
    }

    struct SceNetInetPollfd pfd;
    pfd.fd = sock;
    pfd.events = SCE_NET_INET_POLLIN;
    pfd.revents = 0;
    int sel = sceNetInetPoll(&pfd, 1, 3000);
    if (sel <= 0 || !(pfd.revents & SCE_NET_INET_POLLIN)) {
        sceNetInetClose(sock);
        return -1;
    }

    uint8_t resp[512];
    int rlen = sceNetInetRecvfrom(sock, resp, sizeof(resp), 0, NULL, NULL);
    sceNetInetClose(sock);
    if (rlen < 12) {
        psp_log("dns: %s short rlen=%d\n", dns_ip, rlen);
        return -1;
    }

    int ancount = (resp[6] << 8) | resp[7];
    if (ancount <= 0) {
        psp_log("dns: %s ancount=0\n", dns_ip);
        return -1;
    }

    // Skip question section
    int off = 12;
    while (off < rlen && resp[off] != 0) {
        if ((resp[off] & 0xC0) == 0xC0) { off += 2; break; }
        off += 1 + resp[off];
    }
    if (off < rlen && resp[off] == 0) off++;
    off += 4; // QTYPE + QCLASS

    for (int i = 0; i < ancount && off + 12 <= rlen; i++) {
        // Skip name
        if ((resp[off] & 0xC0) == 0xC0) {
            off += 2;
        } else {
            while (off < rlen && resp[off] != 0) off += 1 + resp[off];
            if (off < rlen) off++;
        }
        if (off + 10 > rlen) break;
        int rtype = (resp[off] << 8) | resp[off + 1];
        int rdlen = (resp[off + 8] << 8) | resp[off + 9];
        off += 10;
        if (off + rdlen > rlen) break;
        if (rtype == 1 && rdlen == 4) {
            memcpy(&out_addr->s_addr, resp + off, 4);
            return 0;
        }
        off += rdlen;
    }
    return -1;
}

static int psp_resolve_host(const char *host, struct in_addr *out_addr) {
    if (inet_aton(host, out_addr)) return 0;

    for (int i = 0; i < dns_cache_count; i++) {
        if (strcmp(dns_cache[i].host, host) == 0) {
            *out_addr = dns_cache[i].addr;
            return 0;
        }
    }

    union SceNetApctlInfo info;
    bool has_prim = (sceNetApctlGetInfo(PSP_NET_APCTL_INFO_PRIMDNS, &info) == 0 && info.primaryDns[0]);

    for (int attempt = 0; attempt < 2; attempt++) {
        if (has_prim && psp_dns_query_udp(host, info.primaryDns, out_addr) == 0) {
            if (dns_cache_count < 8) {
                strncpy(dns_cache[dns_cache_count].host, host, sizeof(dns_cache[0].host) - 1);
                dns_cache[dns_cache_count].host[sizeof(dns_cache[0].host) - 1] = '\0';
                dns_cache[dns_cache_count].addr = *out_addr;
                dns_cache_count++;
            }
            return 0;
        }

        if (psp_dns_query_udp(host, "8.8.8.8", out_addr) == 0 ||
            psp_dns_query_udp(host, "1.1.1.1", out_addr) == 0) {
            if (dns_cache_count < 8) {
                strncpy(dns_cache[dns_cache_count].host, host, sizeof(dns_cache[0].host) - 1);
                dns_cache[dns_cache_count].host[sizeof(dns_cache[0].host) - 1] = '\0';
                dns_cache[dns_cache_count].addr = *out_addr;
                dns_cache_count++;
            }
            return 0;
        }
        if (attempt == 0) sceKernelDelayThread(200 * 1000);
    }
    return -1;
}

static int psp_http_post(const char *host, int port, const char *path,
                         const char *post_body, char **out_data) {
    if (!out_data) return -1;
    *out_data = NULL;

    psp_log("net: post %s%s\n", host, path);
    if (soc_init() < 0) return -1;

    struct in_addr addr;
    if (psp_resolve_host(host, &addr) < 0) {
        psp_log("net: resolve failed for %s\n", host);
        return -1;
    }
    psp_log("net: resolved %s -> %s\n", host, inet_ntoa(addr));

    int sock = sceNetInetSocket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        psp_log("net: socket failed\n");
        return -1;
    }

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_len = sizeof(sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr = addr;

    if (sceNetInetConnect(sock, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        psp_log("net: connect failed\n");
        sceNetInetClose(sock);
        return -1;
    }
    psp_log("net: connected, sending %d bytes\n", (int)strlen(post_body));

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

    size_t cap = 65536;
    size_t len = 0;
    char *buf = malloc(cap);
    if (!buf) {
        sceNetInetClose(sock);
        return -1;
    }

    int content_len = -1;
    size_t hdr_end = 0;
    bool timed_out = false;
    for (;;) {
        if (len + 32768 + 1 > cap) {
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
        struct SceNetInetPollfd pfd;
        pfd.fd = sock;
        pfd.events = SCE_NET_INET_POLLIN;
        pfd.revents = 0;
        int sel = sceNetInetPoll(&pfd, 1, 15000);
        if (sel <= 0) {
            psp_log("net: recv timeout/err (poll=%d, len=%u, cl=%d)\n", sel, (unsigned)len, content_len);
            timed_out = true;
            break;
        }
        int n = sceNetInetRecv(sock, buf + len, 32768, 0);
        if (n <= 0) break;
        len += (size_t)n;
        buf[len] = '\0';
        if (hdr_end == 0) {
            char *hend = strstr(buf, "\r\n\r\n");
            if (hend) {
                hdr_end = (size_t)(hend - buf) + 4;
                const char *cl = strstr(buf, "Content-Length:");
                if (!cl) cl = strstr(buf, "content-length:");
                if (cl && cl < hend) content_len = atoi(cl + 15);
            }
        }
        if (hdr_end > 0 && content_len >= 0 && (int)(len - hdr_end) >= content_len) {
            break;
        }
    }
    sceNetInetClose(sock);
    psp_log("net: recv done (%u bytes)\n", (unsigned)len);
    if (timed_out && (hdr_end == 0 || content_len < 0 || (int)(len - hdr_end) < content_len)) {
        free(buf);
        return -1;
    }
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
    if (psp_resolve_host(host, &addr) < 0) {
        psp_log("dl: resolve failed host=%s\n", host);
        return -1;
    }

    int sock = sceNetInetSocket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        psp_log("dl: socket failed\n");
        return -1;
    }

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_len = sizeof(sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons(80);
    sa.sin_addr = addr;

    if (sceNetInetConnect(sock, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        psp_log("dl: connect failed host=%s\n", host);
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

    FILE *f = fopen(dest_path, "wb");
    if (!f) {
        sceNetInetClose(sock);
        return -1;
    }
    char *dl_fbuf = malloc(32768);
    if (dl_fbuf) setvbuf(f, dl_fbuf, _IOFBF, 32768);

    char *buf = malloc(16384);
    if (!buf) {
        fclose(f);
        free(dl_fbuf);
        sceNetInetClose(sock);
        return -1;
    }
    const size_t buf_sz = 16384;
    bool header_done = false;
    int total_written = 0;
    int content_len = 0;
    uint32_t last_cb_us = sceKernelGetSystemTimeLow();
    for (;;) {
        struct SceNetInetPollfd pfd;
        pfd.fd = sock;
        pfd.events = SCE_NET_INET_POLLIN;
        pfd.revents = 0;
        if (sceNetInetPoll(&pfd, 1, 20000) <= 0) {
            psp_log("dl: recv timeout at %d/%d\n", total_written, content_len);
            break;
        }
        int n = sceNetInetRecv(sock, buf, buf_sz, 0);
        if (n <= 0) break;
        if (!header_done) {
            for (int i = 0; i + 3 < n; i++) {
                if (buf[i] == '\r' && buf[i+1] == '\n' && buf[i+2] == '\r' && buf[i+3] == '\n') {
                    buf[i] = '\0';
                    psp_log("dl: hdr=%.80s\n", buf);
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
        if (cb) {
            uint32_t now_us = sceKernelGetSystemTimeLow();
            if ((uint32_t)(now_us - last_cb_us) >= 500000u) {
                last_cb_us = now_us;
                cb(total_written, content_len, ud);
            }
        }
        if (header_done && content_len > 0 && total_written >= content_len) {
            break;
        }
    }
    if (cb && total_written > 0) cb(total_written, content_len > 0 ? content_len : total_written, ud);
    fclose(f);
    free(dl_fbuf);
    free(buf);
    sceNetInetClose(sock);
    if (!header_done || (content_len > 0 && total_written < content_len)) {
        remove(dest_path);
        return -1;
    }
    return (total_written > 0) ? total_written : -1;
}

int net_download_file(const char *url_in, const char *dest_path) {
    return net_download_file_cb(url_in, dest_path, NULL, NULL);
}
