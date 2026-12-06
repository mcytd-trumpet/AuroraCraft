#include "aurora.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#include <zlib.h>

#define PROTOCOL_VERSION 767   /* Minecraft 1.21 */

/* ---------------------------------------------------------------- utils */

static int write_all(int fd, const void *data, size_t len, int timeout_ms) {
    const uint8_t *p = (const uint8_t *)data;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, p + sent, len - sent, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                struct pollfd pfd = {fd, POLLOUT, 0};
                if (poll(&pfd, 1, timeout_ms) <= 0) return 0;
                continue;
            }
            return 0;
        }
        sent += (size_t)n;
    }
    return 1;
}

static int read_full(int fd, void *data, size_t len, int timeout_ms) {
    uint8_t *p = (uint8_t *)data;
    size_t got = 0;
    while (got < len) {
        struct pollfd pfd = {fd, POLLIN, 0};
        int pr = poll(&pfd, 1, timeout_ms);
        if (pr <= 0) return 0;
        ssize_t n = recv(fd, p + got, len - got, 0);
        if (n <= 0) {
            if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
            return 0;
        }
        got += (size_t)n;
    }
    return 1;
}

static int tcp_connect(const char *host, int port, int timeout_ms, char *err, int errlen) {
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    char portstr[16];
    snprintf(portstr, sizeof(portstr), "%d", port);
    int rc = getaddrinfo(host, portstr, &hints, &res);
    if (rc != 0 || !res) {
        snprintf(err, errlen, "DNS failed for %s (%s)", host, gai_strerror(rc));
        return -1;
    }
    int fd = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        int flags = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        int cr = connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (cr < 0 && errno == EINPROGRESS) {
            struct pollfd pfd = {fd, POLLOUT, 0};
            if (poll(&pfd, 1, timeout_ms) > 0) {
                int soerr = 0;
                socklen_t sl = sizeof(soerr);
                getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &sl);
                cr = soerr == 0 ? 0 : -1;
            } else {
                cr = -1;
            }
        }
        if (cr == 0) {
            fcntl(fd, F_SETFL, flags);
            int one = 1;
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
            break;
        }
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd < 0) snprintf(err, errlen, "connect() failed to %s:%d", host, port);
    return fd;
}

typedef struct {
    uint8_t *p;
    size_t len, cap;
} Buf;

static void buf_reserve(Buf *b, size_t extra) {
    if (b->len + extra <= b->cap) return;
    size_t nc = b->cap ? b->cap : 256;
    while (nc < b->len + extra) nc *= 2;
    b->p = (uint8_t *)realloc(b->p, nc);
    b->cap = nc;
}

static void put_u8(Buf *b, uint8_t v) {
    buf_reserve(b, 1);
    b->p[b->len++] = v;
}

static void put_varint(Buf *b, int32_t v) {
    uint32_t u = (uint32_t)v;
    do {
        uint8_t tmp = (uint8_t)(u & 0x7F);
        u >>= 7;
        if (u) tmp |= 0x80;
        put_u8(b, tmp);
    } while (u);
}

static void put_string(Buf *b, const char *s) {
    size_t n = strlen(s);
    put_varint(b, (int32_t)n);
    buf_reserve(b, n);
    memcpy(b->p + b->len, s, n);
    b->len += n;
}

static void put_u16be(Buf *b, uint16_t v) {
    put_u8(b, (uint8_t)(v >> 8));
    put_u8(b, (uint8_t)(v & 0xFF));
}

static int64_t read_varint(const uint8_t *p, size_t len, size_t *used) {
    int64_t out = 0;
    int shift = 0;
    size_t i = 0;
    while (i < len) {
        uint8_t b = p[i++];
        out |= (int64_t)(b & 0x7F) << shift;
        if (!(b & 0x80)) {
            *used = i;
            return out;
        }
        shift += 7;
        if (shift > 35) break;
    }
    *used = i;
    return -1;
}

/* Sends a packet framed with a length prefix. */
static int send_packet(int fd, const Buf *payload, int timeout_ms) {
    Buf out = {0};
    put_varint(&out, (int32_t)payload->len);
    buf_reserve(&out, payload->len);
    memcpy(out.p + out.len, payload->p, payload->len);
    out.len += payload->len;
    int ok = write_all(fd, out.p, out.len, timeout_ms);
    free(out.p);
    return ok;
}

/* ----------------------------------------------------------------- ping */

static int extract_str(const char *json, const char *key, char *out, int outlen) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return 0;
    p += strlen(pat);
    while (*p && *p != ':') p++;
    if (*p == ':') p++;
    while (*p == ' ') p++;
    if (*p == '"') p++;
    int n = 0;
    while (*p && *p != '"' && n < outlen - 1) {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n') out[n++] = ' ';
            else if (*p == 't') out[n++] = ' ';
            else out[n++] = *p;
            p++;
            continue;
        }
        out[n++] = *p++;
    }
    out[n] = 0;
    return 1;
}

