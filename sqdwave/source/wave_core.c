#include "wave_core.h"
#include "npz_write.h"

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QCAP 8192
#define SLOT_MAX 1472
#define RING_CAP 1200000u
#define MODE_IDLE 0
#define MODE_REALTIME 1
#define MODE_PREPARE 2
#define MODE_CAPTURE 3

typedef struct {
    uint16_t len;
    uint8_t data[SLOT_MAX];
} Slot;

typedef struct {
    uint32_t seq, first, rate;
    uint16_t count;
    uint8_t flags, sa, sd, si;
    int32_t adc[160], demod[160], integral[160];
} Parsed;

static const uint32_t k_target[] = {10000u, 100000u, 1000000u, 2000000u, 5000000u};
static const double k_win[] = {0.002, 0.01, 0.1, 1.0};
static const char *k_delay[] = {"ADC到解调", "解调到积分", "ADC到积分"};

static struct {
    char local_ip[64];
    char fpga_ip[64];
    char csv_path[1024];
    char npz_path[1024];
    int port;
    int cap_index;
    int win_index;
    int delay_index;
    int mode;
    int axis_fixed;
    int follow;
    int udp_open;
    int running;
    int complete;
    int discontinuous;
    int have_seq;
    int have_end;
    int have_rate;
    int seen_packet;
    int overflow;
    int parser_ok;
    int saving;
    int y_hold[3];
    int y_inited[3];
    int graph_dirty;
    int push_cursor;
    int ring;
    uint32_t cap, start, count;
    uint32_t rate;
    uint32_t last_seq;
    uint32_t next_index;
    uint32_t latched_target;
    uint32_t valid, lost, bad, dup, reorder;
    uint64_t last_rx;
    uint64_t run_since;
    uint64_t prepare_at;
    double cursor_a, cursor_b;
    double user_xmin, user_xmax;
    double ymin[3], ymax[3];
    int32_t *adc, *demod, *integral;
    uint32_t *raw;
    char status[512];
    char flags[256];
    char cursor[320];
    char freq[64];
    char adc_stats[256];
    char demod_stats[256];
    char integral_stats[256];
} g;

static CRITICAL_SECTION g_cs;
static int g_cs_ready;
static Slot *g_q;
static uint32_t g_qr, g_qw;
static SOCKET g_sock = INVALID_SOCKET;
static HANDLE g_rx_thread;
static volatile LONG g_run;
static volatile LONG g_rx_bad;
static volatile LONG g_host_drop;
static int g_wsa;
#define WAVE_PLOT_MAX 1048576u
static double *g_yplot[3];
static const double CODE_TO_VOLT = 4.096 / 2147483648.0;

static int ensure_plot_buf(void) {
    int ch;
    if (g_yplot[0]) return 1;
    for (ch = 0; ch < 3; ch++) {
        g_yplot[ch] = (double *)malloc((size_t)WAVE_PLOT_MAX * sizeof(double));
        if (!g_yplot[ch]) return 0;
    }
    return 1;
}
static double g_seq[200000];
static double g_ord[200000];

typedef struct SaveJob {
    int kind;
    volatile LONG done;
    uint32_t count;
    uint32_t rate;
    uint32_t *raw;
    int32_t *adc, *demod, *integral;
    wchar_t path[1024];
    char message[384];
    HANDLE thread;
} SaveJob;

static SaveJob *g_job;

static void set_text(char *dst, int n, const char *src) {
    if (!src) src = "";
    snprintf(dst, (size_t)n, "%s", src);
}

static int parse_ipv4(const char *s, uint32_t *host_order) {
    unsigned a, b, c, d;
    int n = 0;
    if (!s) return 0;
    if (sscanf(s, "%u.%u.%u.%u%n", &a, &b, &c, &d, &n) != 4) return 0;
    if (s[n] != 0) return 0;
    if (a > 255 || b > 255 || c > 255 || d > 255) return 0;
    *host_order = (a << 24) | (b << 16) | (c << 8) | d;
    return 1;
}

static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static uint16_t be16(const uint8_t *p) {
    return (uint16_t)((p[0] << 8) | p[1]);
}

static int32_t restore_code(uint32_t u24, unsigned shift) {
    int32_t s;
    int64_t v;
    if (u24 & 0x800000u) s = (int32_t)u24 - 16777216;
    else s = (int32_t)u24;
    if (shift >= 32) {
        if (s > 0) return 2147483647;
        if (s < 0) return (int32_t)(-2147483647 - 1);
        return 0;
    }
    v = (int64_t)s * (1LL << shift);
    if (v > 2147483647LL) return 2147483647;
    if (v < -2147483648LL) return (int32_t)(-2147483647 - 1);
    return (int32_t)v;
}

static void format_cursor(void) {
    double rate = g.have_rate ? (double)g.rate : 1000000.0;
    double dt = g.cursor_b - g.cursor_a;
    const char *name = k_delay[g.delay_index < 0 || g.delay_index > 2 ? 0 : g.delay_index];
    snprintf(g.cursor, sizeof g.cursor, "%s：A=%.9f s  B=%.9f s  时间差=%.3f 微秒  点数差=%.3f",
             name, g.cursor_a, g.cursor_b, dt * 1e6, dt * rate);
    if (!isfinite(dt) || dt == 0.0) set_text(g.freq, (int)sizeof g.freq, "游标频率：--");
    else {
        double f = 1.0 / fabs(dt);
        if (f >= 1e6) snprintf(g.freq, sizeof g.freq, "游标频率：%.6g MHz", f / 1e6);
        else if (f >= 1e3) snprintf(g.freq, sizeof g.freq, "游标频率：%.6g kHz", f / 1e3);
        else snprintf(g.freq, sizeof g.freq, "游标频率：%.6g Hz", f);
    }
}

static uint8_t g_flags_byte;

static void format_flags_now(void) {
    uint64_t now = GetTickCount64();
    int stale;
    if (!g.seen_packet) {
        set_text(g.flags, (int)sizeof g.flags, "Costas：未知  积分器：未知");
        return;
    }
    stale = (g.udp_open || g.mode == MODE_CAPTURE) && g.last_rx != 0 && now > g.last_rx && now - g.last_rx > 1000;
    if (stale) {
        if (g.overflow)
            set_text(g.flags, (int)sizeof g.flags, "Costas：状态未更新  积分器：状态未更新  FPGA组包溢出");
        else
            set_text(g.flags, (int)sizeof g.flags, "Costas：状态未更新  积分器：状态未更新");
        return;
    }
    snprintf(g.flags, sizeof g.flags, "Costas：%s  积分器：%s%s",
             (g_flags_byte & 0x02) ? "锁定" : "未锁定",
             (g_flags_byte & 0x01) ? "就绪" : "未就绪",
             g.overflow ? "  FPGA组包溢出" : "");
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a, db = *(const double *)b;
    if (da < db) return -1;
    if (da > db) return 1;
    return 0;
}

static double percentile_sorted(const double *s, uint32_t n, double pct) {
    double rank, w;
    uint32_t lo, hi;
    if (n == 0) return 0;
    if (n == 1) return s[0];
    rank = (pct / 100.0) * (double)(n - 1);
    lo = (uint32_t)floor(rank);
    hi = (uint32_t)ceil(rank);
    if (hi >= n) hi = n - 1;
    if (lo >= n) lo = n - 1;
    if (lo == hi) return s[lo];
    w = rank - (double)lo;
    return s[lo] * (1.0 - w) + s[hi] * w;
}

static double median_sorted(const double *s, uint32_t n) {
    if (n == 0) return 0;
    if (n & 1u) return s[n / 2];
    return 0.5 * (s[n / 2 - 1] + s[n / 2]);
}