static int extract_int(const char *json, const char *key, int *out) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return 0;
    p += strlen(pat);
    while (*p && *p != ':') p++;
    if (*p == ':') p++;
    while (*p == ' ') p++;
    if (*p == '"') p++;
    if (*p < '0' || *p > '9') return 0;
    *out = atoi(p);
    return 1;
}

static void strip_motd(char *s) {
    char *r = s, *w = s;
    while (*r) {
        if ((unsigned char)r[0] == 0xC2 && (unsigned char)r[1] == 0xA7 && r[2]) {
            r += 3;   /* UTF-8 section sign + code */
            continue;
        }
        if ((unsigned char)r[0] == 0xA7 && r[1]) {
            r += 2;
            continue;
        }
        /* servers sometimes double-escape newlines, leaving a literal "\n" */
        if (r[0] == '\\' && r[1] == 'n') {
            *w++ = ' ';
            r += 2;
            continue;
        }
        *w++ = *r++;
    }
    *w = 0;
}

int net_ping(const char *host, int port, ServerStatus *out, int timeout_ms) {
    memset(out, 0, sizeof(*out));
    char err[NET_STR] = {0};
    double t0 = aurora_now();
    int fd = tcp_connect(host, port, timeout_ms, err, sizeof(err));
    if (fd < 0) {
        snprintf(out->error, sizeof(out->error), "%s", err);
        return 0;
    }
    Buf hs = {0};
    put_varint(&hs, 0x00);
    put_varint(&hs, PROTOCOL_VERSION);
    put_string(&hs, host);
    put_u16be(&hs, (uint16_t)port);
    put_varint(&hs, 1);
    int ok = send_packet(fd, &hs, timeout_ms);
    free(hs.p);
    Buf req = {0};
    put_varint(&req, 0x00);
    ok = ok && send_packet(fd, &req, timeout_ms);
    free(req.p);
    if (!ok) {
        snprintf(out->error, sizeof(out->error), "handshake write failed");
        close(fd);
        return 0;
    }

    uint8_t lenbuf[5];
    if (!read_full(fd, lenbuf, 1, timeout_ms)) {
        snprintf(out->error, sizeof(out->error), "no response (server offline?)");
        close(fd);
        return 0;
    }
    size_t need = 1;
    if (lenbuf[0] & 0x80) {
        if (!read_full(fd, lenbuf + 1, 1, timeout_ms)) {
            close(fd);
            return 0;
        }
        need = 2;
        if (lenbuf[1] & 0x80) {
            if (!read_full(fd, lenbuf + 2, 1, timeout_ms)) {
                close(fd);
                return 0;
            }
            need = 3;
        }
    }
    size_t used = 0;
    int64_t plen = read_varint(lenbuf, need, &used);
    if (plen <= 0 || plen > 1024 * 512) {
        snprintf(out->error, sizeof(out->error), "bad packet length %lld", (long long)plen);
        close(fd);
        return 0;
    }
    uint8_t *pkt = (uint8_t *)malloc((size_t)plen);
    if (!pkt || !read_full(fd, pkt, (size_t)plen, timeout_ms)) {
        free(pkt);
        snprintf(out->error, sizeof(out->error), "truncated status packet");
        close(fd);
        return 0;
    }
    close(fd);
    out->latency_ms = (int)((aurora_now() - t0) * 1000.0);

    size_t idused = 0;
    int64_t pid = read_varint(pkt, (size_t)plen, &idused);
    if (pid != 0x00) {
        free(pkt);
        snprintf(out->error, sizeof(out->error), "unexpected packet id %lld", (long long)pid);
        return 0;
    }
    size_t off = idused, slen_used = 0;
    int64_t slen = read_varint(pkt + off, (size_t)plen - off, &slen_used);
    off += slen_used;
    if (slen <= 0 || off + (size_t)slen > (size_t)plen) {
        free(pkt);
        snprintf(out->error, sizeof(out->error), "bad json length");
        return 0;
    }
    char *json = (char *)malloc((size_t)slen + 1);
    memcpy(json, pkt + off, (size_t)slen);
    json[slen] = 0;
    free(pkt);

    const char *vsec = strstr(json, "\"version\"");
    if (vsec) {
        const char *n = strstr(vsec, "\"name\"");
        if (n) extract_str(n, "name", out->version, sizeof(out->version));
    }
    const char *desc = strstr(json, "\"description\"");
    if (desc) {
        char tmp[NET_STR] = {0};
        if (!extract_str(desc, "text", tmp, sizeof(tmp))) {
            /* description may be a plain string */
            const char *q = strchr(desc, ':');
            if (q) {
                while (*q && *q != '"') q++;
                if (*q == '"') {
                    q++;
                    int n = 0;
                    while (*q && *q != '"' && n < (int)sizeof(tmp) - 1) tmp[n++] = *q++;
                    tmp[n] = 0;
                }
            }
        }
        strip_motd(tmp);
        snprintf(out->motd, sizeof(out->motd), "%s", tmp);
    }
    const char *players = strstr(json, "\"players\"");
    if (players) {
        extract_int(players, "max", &out->max_players);
        extract_int(players, "online", &out->online);
    }
    if (!out->motd[0]) snprintf(out->motd, sizeof(out->motd), "(no motd)");
    out->ok = 1;
    free(json);
    return 1;
}