static double estimate_freq(const double *seq_in, uint32_t n, uint32_t rate) {
    uint32_t i, cross_n = 0;
    double med, span, *periods;
    uint32_t pc = 0;
    int32_t prev = -1;
    if (n < 8 || rate == 0) return NAN;
    if (n > 200000u) n = 200000u;
    if (seq_in != g_seq) memcpy(g_seq, seq_in, n * sizeof(double));
    memcpy(g_ord, g_seq, n * sizeof(double));
    qsort(g_ord, n, sizeof(double), cmp_double);
    med = median_sorted(g_ord, n);
    for (i = 0; i < n; i++) g_ord[i] = g_seq[i] - med;
    qsort(g_ord, n, sizeof(double), cmp_double);
    span = percentile_sorted(g_ord, n, 95) - percentile_sorted(g_ord, n, 5);
    if (!isfinite(span) || span <= 0) return NAN;
    periods = g_ord;
    for (i = 0; i + 1 < n; i++) {
        if (g_seq[i] - med < 0 && g_seq[i + 1] - med >= 0) {
            if (prev >= 0) {
                int32_t gap = (int32_t)i - prev;
                if (gap > 0) periods[pc++] = (double)gap;
            }
            prev = (int32_t)i;
            cross_n++;
        }
    }
    (void)cross_n;
    if (pc == 0) return NAN;
    qsort(periods, pc, sizeof(double), cmp_double);
    med = median_sorted(periods, pc);
    if (!(med > 0)) return NAN;
    return (double)rate / med;
}

static uint32_t index_pos(uint32_t logical) {
    if (!g.ring) return logical;
    return (g.start + logical) % g.cap;
}

static void free_store(void) {
    free(g.adc); free(g.demod); free(g.integral); free(g.raw);
    g.adc = g.demod = g.integral = 0;
    g.raw = 0;
    g.cap = g.start = g.count = 0;
    g.ring = 0;
}

static int alloc_store(uint32_t n, int ring) {
    free_store();
    if (n == 0) return 0;
    g.adc = (int32_t *)malloc((size_t)n * sizeof(int32_t));
    g.demod = (int32_t *)malloc((size_t)n * sizeof(int32_t));
    g.integral = (int32_t *)malloc((size_t)n * sizeof(int32_t));
    g.raw = (uint32_t *)malloc((size_t)n * sizeof(uint32_t));
    if (!g.adc || !g.demod || !g.integral || !g.raw) {
        free_store();
        set_text(g.status, (int)sizeof g.status, "内存不足，无法分配采集缓冲");
        return 0;
    }
    g.cap = n;
    g.ring = ring;
    return 1;
}

static void push_one(uint32_t raw, int32_t a, int32_t d, int32_t q) {
    uint32_t pos;
    if (g.ring) {
        if (g.cap == 0) return;
        if (g.count == g.cap) {
            g.start = (g.start + 1u) % g.cap;
            g.count--;
        }
        pos = (g.start + g.count) % g.cap;
    } else {
        if (g.count >= g.cap) return;
        pos = g.count;
    }
    g.adc[pos] = a;
    g.demod[pos] = d;
    g.integral[pos] = q;
    g.raw[pos] = raw;
    g.count++;
}

static void reset_counters(void) {
    g.valid = g.lost = g.bad = g.dup = g.reorder = 0;
    g.have_seq = g.have_end = g.have_rate = 0;
    g.seen_packet = 0;
    g.overflow = 0;
    g.discontinuous = 0;
    g.complete = 0;
    g_flags_byte = 0;
    g.last_rx = 0;
    g.rate = 1000000u;
    InterlockedExchange(&g_rx_bad, 0);
    InterlockedExchange(&g_host_drop, 0);
    g.count = 0;
    g.start = 0;
    format_flags_now();
}

static void clear_queue(void) {
    if (!g_cs_ready) return;
    EnterCriticalSection(&g_cs);
    g_qr = g_qw = 0;
    LeaveCriticalSection(&g_cs);
}

static int send_bytes(const char *bytes, int n) {
    struct sockaddr_in to;
    uint32_t host;
    int sent;
    if (g_sock == INVALID_SOCKET) {
        set_text(g.status, (int)sizeof g.status, "发送失败：UDP 未打开");
        return 0;
    }
    if (!parse_ipv4(g.fpga_ip, &host) || host == 0) {
        set_text(g.status, (int)sizeof g.status, "发送失败：FPGA IP 无效");
        return 0;
    }
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_port = htons((unsigned short)g.port);
    to.sin_addr.s_addr = htonl(host);
    sent = sendto(g_sock, bytes, n, 0, (struct sockaddr *)&to, sizeof to);
    if (sent != n) {
        snprintf(g.status, sizeof g.status, "发送失败（%d）", WSAGetLastError());
        return 0;
    }
    return 1;
}

static int send_cmd(const char *two) { return send_bytes(two, 2); }

static void close_socket(void) {
    InterlockedExchange(&g_run, 0);
    if (g_sock != INVALID_SOCKET) {
        closesocket(g_sock);
        g_sock = INVALID_SOCKET;
    }
    if (g_rx_thread) {
        WaitForSingleObject(g_rx_thread, 3000);
        CloseHandle(g_rx_thread);
        g_rx_thread = 0;
    }
    g.udp_open = 0;
}

static DWORD WINAPI rx_thread(LPVOID arg) {
    uint8_t buf[2048];
    (void)arg;
    while (InterlockedCompareExchange(&g_run, 0, 0)) {
        struct sockaddr_in from;
        int fromlen = (int)sizeof from;
        int n = recvfrom(g_sock, (char *)buf, (int)sizeof buf, 0, (struct sockaddr *)&from, &fromlen);
        if (n == SOCKET_ERROR) {
            int err = WSAGetLastError();
            if (!InterlockedCompareExchange(&g_run, 0, 0)) break;
            if (err == WSAETIMEDOUT || err == WSAEWOULDBLOCK || err == WSAECONNRESET) continue;
            if (err == WSAENOTSOCK || err == WSAEINTR || err == WSAEINVAL) break;
            continue;
        }
        if (n < 32 || n > SLOT_MAX) {
            InterlockedIncrement(&g_rx_bad);
            continue;
        }
        EnterCriticalSection(&g_cs);
        {
            uint32_t next = (g_qw + 1u) % QCAP;
            if (!g_q || next == g_qr) InterlockedIncrement(&g_host_drop);
            else {
                g_q[g_qw].len = (uint16_t)n;
                memcpy(g_q[g_qw].data, buf, (size_t)n);
                g_qw = next;
            }
        }
        LeaveCriticalSection(&g_cs);
    }
    return 0;
}

static int open_udp(void) {
    struct sockaddr_in local;
    uint32_t host = 0;
    int rcv = 16 * 1024 * 1024;
    DWORD timeout = 20;
    BOOL no_reset = FALSE;
    DWORD bytes = 0;
    WSADATA wsa;
    int yes = 1;
    if (g.saving) {
        set_text(g.status, (int)sizeof g.status, "正在保存，请稍候");
        return 0;
    }
    if (!parse_ipv4(g.local_ip, &host)) {
        set_text(g.status, (int)sizeof g.status, "本机 IP 无效，已恢复");
        return 0;
    }
    close_socket();
    if (!g_wsa) {
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            set_text(g.status, (int)sizeof g.status, "Winsock 初始化失败");
            return 0;
        }
        g_wsa = 1;
    }
    if (!g_q) {
        g_q = (Slot *)malloc(sizeof(Slot) * QCAP);
        if (!g_q) {
            set_text(g.status, (int)sizeof g.status, "接收缓冲分配失败");
            return 0;
        }
    }
    clear_queue();
    g_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_sock == INVALID_SOCKET) {
        set_text(g.status, (int)sizeof g.status, "创建 UDP 套接字失败");
        return 0;
    }
    setsockopt(g_sock, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof yes);
    setsockopt(g_sock, SOL_SOCKET, SO_RCVBUF, (const char *)&rcv, sizeof rcv);
    setsockopt(g_sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout);
    WSAIoctl(g_sock, SIO_UDP_CONNRESET, &no_reset, sizeof no_reset, NULL, 0, &bytes, NULL, NULL);
    memset(&local, 0, sizeof local);
    local.sin_family = AF_INET;
    local.sin_port = htons((unsigned short)g.port);
    local.sin_addr.s_addr = htonl(host);
    if (bind(g_sock, (struct sockaddr *)&local, sizeof local) != 0) {
        int err = WSAGetLastError();
        closesocket(g_sock);
        g_sock = INVALID_SOCKET;
        if (err == WSAEADDRINUSE)
            snprintf(g.status, sizeof g.status, "端口 %d 已被占用，请关闭占用该端口的程序", g.port);
        else if (err == WSAEADDRNOTAVAIL)
            set_text(g.status, (int)sizeof g.status, "IP绑定失败，请检查本机接收IP");
        else
            snprintf(g.status, sizeof g.status, "绑定失败（%d）", err);
        return 0;
    }
    InterlockedExchange(&g_run, 1);
    g_rx_thread = CreateThread(NULL, 0, rx_thread, NULL, 0, NULL);
    if (!g_rx_thread) {
        InterlockedExchange(&g_run, 0);
        closesocket(g_sock);
        g_sock = INVALID_SOCKET;
        set_text(g.status, (int)sizeof g.status, "UDP 接收线程创建失败");
        return 0;
    }
    g.udp_open = 1;
    return 1;
}