/* ---------------------------------------------------------------- login */

static int read_packet(int fd, uint8_t **out, int *out_len, int timeout_ms, int compressed) {
    uint8_t b;
    uint8_t lenbuf[5];
    int n = 0;
    for (;;) {
        if (n >= 5 || !read_full(fd, &b, 1, timeout_ms)) return 0;
        lenbuf[n++] = b;
        if (!(b & 0x80)) break;
    }
    size_t used = 0;
    int64_t len = read_varint(lenbuf, (size_t)n, &used);
    if (len <= 0 || len > 4 * 1024 * 1024) return 0;
    uint8_t *buf = (uint8_t *)malloc((size_t)len);
    if (!buf || !read_full(fd, buf, (size_t)len, timeout_ms)) {
        free(buf);
        return 0;
    }
    if (compressed) {
        size_t o = 0;
        int64_t dlen = read_varint(buf, (size_t)len, &o);
        if (dlen == 0) {
            memmove(buf, buf + o, (size_t)len - o);
            *out = buf;
            *out_len = (int)((size_t)len - o);
            return 1;
        }
        uint8_t *raw = (uint8_t *)malloc((size_t)dlen);
        if (!raw) {
            free(buf);
            return 0;
        }
        uLongf dsz = (uLongf)dlen;
        int zr = uncompress(raw, &dsz, buf + o, (uLong)((size_t)len - o));
        free(buf);
        if (zr != Z_OK) {
            free(raw);
            return 0;
        }
        *out = raw;
        *out_len = (int)dsz;
        return 1;
    }
    *out = buf;
    *out_len = (int)len;
    return 1;
}

int net_login_offline(const char *host, int port, const char *name, char *msg, int msg_len) {
    char err[NET_STR] = {0};
    int fd = tcp_connect(host, port, 6000, err, sizeof(err));
    if (fd < 0) {
        snprintf(msg, msg_len, "%s", err);
        return 0;
    }
    Buf hs = {0};
    put_varint(&hs, 0x00);
    put_varint(&hs, PROTOCOL_VERSION);
    put_string(&hs, host);
    put_u16be(&hs, (uint16_t)port);
    put_varint(&hs, 2);
    int ok = send_packet(fd, &hs, 6000);
    free(hs.p);

    Buf ls = {0};
    put_varint(&ls, 0x00);
    put_string(&ls, name);
    /* offline UUID: deterministic 16 bytes derived from the name */
    uint32_t h1 = 2166136261u, h2 = 0x811C9DC5u;
    for (const char *p = name; *p; p++) {
        h1 = (h1 ^ (uint8_t)*p) * 16777619u;
        h2 = (h2 + (uint8_t)*p * 31u) * 2246822519u;
    }
    for (int i = 0; i < 8; i++) put_u8(&ls, (uint8_t)(h1 >> (i * 4)));
    for (int i = 0; i < 8; i++) put_u8(&ls, (uint8_t)(h2 >> (i * 4)));
    ok = ok && send_packet(fd, &ls, 6000);
    free(ls.p);
    if (!ok) {
        snprintf(msg, msg_len, "handshake failed");
        close(fd);
        return 0;
    }

    int compressed = 0, result = 0;
    for (int guard = 0; guard < 8; guard++) {
        uint8_t *pkt = NULL;
        int plen = 0;
        if (!read_packet(fd, &pkt, &plen, 6000, compressed)) {
            snprintf(msg, msg_len, "connection closed by server");
            break;
        }
        size_t used = 0;
        int64_t pid = read_varint(pkt, (size_t)plen, &used);
        if (pid == 0x03) {   /* set compression */
            size_t u2 = 0;
            int64_t th = read_varint(pkt + used, (size_t)plen - used, &u2);
            compressed = th >= 0;
            free(pkt);
            continue;
        }
        if (pid == 0x02) {   /* login success */
            snprintf(msg, msg_len, "已登录: %s", name);
            result = 1;
            free(pkt);
            break;
        }
        if (pid == 0x00) {   /* disconnect */
            size_t u2 = 0;
            int64_t slen = read_varint(pkt + used, (size_t)plen - used, &u2);
            size_t off = used + u2;
            if (slen > 0 && off + (size_t)slen <= (size_t)plen) {
                char *j = (char *)malloc((size_t)slen + 1);
                memcpy(j, pkt + off, (size_t)slen);
                j[slen] = 0;
                char reason[NET_STR] = {0};
                extract_str(j, "text", reason, sizeof(reason));
                if (!reason[0]) snprintf(reason, sizeof(reason), "%s", j);
                snprintf(msg, msg_len, "服务器拒绝: %s", reason);
                free(j);
            } else {
                snprintf(msg, msg_len, "服务器拒绝连接");
            }
            free(pkt);
            break;
        }
        free(pkt);
    }
    close(fd);
    return result;
}