static int parse_packet(const uint8_t *d, int len, Parsed *o) {
    uint16_t count;
    uint32_t rate;
    int j;
    if (len < 32) return 0;
    if (d[0] != 'S' || d[1] != 'Q' || d[2] != 'D' || d[3] != '1') return 0;
    if (d[4] != 1 || d[6] != 3 || d[7] != 3) return 0;
    rate = be32(d + 16);
    count = be16(d + 20);
    if (rate == 0 || rate > 100000000u) return 0;
    if (count == 0 || count > 160) return 0;
    if (len != 32 + 9 * (int)count) return 0;
    if (d[22] > 31 || d[23] > 31 || d[24] > 31) return 0;
    memset(o, 0, sizeof *o);
    o->seq = be32(d + 8);
    o->first = be32(d + 12);
    o->rate = rate;
    o->count = count;
    o->flags = d[5];
    o->sa = d[22];
    o->sd = d[23];
    o->si = d[24];
    for (j = 0; j < (int)count; j++) {
        const uint8_t *p = d + 32 + 9 * j;
        o->adc[j] = restore_code(((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2], o->sa);
        o->demod[j] = restore_code(((uint32_t)p[3] << 16) | ((uint32_t)p[4] << 8) | p[5], o->sd);
        o->integral[j] = restore_code(((uint32_t)p[6] << 16) | ((uint32_t)p[7] << 8) | p[8], o->si);
    }
    return 1;
}

static void finish_capture(int manual);

static void take_packet(const Parsed *p) {
    int accept = 1;
    uint32_t take, j;
    g.valid++;
    g_flags_byte = p->flags;
    g.seen_packet = 1;
    g.last_rx = GetTickCount64();
    if (p->flags & 0x80) g.overflow = 1;
    if (g.have_seq) {
        uint32_t expected = g.last_seq + 1u;
        if (p->seq == g.last_seq) {
            g.dup++;
            accept = 0;
        } else {
            uint32_t gap = p->seq - expected;
            if (gap >= 0x80000000u) {
                g.reorder++;
                accept = 0;
            } else if (gap > 0) {
                g.lost += gap;
                g.discontinuous = 1;
            }
        }
    }
    if (!accept) return;
    if (g.have_end && p->first != g.next_index) g.discontinuous = 1;
    if (!g.have_rate) {
        g.rate = p->rate;
        g.have_rate = 1;
    } else if (p->rate != g.rate) {
        g.discontinuous = 1;
    }
    take = p->count;
    if (g.mode == MODE_CAPTURE) {
        if (g.count >= g.latched_target) {
            finish_capture(0);
            return;
        }
        if (take > g.latched_target - g.count) take = g.latched_target - g.count;
    }
    for (j = 0; j < take; j++) push_one(p->first + j, p->adc[j], p->demod[j], p->integral[j]);
    g.last_seq = p->seq;
    g.have_seq = 1;
    g.next_index = p->first + p->count;
    g.have_end = 1;
    g.graph_dirty = 1;
    if (g.mode == MODE_CAPTURE && g.count >= g.latched_target) finish_capture(0);
}

static void ingest_raw(const uint8_t *d, int len) {
    Parsed p;
    if (g.mode != MODE_REALTIME && g.mode != MODE_CAPTURE) return;
    if (!parse_packet(d, len, &p)) {
        g.bad++;
        return;
    }
    take_packet(&p);
}

static void finish_capture(int manual) {
    double seconds;
    int sent;
    sent = send_cmd("S0");
    g.mode = MODE_IDLE;
    g.running = 0;
    g.axis_fixed = 1;
    g.follow = 1;
    g.y_hold[0] = g.y_hold[1] = g.y_hold[2] = 0;
    g.y_inited[0] = g.y_inited[1] = g.y_inited[2] = 0;
    g.graph_dirty = 1;
    if (g.count == 0) {
        g.complete = 0;
        set_text(g.status, (int)sizeof g.status, manual ? "已停止" : "采集结束，没有有效数据");
        return;
    }
    seconds = g.have_rate ? (double)g.count / (double)g.rate : 0;
    g.complete = manual ? 0 : 1;
    if (manual)
        snprintf(g.status, sizeof g.status, "手动停止，已保留 %u 点，%.6f s，未完成采集%s%s",
                 g.count, seconds, g.discontinuous ? "，数据不连续" : "", sent ? "" : "，停止指令发送失败");
    else
        snprintf(g.status, sizeof g.status, "采集完成，共 %u 点，%.6f s%s%s",
                 g.count, seconds, g.discontinuous ? "，数据不连续" : "", sent ? "" : "，停止指令发送失败");
}

static int check_restore(void) {
    struct { uint8_t b0, b1, b2; int32_t expect; } t[5] = {
        {0x00, 0x00, 0x00, 0},
        {0x00, 0x00, 0x01, 256},
        {0xFF, 0xFF, 0xFF, -256},
        {0x7F, 0xFF, 0xFF, 2147483392},
        {0x80, 0x00, 0x00, (int32_t)(-2147483647 - 1)}
    };
    int i;
    for (i = 0; i < 5; i++) {
        uint32_t u = ((uint32_t)t[i].b0 << 16) | ((uint32_t)t[i].b1 << 8) | t[i].b2;
        if (restore_code(u, 8) != t[i].expect) return 0;
    }
    return 1;
}

static int check_freq_case(void) {
    double y[8] = {-1, -1, 1, 1, -1, -1, 1, 1};
    double f = estimate_freq(y, 8, 1000000u);
    return isfinite(f) && fabs(f - 250000.0) < 1e-6;
}

static int check_wrap_math(void) {
    uint32_t raw[4] = {0xFFFFFFFEu, 0xFFFFFFFFu, 0u, 1u};
    int64_t u = raw[0];
    uint32_t prev = raw[0];
    int i;
    for (i = 1; i < 4; i++) {
        u += (uint32_t)(raw[i] - prev);
        prev = raw[i];
    }
    return (u - (int64_t)raw[0]) == 3;
}

static void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static int build_packet(uint8_t *dst, uint32_t seq, uint32_t first, uint32_t rate, uint8_t flags,
                        const int *a, const int *d, const int *q, int n) {
    int j;
    memset(dst, 0, (size_t)(32 + 9 * n));
    dst[0] = 'S'; dst[1] = 'Q'; dst[2] = 'D'; dst[3] = '1';
    dst[4] = 1; dst[5] = flags; dst[6] = 3; dst[7] = 3;
    put_be32(dst + 8, seq);
    put_be32(dst + 12, first);
    put_be32(dst + 16, rate);
    dst[20] = (uint8_t)((n >> 8) & 0xFF);
    dst[21] = (uint8_t)(n & 0xFF);
    dst[22] = dst[23] = dst[24] = 8;
    for (j = 0; j < n; j++) {
        uint8_t *p = dst + 32 + 9 * j;
        int v;
        v = a[j]; p[0] = (uint8_t)((v >> 16) & 0xFF); p[1] = (uint8_t)((v >> 8) & 0xFF); p[2] = (uint8_t)(v & 0xFF);
        v = d[j]; p[3] = (uint8_t)((v >> 16) & 0xFF); p[4] = (uint8_t)((v >> 8) & 0xFF); p[5] = (uint8_t)(v & 0xFF);
        v = q[j]; p[6] = (uint8_t)((v >> 16) & 0xFF); p[7] = (uint8_t)((v >> 8) & 0xFF); p[8] = (uint8_t)(v & 0xFF);
    }
    return 32 + 9 * n;
}

static int check_trim(void) {
    uint8_t pkt[128];
    int a1[4] = {1, 1, 1, 1}, d1[4] = {1, 1, 1, 1}, q1[4] = {1, 1, 1, 1};
    int len, ok;
    reset_counters();
    if (!alloc_store(8, 0)) return 0;
    g.mode = MODE_CAPTURE;
    g.latched_target = 6;
    len = build_packet(pkt, 1, 0, 1000000u, 0x03, a1, d1, q1, 4);
    ingest_raw(pkt, len);
    len = build_packet(pkt, 2, 4, 1000000u, 0x03, a1, d1, q1, 4);
    ingest_raw(pkt, len);
    ok = g.count == 6 && g.raw && g.raw[0] == 0 && g.raw[5] == 5 && g.mode == MODE_IDLE && g.complete == 1;
    g.mode = MODE_IDLE;
    reset_counters();
    free_store();
    return ok;
}

static double g_adc_pp, g_adc_rms, g_adc_vpp, g_demod_pp, g_demod_rms, g_integral_pp, g_integral_rms;

static void recompute_stats_values(void) {
    uint32_t n, begin, i, freq_n;
    double rate = g.have_rate ? (double)g.rate : 1000000.0;
    double amin, amax, dmin, dmax, imin, imax, asq = 0, dsq = 0, isq = 0;
    if (g.count == 0) {
        g_adc_pp = g_adc_rms = g_adc_vpp = 0;
        g_demod_pp = g_demod_rms = g_integral_pp = g_integral_rms = 0;
        set_text(g.adc_stats, (int)sizeof g.adc_stats, "ADC：峰峰值 --  RMS --  频率约 --");
        set_text(g.demod_stats, (int)sizeof g.demod_stats, "解调：峰峰值 --  RMS --  频率约 --");
        set_text(g.integral_stats, (int)sizeof g.integral_stats, "积分：峰峰值 --  RMS --  频率约 --");
        return;
    }
    n = g.count; begin = 0;
    if (!g.axis_fixed) {
        uint32_t w = (uint32_t)llround(k_win[g.win_index] * rate);
        if (w < 1) w = 1;
        if (n > w) { begin = n - w; n = w; }
    }
    amin = amax = g.adc[index_pos(begin)];
    dmin = dmax = g.demod[index_pos(begin)];
    imin = imax = g.integral[index_pos(begin)];
    for (i = 0; i < n; i++) {
        uint32_t p = index_pos(begin + i);
        double a = g.adc[p], d = g.demod[p], q = g.integral[p];
        if (a < amin) amin = a; if (a > amax) amax = a;
        if (d < dmin) dmin = d; if (d > dmax) dmax = d;
        if (q < imin) imin = q; if (q > imax) imax = q;
        asq += a * a; dsq += d * d; isq += q * q;
    }
    g_adc_pp = amax - amin; g_demod_pp = dmax - dmin; g_integral_pp = imax - imin;
    g_adc_rms = sqrt(asq / (double)n);
    g_demod_rms = sqrt(dsq / (double)n);
    g_integral_rms = sqrt(isq / (double)n);
    g_adc_vpp = g_adc_pp * 4.096 / 2147483648.0;
    freq_n = n > 200000u ? 200000u : n;
    {
        double af, df, ifreq;
        char fa[32], fd[32], fi[32];
        for (i = 0; i < freq_n; i++) g_seq[i] = g.adc[index_pos(begin + n - freq_n + i)];
        af = estimate_freq(g_seq, freq_n, g.have_rate ? g.rate : 1000000u);
        for (i = 0; i < freq_n; i++) g_seq[i] = g.demod[index_pos(begin + n - freq_n + i)];
        df = estimate_freq(g_seq, freq_n, g.have_rate ? g.rate : 1000000u);
        for (i = 0; i < freq_n; i++) g_seq[i] = g.integral[index_pos(begin + n - freq_n + i)];
        ifreq = estimate_freq(g_seq, freq_n, g.have_rate ? g.rate : 1000000u);
        if (!isfinite(af)) set_text(fa, 32, " --");
        else if (af >= 1e6) snprintf(fa, 32, " %.6g MHz", af / 1e6);
        else if (af >= 1e3) snprintf(fa, 32, " %.6g kHz", af / 1e3);
        else snprintf(fa, 32, " %.6g Hz", af);
        if (!isfinite(df)) set_text(fd, 32, " --");
        else if (df >= 1e6) snprintf(fd, 32, " %.6g MHz", df / 1e6);
        else if (df >= 1e3) snprintf(fd, 32, " %.6g kHz", df / 1e3);
        else snprintf(fd, 32, " %.6g Hz", df);
        if (!isfinite(ifreq)) set_text(fi, 32, " --");
        else if (ifreq >= 1e6) snprintf(fi, 32, " %.6g MHz", ifreq / 1e6);
        else if (ifreq >= 1e3) snprintf(fi, 32, " %.6g kHz", ifreq / 1e3);
        else snprintf(fi, 32, " %.6g Hz", ifreq);
        snprintf(g.adc_stats, sizeof g.adc_stats, "ADC：峰峰值 %.9f V  RMS %.9f V  频率约%s", g_adc_pp * CODE_TO_VOLT, g_adc_rms * CODE_TO_VOLT, fa);
        snprintf(g.demod_stats, sizeof g.demod_stats, "解调：峰峰值 %.9f V  RMS %.9f V  频率约%s", g_demod_pp * CODE_TO_VOLT, g_demod_rms * CODE_TO_VOLT, fd);
        snprintf(g.integral_stats, sizeof g.integral_stats, "积分：峰峰值 %.9f V  RMS %.9f V  频率约%s", g_integral_pp * CODE_TO_VOLT, g_integral_rms * CODE_TO_VOLT, fi);
    }
}

static void begin_capture_now(void) {
    clear_queue();
    reset_counters();
    g.latched_target = k_target[g.cap_index];
    if (!alloc_store(g.latched_target, 0)) {
        g.mode = MODE_IDLE;
        g.running = 0;
        return;
    }
    g.axis_fixed = 1;
    g.follow = 1;
    g.y_hold[0] = g.y_hold[1] = g.y_hold[2] = 0;
    g.y_inited[0] = g.y_inited[1] = g.y_inited[2] = 0;
    g.mode = MODE_CAPTURE;
    g.run_since = GetTickCount64();
    if (!send_cmd("S1")) {
        g.mode = MODE_IDLE;
        g.running = 0;
        return;
    }
    snprintf(g.status, sizeof g.status, "正在采集，目标 %u 点", g.latched_target);
}

static int pop_slot(uint8_t *dst, int *len) {
    if (!g_cs_ready) return 0;
    EnterCriticalSection(&g_cs);
    if (g_qr == g_qw || !g_q) {
        LeaveCriticalSection(&g_cs);
        return 0;
    }
    *len = g_q[g_qr].len;
    memcpy(dst, g_q[g_qr].data, (size_t)*len);
    g_qr = (g_qr + 1u) % QCAP;
    LeaveCriticalSection(&g_cs);
    return 1;
}

static int ends_with_ci(const char *s, const char *ext) {
    size_t n = strlen(s), e = strlen(ext);
    size_t i;
    if (n < e) return 0;
    for (i = 0; i < e; i++) {
        char a = s[n - e + i], b = ext[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return 0;
    }
    return 1;
}

static void add_ext(char *path, int cap, const char *ext) {
    if (!ends_with_ci(path, ext) && (int)strlen(path) + (int)strlen(ext) < cap)
        strcat(path, ext);
}

static int to_wide(const char *text, wchar_t *out, int out_n) {
    if (!text || !out || out_n < 2) return 0;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, out, out_n) > 0) return 1;
    return MultiByteToWideChar(CP_ACP, 0, text, -1, out, out_n) > 0;
}

static int ensure_parent(const wchar_t *file) {
    wchar_t dir[1024];
    wchar_t *slash;
    if (wcslen(file) >= 1024) return 0;
    wcscpy(dir, file);
    slash = wcsrchr(dir, L'\\');
    if (!slash) slash = wcsrchr(dir, L'/');
    if (!slash || slash == dir) return 1;
    *slash = 0;
    if (GetFileAttributesW(dir) != INVALID_FILE_ATTRIBUTES) return 1;
    return CreateDirectoryW(dir, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}

static int write_csv(const wchar_t *path, const uint32_t *raw, const int32_t *adc, const int32_t *demod,
                     const int32_t *integral, uint32_t n, uint32_t rate) {
    FILE *fp = _wfopen(path, L"w");
    uint32_t k;
    int64_t u, u0;
    uint32_t prev;
    char *buf;
    if (!fp) return 0;
    buf = (char *)malloc(1 << 20);
    if (buf) setvbuf(fp, buf, _IOFBF, 1 << 20);
    if (fprintf(fp, "time_s,sample_index,adc_code,demod_code,integral_code\n") < 0) {
        fclose(fp); free(buf); return 0;
    }
    if (n) {
        u0 = raw[0];
        u = u0;
        prev = raw[0];
        for (k = 0; k < n; k++) {
            double t;
            if (k) {
                u += (uint32_t)(raw[k] - prev);
                prev = raw[k];
            }
            t = (double)(u - u0) / (double)rate;
            if (fprintf(fp, "%.9f,%u,%d,%d,%d\n", t, raw[k], adc[k], demod[k], integral[k]) < 0) {
                fclose(fp); free(buf); return 0;
            }
        }
    }
    fclose(fp);
    free(buf);
    return 1;
}

static DWORD WINAPI save_thread(LPVOID arg) {
    SaveJob *job = (SaveJob *)arg;
    int ok = 0;
    char err[128];
    if (job->kind == 1) ok = write_csv(job->path, job->raw, job->adc, job->demod, job->integral, job->count, job->rate);
    else {
        err[0] = 0;
        ok = npz_write(job->path, (int64_t)job->rate, job->count, job->raw, job->adc, job->demod, job->integral, err, (int)sizeof err);
        if (!ok && err[0]) snprintf(job->message, sizeof job->message, "保存失败：%s", err);
    }
    if (ok) {
        if (job->kind == 1) snprintf(job->message, sizeof job->message, "CSV 已保存，共 %u 行", job->count);
        else snprintf(job->message, sizeof job->message, "NPZ 已保存，共 %u 点", job->count);
    } else if (job->message[0] == 0) {
        set_text(job->message, (int)sizeof job->message, "保存失败");
    }
    InterlockedExchange(&job->done, ok ? 1 : -1);
    return 0;
}

static int copy_save_source(uint32_t **raw, int32_t **adc, int32_t **demod, int32_t **integral, uint32_t *n, uint32_t *rate) {
    uint32_t count, begin, i;
    double rate_d = g.have_rate ? (double)g.rate : 1000000.0;
    if (g.count == 0) return 0;
    if (g.axis_fixed) { begin = 0; count = g.count; }
    else {
        uint32_t w = (uint32_t)llround(k_win[g.win_index] * rate_d);
        if (w < 1) w = 1;
        if (g.count > w) { begin = g.count - w; count = w; }
        else { begin = 0; count = g.count; }
    }
    *raw = (uint32_t *)malloc((size_t)count * sizeof(uint32_t));
    *adc = (int32_t *)malloc((size_t)count * sizeof(int32_t));
    *demod = (int32_t *)malloc((size_t)count * sizeof(int32_t));
    *integral = (int32_t *)malloc((size_t)count * sizeof(int32_t));
    if (!*raw || !*adc || !*demod || !*integral) {
        free(*raw); free(*adc); free(*demod); free(*integral);
        return 0;
    }
    for (i = 0; i < count; i++) {
        uint32_t p = index_pos(begin + i);
        (*raw)[i] = g.raw[p];
        (*adc)[i] = g.adc[p];
        (*demod)[i] = g.demod[p];
        (*integral)[i] = g.integral[p];
    }
    *n = count;
    *rate = g.have_rate ? g.rate : 1000000u;
    return 1;
}

static void start_save(int kind) {
    SaveJob *job;
    char path[1024];
    const char *src = kind == 1 ? g.csv_path : g.npz_path;
    const char *ext = kind == 1 ? ".csv" : ".npz";
    if (g.saving) {
        set_text(g.status, (int)sizeof g.status, "正在保存，请稍候");
        return;
    }
    if (!src || !src[0]) {
        set_text(g.status, (int)sizeof g.status, "请先选择保存路径");
        return;
    }
    if (g.count == 0) {
        set_text(g.status, (int)sizeof g.status, "没有可保存数据");
        return;
    }
    snprintf(path, sizeof path, "%s", src);
    add_ext(path, (int)sizeof path, ext);
    job = (SaveJob *)calloc(1, sizeof *job);
    if (!job || !copy_save_source(&job->raw, &job->adc, &job->demod, &job->integral, &job->count, &job->rate)) {
        free(job);
        set_text(g.status, (int)sizeof g.status, "保存失败：内存不足");
        return;
    }
    if (!to_wide(path, job->path, 1024) || !ensure_parent(job->path)) {
        free(job->raw); free(job->adc); free(job->demod); free(job->integral); free(job);
        set_text(g.status, (int)sizeof g.status, "保存失败：路径无效");
        return;
    }
    job->kind = kind;
    job->done = 0;
    job->thread = CreateThread(NULL, 0, save_thread, job, 0, NULL);
    if (!job->thread) {
        free(job->raw); free(job->adc); free(job->demod); free(job->integral); free(job);
        set_text(g.status, (int)sizeof g.status, "保存失败：无法启动保存");
        return;
    }
    g_job = job;
    g.saving = 1;
    snprintf(g.status, sizeof g.status, "正在保存 %s", kind == 1 ? "CSV" : "NPZ");
}

static void poll_save(void) {
    SaveJob *job = g_job;
    LONG done;
    if (!job) return;
    done = InterlockedCompareExchange(&job->done, 0, 0);
    if (!done) return;
    set_text(g.status, (int)sizeof g.status, job->message);
    WaitForSingleObject(job->thread, 1000);
    CloseHandle(job->thread);
    free(job->raw); free(job->adc); free(job->demod); free(job->integral);
    free(job);
    g_job = 0;
    g.saving = 0;
}

static void refresh_running_message(void) {
    uint64_t now;
    if (g.mode != MODE_REALTIME && g.mode != MODE_CAPTURE) return;
    if (g.valid != 0 || g.bad != 0) return;
    now = GetTickCount64();
    if (g.run_since && now - g.run_since > 1000)
        set_text(g.status, (int)sizeof g.status, "等待有效数据，请检查输入信号和网络。");
}

static int unwrap_sample(uint32_t logical, int64_t *out) {
    uint32_t i;
    int64_t u;
    uint32_t prev;
    if (g.count == 0) return 0;
    u = g.raw[index_pos(0)];
    prev = g.raw[index_pos(0)];
    for (i = 1; i <= logical && i < g.count; i++) {
        uint32_t r = g.raw[index_pos(i)];
        u += (uint32_t)(r - prev);
        prev = r;
    }
    *out = u;
    return 1;
}

static void build_graph(WaveGraph *o) {
    uint32_t rate = g.have_rate ? g.rate : 1000000u;
    double dt = 1.0 / (double)rate;
    double xmin, xmax;
    uint32_t i, ch, bins, step, out_n;
    int64_t u0 = 0, u1 = 0, u_end = 0, u, prev_raw;
    uint64_t span;
    memset(o, 0, sizeof *o);
    if (g.follow) {
        if (g.axis_fixed) {
            xmin = 0;
            if (g.count) {
                unwrap_sample(0, &u0);
                unwrap_sample(g.count - 1, &u1);
                xmax = (double)(u1 - u0) * dt;
            } else xmax = 0;
            if (!(xmax > xmin)) xmax = xmin + dt;
        } else {
            xmax = 0;
            xmin = -k_win[g.win_index];
            if (!(xmax > xmin)) xmax = xmin + dt;
        }
    } else {
        xmin = g.user_xmin;
        xmax = g.user_xmax;
        if (!(xmax > xmin)) { xmin = -k_win[g.win_index]; xmax = 0; }
    }
    o->xmin = xmin;
    o->xmax = xmax;
    if (g.count == 0) {
        o->show = 0;
        for (ch = 0; ch < 3; ch++) { o->ymin[ch] = -1; o->ymax[ch] = 1; }
        return;
    }
    if (!ensure_plot_buf()) {
        o->show = 0;
        for (ch = 0; ch < 3; ch++) { o->ymin[ch] = -1; o->ymax[ch] = 1; }
        return;
    }
    unwrap_sample(0, &u0);
    unwrap_sample(g.count - 1, &u_end);
    {
        int64_t u_vis0 = 0, u_vis1 = 0;
        int have = 0;
        u = u0;
        prev_raw = g.raw[index_pos(0)];
        for (i = 0; i < g.count; i++) {
            uint32_t p = index_pos(i);
            double t;
            if (i) {
                uint32_t r = g.raw[p];
                u += (uint32_t)(r - (uint32_t)prev_raw);
                prev_raw = r;
            }
            t = g.axis_fixed ? (double)(u - u0) * dt : (double)(u - u_end) * dt;
            if (t < xmin || t > xmax) continue;
            if (!have) { u_vis0 = u; have = 1; }
            u_vis1 = u;
        }
        if (!have) {
            o->show = 0;
            for (ch = 0; ch < 3; ch++) { o->ymin[ch] = -1; o->ymax[ch] = 1; }
            return;
        }
        span = (uint64_t)(u_vis1 - u_vis0) + 1u;
        /* Zoomed views stay on the synchronous graph path so the three
           channels update together. The full follow view may use the large
           snapshot path, up to WAVE_PLOT_MAX. */
        {
            uint32_t cap = g.follow ? WAVE_PLOT_MAX : 131072u;
            if (span > cap) {
                step = (uint32_t)((span + cap - 1u) / cap);
                if (step < 1u) step = 1u;
            } else step = 1u;
        }
        out_n = (uint32_t)((span + step - 1u) / step);
        if (out_n > WAVE_PLOT_MAX) out_n = WAVE_PLOT_MAX;
        if (out_n < 1u) out_n = 1u;
        bins = out_n;
        for (ch = 0; ch < 3; ch++) {
            for (i = 0; i < bins; i++) g_yplot[ch][i] = NAN;
        }
        u = u0;
        prev_raw = g.raw[index_pos(0)];
        for (i = 0; i < g.count; i++) {
            uint32_t p = index_pos(i);
            uint64_t off;
            double t;
            if (i) {
                uint32_t r = g.raw[p];
                u += (uint32_t)(r - (uint32_t)prev_raw);
                prev_raw = r;
            }
            t = g.axis_fixed ? (double)(u - u0) * dt : (double)(u - u_end) * dt;
            if (t < xmin || t > xmax) continue;
            off = (uint64_t)(u - u_vis0);
            if ((off % step) != 0) continue;
            {
                uint32_t b = (uint32_t)(off / step);
                if (b >= bins) continue;
                g_yplot[0][b] = (double)g.adc[p] * CODE_TO_VOLT;
                g_yplot[1][b] = (double)g.demod[p] * CODE_TO_VOLT;
                g_yplot[2][b] = (double)g.integral[p] * CODE_TO_VOLT;
            }
        }
        o->x0 = g.axis_fixed ? (double)(u_vis0 - u0) * dt : (double)(u_vis0 - u_end) * dt;
    }
    o->show = 1;
    o->bins = bins;
    o->dx = dt * (double)step;
    for (ch = 0; ch < 3; ch++) {
        if (!g.y_hold[ch]) {
            int any = 0;
            double lo = 0, hi = 0;
            for (i = 0; i < bins; i++) {
                double a = g_yplot[ch][i];
                if (!isfinite(a)) continue;
                if (!any) { lo = a; hi = a; any = 1; }
                if (a < lo) lo = a;
                if (a > hi) hi = a;
            }
            if (!any) { lo = -1; hi = 1; }
            else {
                double pad = (hi - lo) * 0.05;
                if (pad < 1e-9) pad = 1e-9;
                lo -= pad; hi += pad;
                if (!(hi > lo)) { lo -= 1e-9; hi += 1e-9; }
            }
            if (!g.y_inited[ch] || lo < g.ymin[ch] || hi > g.ymax[ch]) {
                g.ymin[ch] = lo;
                g.ymax[ch] = hi;
                g.y_inited[ch] = 1;
            }
        }
        o->ymin[ch] = g.ymin[ch];
        o->ymax[ch] = g.ymax[ch];
        o->plots[ch] = g_yplot[ch];
    }
}

void wave_init(void) {
    memset(&g, 0, sizeof g);
    InitializeCriticalSection(&g_cs);
    g_cs_ready = 1;
    set_text(g.local_ip, 64, "192.168.1.102");
    set_text(g.fpga_ip, 64, "192.168.1.10");
    g.port = 1234;
    g.cap_index = 2;
    g.win_index = 1;
    g.rate = 1000000u;
    g.cursor_a = -0.001;
    g.cursor_b = 0;
    g.user_xmin = -0.01;
    g.user_xmax = 0;
    g.ymin[0] = g.ymin[1] = g.ymin[2] = -1;
    g.ymax[0] = g.ymax[1] = g.ymax[2] = 1;
    set_text(g.status, (int)sizeof g.status, "就绪。点击开始实时显示或单次采集。");
    format_cursor();
    format_flags_now();
    recompute_stats_values();
}

void wave_shutdown(void) {
    if (g.udp_open) send_cmd("S0");
    close_socket();
    if (g_job) {
        WaitForSingleObject(g_job->thread, 120000);
        CloseHandle(g_job->thread);
        free(g_job->raw); free(g_job->adc); free(g_job->demod); free(g_job->integral);
        free(g_job);
        g_job = 0;
    }
    free_store();
    free(g_q);
    g_q = 0;
    if (g_cs_ready) {
        DeleteCriticalSection(&g_cs);
        g_cs_ready = 0;
    }
    if (g_wsa) { WSACleanup(); g_wsa = 0; }
}

void wave_snap(WaveSnap *out) {
    memset(out, 0, sizeof *out);
    g.bad += (uint32_t)InterlockedExchange(&g_rx_bad, 0);
    out->valid_packets = g.valid;
    out->lost_packets = g.lost;
    out->bad_packets = g.bad;
    out->dup_packets = g.dup;
    out->reorder_packets = g.reorder;
    out->host_drops = (double)InterlockedCompareExchange(&g_host_drop, 0, 0);
    out->sample_count = g.count;
    out->target_count = k_target[g.cap_index];
    if (g.mode == MODE_CAPTURE && g.latched_target)
        out->progress = 100.0 * (double)g.count / (double)g.latched_target;
    else if (g.complete) out->progress = 100;
    out->parser_ok = g.parser_ok;
    out->adc_pp = g_adc_pp; out->adc_rms = g_adc_rms; out->adc_vpp = g_adc_vpp;
    out->demod_pp = g_demod_pp; out->demod_rms = g_demod_rms;
    out->integral_pp = g_integral_pp; out->integral_rms = g_integral_rms;
    out->udp_on = g.udp_open;
    out->running = g.running;
    out->complete = g.complete;
    out->discontinuous = g.discontinuous;
    out->graph_dirty = g.graph_dirty;
    out->push_cursor = g.push_cursor;
    out->cursor_a = g.cursor_a;
    out->cursor_b = g.cursor_b;
    g.push_cursor = 0;
    set_text(out->local_ip, 64, g.local_ip);
    set_text(out->fpga_ip, 64, g.fpga_ip);
    set_text(out->status, 512, g.status);
    set_text(out->flags, 256, g.flags);
    set_text(out->cursor, 320, g.cursor);
    set_text(out->freq, 64, g.freq);
    set_text(out->adc_stats, 256, g.adc_stats);
    set_text(out->demod_stats, 256, g.demod_stats);
    set_text(out->integral_stats, 256, g.integral_stats);
}

void wave_pump(void) {
    int rounds = 0;
    poll_save();
    g.bad += (uint32_t)InterlockedExchange(&g_rx_bad, 0);
    if (g.mode == MODE_PREPARE && GetTickCount64() >= g.prepare_at) begin_capture_now();
    while (rounds < 2000) {
        uint8_t data[SLOT_MAX];
        int len = 0;
        if (!pop_slot(data, &len)) break;
        rounds++;
        if (g.mode == MODE_PREPARE) continue;
        ingest_raw(data, len);
        if (g.mode == MODE_IDLE) break;
    }
    refresh_running_message();
    format_flags_now();
    if (g.graph_dirty) recompute_stats_values();
}

int wave_take_graph(WaveGraph *out) {
    if (!g.graph_dirty) return 0;
    g.graph_dirty = 0;
    build_graph(out);
    return 1;
}

int wave_set_local_ip(const char *ip) {
    uint32_t host;
    if (g.mode != MODE_IDLE) {
        set_text(g.status, (int)sizeof g.status, "采集中不能修改网络参数");
        return 0;
    }
    if (!parse_ipv4(ip, &host)) {
        set_text(g.status, (int)sizeof g.status, "本机 IP 无效，已恢复");
        return 0;
    }
    set_text(g.local_ip, 64, ip);
    return 1;
}

int wave_set_fpga_ip(const char *ip) {
    uint32_t host;
    if (g.mode != MODE_IDLE) {
        set_text(g.status, (int)sizeof g.status, "采集中不能修改网络参数");
        return 0;
    }
    if (!parse_ipv4(ip, &host) || host == 0) {
        set_text(g.status, (int)sizeof g.status, "FPGA IP 无效，已恢复");
        return 0;
    }
    set_text(g.fpga_ip, 64, ip);
    return 1;
}

int wave_set_port(double port) {
    double ipart;
    if (g.mode != MODE_IDLE) {
        set_text(g.status, (int)sizeof g.status, "采集中不能修改网络参数");
        return 0;
    }
    if (!isfinite(port) || modf(port, &ipart) != 0.0 || port < 1 || port > 65535) {
        set_text(g.status, (int)sizeof g.status, "端口无效，已恢复");
        return 0;
    }
    g.port = (int)port;
    return 1;
}

const char *wave_local_ip(void) { return g.local_ip; }
const char *wave_fpga_ip(void) { return g.fpga_ip; }
double wave_port(void) { return (double)g.port; }
int wave_cap_index(void) { return g.cap_index; }
int wave_win_index(void) { return g.win_index; }

int wave_set_cap_index(int index) {
    if (index < 0 || index > 4) return 0;
    if (g.mode == MODE_CAPTURE || g.mode == MODE_PREPARE) {
        set_text(g.status, (int)sizeof g.status, "采集中不能修改时长");
        return 0;
    }
    g.cap_index = index;
    return 1;
}

int wave_set_win_index(int index) {
    if (index < 0 || index > 3) return 0;
    g.win_index = index;
    if (!g.axis_fixed) g.graph_dirty = 1;
    return 1;
}

void wave_set_delay_index(int index) {
    if (index < 0 || index > 2) return;
    g.delay_index = index;
    format_cursor();
}

void wave_start_realtime(void) {
    if (g.mode == MODE_CAPTURE || g.mode == MODE_PREPARE) {
        set_text(g.status, (int)sizeof g.status, "请先停止单次采集");
        return;
    }
    if (g.mode == MODE_REALTIME) {
        set_text(g.status, (int)sizeof g.status, "实时显示已在运行");
        return;
    }
    if (!open_udp()) return;
    clear_queue();
    reset_counters();
    if (!alloc_store(RING_CAP, 1)) {
        g.running = 0;
        return;
    }
    g.axis_fixed = 0;
    g.follow = 1;
    g.y_hold[0] = g.y_hold[1] = g.y_hold[2] = 0;
    g.y_inited[0] = g.y_inited[1] = g.y_inited[2] = 0;
    g.mode = MODE_REALTIME;
    g.running = 1;
    g.run_since = GetTickCount64();
    g.graph_dirty = 1;
    if (!send_cmd("S1")) {
        g.mode = MODE_IDLE;
        g.running = 0;
        return;
    }
    set_text(g.status, (int)sizeof g.status, "实时显示中");
}

void wave_start_capture(void) {
    if (g.mode == MODE_REALTIME) {
        set_text(g.status, (int)sizeof g.status, "请先停止实时显示");
        return;
    }
    if (g.mode == MODE_CAPTURE || g.mode == MODE_PREPARE) {
        set_text(g.status, (int)sizeof g.status, "单次采集已在进行");
        return;
    }
    if (!open_udp()) return;
    send_cmd("S0");
    g.mode = MODE_PREPARE;
    g.running = 1;
    g.prepare_at = GetTickCount64() + 150;
    set_text(g.status, (int)sizeof g.status, "准备单次采集，正在丢弃旧数据");
}

void wave_stop(void) {
    if (g.mode == MODE_PREPARE) {
        send_cmd("S0");
        g.mode = MODE_IDLE;
        g.running = 0;
        set_text(g.status, (int)sizeof g.status, "已停止");
        return;
    }
    if (g.mode == MODE_CAPTURE) {
        finish_capture(1);
        return;
    }
    if (g.mode == MODE_REALTIME) {
        send_cmd("S0");
        g.mode = MODE_IDLE;
        g.running = 0;
        g.follow = 1;
        g.graph_dirty = 1;
        recompute_stats_values();
        set_text(g.status, (int)sizeof g.status, "已停止，保留最后一窗数据");
        return;
    }
    if (g.udp_open) send_cmd("S0");
    set_text(g.status, (int)sizeof g.status, "已停止");
}

void wave_restore_view(void) {
    g.follow = 1;
    g.y_hold[0] = g.y_hold[1] = g.y_hold[2] = 0;
    g.y_inited[0] = g.y_inited[1] = g.y_inited[2] = 0;
    g.graph_dirty = 1;
}

void wave_request_graph(void) {
    g.graph_dirty = 1;
}

void wave_simulate_1s(void) {
    const uint32_t n = 1000000u;
    const double two_pi = 6.28318530717958647692;
    uint32_t i;
    if (g.mode != MODE_IDLE) {
        set_text(g.status, (int)sizeof g.status, "请先停止当前采集");
        return;
    }
    if (!alloc_store(n, 0)) return;
    reset_counters();
    g.rate = 1000000u;
    g.have_rate = 1;
    g.latched_target = n;
    for (i = 0; i < n; i++) {
        double t = (double)i / 1000000.0;
        double adc = 926693056.0 * sin(two_pi * 62344.139650 * t);
        double demod = 400000000.0 * sin(two_pi * 1000.0 * t);
        double integ = 150000000.0 * sin(two_pi * 1000.0 * t);
        g.adc[i] = (int32_t)llround(adc);
        g.demod[i] = (int32_t)llround(demod);
        g.integral[i] = (int32_t)llround(integ);
        g.raw[i] = i;
    }
    g.count = n;
    g.axis_fixed = 1;
    g.follow = 1;
    g.running = 0;
    g.complete = 1;
    g.y_hold[0] = g.y_hold[1] = g.y_hold[2] = 0;
    g.y_inited[0] = g.y_inited[1] = g.y_inited[2] = 0;
    g.graph_dirty = 1;
    recompute_stats_values();
    set_text(g.status, (int)sizeof g.status, "模拟1秒：1000000点，ADC 62.344 kHz，解调/积分 1 kHz。未连接FPGA");
}

void wave_selftest(void) {
    uint8_t pkt[128];
    int ok = 1;
    int a0[4] = {1, 2, 3, 4}, d0[4] = {2, 2, 2, 2}, q0[4] = {4, 4, 4, 4};
    int a1[4] = {5, 6, 7, 8}, d1[4] = {3, 3, 3, 3}, q1[4] = {5, 5, 5, 5};
    int ar[2] = {9, 9}, dr[2] = {1, 1}, qr[2] = {1, 1};
    int len;
    void *block;
    if (g.mode != MODE_IDLE) {
        set_text(g.status, (int)sizeof g.status, "请先停止当前采集");
        return;
    }
    ok &= check_restore();
    ok &= check_freq_case();
    ok &= check_wrap_math();
    ok &= check_trim();
    block = malloc((size_t)5000000u * (sizeof(int32_t) * 3u + sizeof(uint32_t)));
    ok &= block != 0;
    free(block);
    reset_counters();
    if (!alloc_store(32, 0)) {
        g.parser_ok = 0;
        set_text(g.status, (int)sizeof g.status, "自检失败");
        return;
    }
    g.mode = MODE_CAPTURE;
    g.latched_target = 1000;
    g.axis_fixed = 1;
    len = build_packet(pkt, 1, 0, 1000000u, 0x03, a0, d0, q0, 4);
    ingest_raw(pkt, len);
    ingest_raw(pkt, len);
    g.bad++;
    len = build_packet(pkt, 3, 6, 1000000u, 0x03, a1, d1, q1, 4);
    ingest_raw(pkt, len);
    len = build_packet(pkt, 2, 4, 1000000u, 0x03, ar, dr, qr, 2);
    ingest_raw(pkt, len);
    ok &= g.valid == 4 && g.lost == 1 && g.bad == 1 && g.dup == 1 && g.reorder == 1;
    ok &= g.count == 8 && g.discontinuous == 1;
    ok &= g.raw && g.raw[0] == 0 && g.raw[4] == 6 && g.raw[7] == 9;
    g.mode = MODE_IDLE;
    g.running = 0;
    g.complete = 0;
    g.axis_fixed = 1;
    g.follow = 1;
    g.y_hold[0] = g.y_hold[1] = g.y_hold[2] = 0;
    g.y_inited[0] = g.y_inited[1] = g.y_inited[2] = 0;
    g.cursor_a = 0;
    g.cursor_b = 0.001;
    g.push_cursor = 1;
    g.parser_ok = ok ? 1 : 0;
    g.graph_dirty = 1;
    g.last_rx = GetTickCount64();
    format_cursor();
    format_flags_now();
    recompute_stats_values();
    if (ok) set_text(g.status, (int)sizeof g.status, "自检完成：幅值恢复、序号回绕、重复包、乱序包和截断通过");
    else set_text(g.status, (int)sizeof g.status, "自检失败");
}

void wave_set_csv_path(const char *path) { set_text(g.csv_path, (int)sizeof g.csv_path, path ? path : ""); }
void wave_set_npz_path(const char *path) { set_text(g.npz_path, (int)sizeof g.npz_path, path ? path : ""); }
void wave_save_csv(void) { start_save(1); }
void wave_save_npz(void) { start_save(2); }

void wave_on_graph(int which, uint32_t changes, double cursor_a, double cursor_b,
                   double xmin, double xmax, double ymin, double ymax) {
    if (which < 0 || which > 2) return;
    if (changes & 4u) {
        if (isfinite(xmin) && isfinite(xmax) && xmax > xmin) {
            g.follow = 0;
            g.user_xmin = xmin;
            g.user_xmax = xmax;
            /* A time zoom also reports a Y box. Keeping that box clips the
               fast ADC sine into a solid bar, so fit Y to the new window. */
            g.y_hold[0] = g.y_hold[1] = g.y_hold[2] = 0;
            g.y_inited[0] = g.y_inited[1] = g.y_inited[2] = 0;
            g.graph_dirty = 1;
        }
    } else if (changes & 8u) {
        if (isfinite(ymin) && isfinite(ymax) && ymax > ymin) {
            g.y_hold[which] = 1;
            g.y_inited[which] = 1;
            g.ymin[which] = ymin;
            g.ymax[which] = ymax;
        }
    }
    if (changes & 3u) {
        if (isfinite(cursor_a)) g.cursor_a = cursor_a;
        if (isfinite(cursor_b)) g.cursor_b = cursor_b;
        format_cursor();
    }
}
