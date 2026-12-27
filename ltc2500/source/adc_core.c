#define WIN32_LEAN_AND_MEAN
#include "adc_core.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <winsock2.h>
#include <windows.h>

#ifndef IOC_VENDOR
#define IOC_VENDOR 0x18000000UL
#endif
#ifndef _WSAIOW
#define _WSAIOW(x, y) (IOC_IN | (x) | (y))
#endif
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

#define PKT_BYTES 1472
#define SAMPLES_PER_PKT 366
#define RING_N 4096
#define CHUNK 1000000u
#define CSV_ROWS 40000u

enum { PH_IDLE = 0, PH_STOP = 1, PH_TIME = 2, PH_START = 3 };

static const uint32_t k_seconds[5] = {1u, 2u, 5u, 10u, 60u};
static const char *k_time_cmd[5] = {"T001", "T002", "T005", "T010", "T060"};
static const uint32_t k_win_us[24] = {
    1u, 2u, 5u, 10u, 20u, 50u, 100u, 200u, 500u,
    1000u, 2000u, 5000u, 10000u, 20000u, 50000u, 100000u, 200000u, 500000u,
    1000000u, 2000000u, 5000000u, 10000000u, 30000000u, 60000000u};
static const double k_vrange[7] = {0.0, 0.5, 1.0, 2.0, 4.0, 4.096, 5.0};

static CRITICAL_SECTION g_cs;
static int g_cs_ok;
static char g_status[384];
static char g_link[192];
static char g_cap[384];
static char g_file[384];
static char g_axis[384];
static char g_ip[32];
static int g_port = 1234;
static int g_endian_mode;
static int g_cap_index;
static int g_win_index = 13;
static int g_vrange_index = 5;
static int g_udp_on;
static int g_capturing;
static int g_complete;
static int g_paused;
static int g_parser_ok;
static int g_graph_dirty = 1;
static int g_view_pending;
static int g_follow = 1;
static int g_push_window;
static int g_cursors_dirty = 1;
static int g_sim_pending;
static int g_phase;
static int g_start_chain;
static int g_burst_i;
static uint32_t g_burst_t0;
static uint32_t g_deadline;
static char g_burst[5];
static double g_t1_ms;
static double g_t2_ms = 1.0;
static double g_v1 = -1.0;
static double g_v2 = 1.0;
static double g_zoom = 1.0;
static int g_y_override;
static double g_y_lo = -4.096;
static double g_y_hi = 4.096;
static double g_view_x0;
static double g_view_x1 = 0.02;
static uint32_t g_rx, g_valid, g_bad, g_lost, g_dup, g_drop;
static uint32_t g_sample_count, g_sample_hi, g_target;
static uint32_t g_display_count;
static double g_disp_min, g_disp_max;

static int32_t **g_chunks;
static uint32_t g_chunk_n;
static uint32_t g_sample_cap;
static uint8_t *g_seen;
static uint32_t g_packet_count;
static uint32_t g_last_keep;
static uint32_t g_unique;
static uint32_t g_max_seq;
static int g_have_seq;

static double *g_y;
static SOCKET g_sock = INVALID_SOCKET;
static HANDLE g_thread;
static volatile LONG g_stop;
static struct sockaddr_in g_fpga;
static int g_wsa;

typedef struct RxSlot { int len; uint8_t data[PKT_BYTES]; } RxSlot;
static RxSlot *g_ring;
static uint32_t g_rr, g_rw;

static FILE *g_csv;
static uint32_t g_csv_pos;
static uint32_t g_csv_rows;
static int g_csv_on;
static wchar_t g_csv_path[1024];
static wchar_t g_png_path[1024];

static uint32_t now_ms(void) { return (uint32_t)GetTickCount(); }

static void set_status(const char *s) { snprintf(g_status, sizeof g_status, "%s", s); }

static void refresh_fpga(void) {
    memset(&g_fpga, 0, sizeof g_fpga);
    g_fpga.sin_family = AF_INET;
    g_fpga.sin_port = htons((unsigned short)g_port);
    g_fpga.sin_addr.s_addr = inet_addr(g_ip);
}

static int ensure_y(void) {
    if (g_y) return 1;
    g_y = (double *)malloc(sizeof(double) * ADC_PLOT_MAX);
    return g_y != 0;
}

static void free_storage(void) {
    uint32_t i;
    if (g_csv) { fclose(g_csv); g_csv = 0; g_csv_on = 0; }
    for (i = 0; g_chunks && i < g_chunk_n; i++) free(g_chunks[i]);
    free(g_chunks);
    free(g_seen);
    g_chunks = 0;
    g_seen = 0;
    g_chunk_n = 0;
    g_sample_cap = 0;
    g_packet_count = 0;
    g_last_keep = 0;
    g_unique = 0;
    g_sample_count = 0;
    g_sample_hi = 0;
    g_max_seq = 0;
    g_have_seq = 0;
}

static int alloc_storage(uint32_t samples) {
    uint32_t i, n;
    free_storage();
    if (!samples) return 0;
    g_packet_count = (samples + SAMPLES_PER_PKT - 1u) / SAMPLES_PER_PKT;
    g_last_keep = samples - (g_packet_count - 1u) * SAMPLES_PER_PKT;
    g_chunk_n = (samples + CHUNK - 1u) / CHUNK;
    g_chunks = (int32_t **)calloc(g_chunk_n, sizeof(int32_t *));
    g_seen = (uint8_t *)calloc((g_packet_count + 7u) / 8u, 1);
    if (!g_chunks || !g_seen) { free_storage(); return 0; }
    for (i = 0; i < g_chunk_n; i++) {
        n = samples - i * CHUNK;
        if (n > CHUNK) n = CHUNK;
        g_chunks[i] = (int32_t *)calloc(n, sizeof(int32_t));
        if (!g_chunks[i]) { free_storage(); return 0; }
    }
    g_sample_cap = samples;
    g_target = samples;
    return 1;
}

static int seen_test(uint32_t p) {
    if (!g_seen || p >= g_packet_count) return 0;
    return (g_seen[p >> 3] >> (p & 7)) & 1;
}

static void seen_set(uint32_t p) { g_seen[p >> 3] |= (uint8_t)(1u << (p & 7)); }

static int put_sample(uint32_t index, int32_t code) {
    uint32_t c, n;
    if (index >= g_sample_cap || !g_chunks) return 0;
    c = index / CHUNK;
    n = g_sample_cap - c * CHUNK;
    if (n > CHUNK) n = CHUNK;
    if ((index % CHUNK) >= n || !g_chunks[c]) return 0;
    g_chunks[c][index % CHUNK] = code;
    return 1;
}

static int slot_ok(uint32_t index) {
    uint32_t c, n;
    if (index >= g_sample_cap || !g_chunks) return 0;
    c = index / CHUNK;
    if (c >= g_chunk_n || !g_chunks[c]) return 0;
    n = g_sample_cap - c * CHUNK;
    if (n > CHUNK) n = CHUNK;
    return (index % CHUNK) < n;
}

static int get_sample(uint32_t index, int32_t *code) {
    uint32_t pkt, off;
    if (!slot_ok(index)) return 0;
    pkt = index / SAMPLES_PER_PKT;
    off = index % SAMPLES_PER_PKT;
    if (pkt >= g_packet_count || !seen_test(pkt)) return 0;
    if (pkt + 1u == g_packet_count && off >= g_last_keep) return 0;
    *code = g_chunks[index / CHUNK][index % CHUNK];
    return 1;
}

static double code_to_v(int32_t code) {
    return (double)code / 2147483648.0 * 4.096;
}

static void mark_view(void) {
    if (g_paused) g_view_pending = 1;
    else g_graph_dirty = 1;
}

static int header_endian(const uint8_t *p) {
    if (p[0] == 0xAA && p[1] == 0xBB && p[2] == 0xCC && p[3] == 0xDD) return 1;
    if (p[0] == 0xDD && p[1] == 0xCC && p[2] == 0xBB && p[3] == 0xAA) return 0;
    return -1;
}

static uint32_t read_u32(const uint8_t *p, int be) {
    if (be) return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
}

static int decode_packet(const uint8_t *p, int len, int *be, uint32_t *seq) {
    int e;
    if (len != PKT_BYTES) return 0;
    e = header_endian(p);
    if (e < 0) return 0;
    if (g_endian_mode == 1 && e != 1) return 0;
    if (g_endian_mode == 2 && e != 0) return 0;
    *be = e;
    *seq = read_u32(p + 4, e);
    return 1;
}

static void ingest(const uint8_t *p, int len) {
    int be = 0, keep, i;
    uint32_t seq = 0, base;
    g_rx++;
    if (!decode_packet(p, len, &be, &seq)) { g_bad++; return; }
    if (!g_capturing || !g_sample_cap) return;
    if (seq >= g_packet_count) { g_drop++; return; }
    if (seen_test(seq)) { g_valid++; g_dup++; return; }
    if (!g_have_seq) {
        g_lost += seq;
        g_have_seq = 1;
        g_max_seq = seq;
    } else if (seq > g_max_seq) {
        g_lost += seq - g_max_seq - 1u;
        g_max_seq = seq;
    }
    keep = (seq + 1u == g_packet_count) ? (int)g_last_keep : SAMPLES_PER_PKT;
    base = seq * SAMPLES_PER_PKT;
    for (i = 0; i < keep; i++) put_sample(base + (uint32_t)i, (int32_t)read_u32(p + 8 + i * 4, be));
    seen_set(seq);
    g_unique++;
    g_valid++;
    g_sample_count += (uint32_t)keep;
    if (base + (uint32_t)keep > g_sample_hi) g_sample_hi = base + (uint32_t)keep;
    if (!g_paused) g_graph_dirty = 1;
    if (g_unique >= g_packet_count) {
        g_capturing = 0;
        g_complete = 1;
        snprintf(g_status, sizeof g_status, "采集完成，收到 %u 点", g_sample_count);
        snprintf(g_cap, sizeof g_cap, "采集完成");
    }
}

static DWORD WINAPI rx_thread(LPVOID arg) {
    uint8_t buf[2048];
    (void)arg;
    while (!g_stop) {
        int n = recvfrom(g_sock, (char *)buf, sizeof buf, 0, 0, 0);
        RxSlot slot;
        if (n == SOCKET_ERROR) {
            int e = WSAGetLastError();
            if (g_stop) break;
            if (e == WSAETIMEDOUT || e == WSAEWOULDBLOCK || e == WSAECONNRESET) continue;
            continue;
        }
        if (n < 0) n = 0;
        slot.len = n;
        if (n > PKT_BYTES) n = PKT_BYTES;
        memcpy(slot.data, buf, (size_t)n);
        if (n < PKT_BYTES) memset(slot.data + n, 0, (size_t)(PKT_BYTES - n));
        EnterCriticalSection(&g_cs);
        if (g_ring && ((g_rw + 1u) % RING_N) != g_rr) {
            g_ring[g_rw] = slot;
            g_rw = (g_rw + 1u) % RING_N;
        } else g_drop++;
        LeaveCriticalSection(&g_cs);
    }
    return 0;
}

static void drain(void) {
    for (;;) {
        RxSlot slot;
        int have = 0;
        if (!g_cs_ok) return;
        EnterCriticalSection(&g_cs);
        if (g_ring && g_rr != g_rw) {
            slot = g_ring[g_rr];
            g_rr = (g_rr + 1u) % RING_N;
            have = 1;
        }
        LeaveCriticalSection(&g_cs);
        if (!have) break;
        ingest(slot.data, slot.len);
    }
}

static void send_cmd(const char *cmd) {
    if (!g_udp_on || g_sock == INVALID_SOCKET) return;
    sendto(g_sock, cmd, 4, 0, (struct sockaddr *)&g_fpga, sizeof g_fpga);
}

static void arm_burst(const char *cmd) {
    memcpy(g_burst, cmd, 4);
    g_burst[4] = 0;
    g_burst_i = 1;
    g_burst_t0 = now_ms();
    send_cmd(g_burst);
}

static void begin_phase(int phase) {
    g_phase = phase;
    if (phase == PH_STOP) arm_burst("BBBB");
    else if (phase == PH_TIME) arm_burst(k_time_cmd[g_cap_index]);
    else if (phase == PH_START) {
        arm_burst("AAAA");
        g_capturing = 1;
        g_complete = 0;
        g_deadline = g_burst_t0 + (k_seconds[g_cap_index] + 5u) * 1000u;
        snprintf(g_cap, sizeof g_cap, "正在采集 %u 秒", k_seconds[g_cap_index]);
        set_status("正在采集");
    }
}

static int to_wide(const char *utf8, wchar_t *out, int cap) {
    int n;
    if (!utf8 || !out || cap < 2) return 0;
    n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, cap);
    return n > 0;
}

static int ensure_parent(wchar_t *path) {
    wchar_t *p;
    size_t i, n = wcslen(path);
    for (i = 0; i < n; i++) if (path[i] == L'/') path[i] = L'\\';
    p = wcsrchr(path, L'\\');
    if (!p || p == path) return 1;
    *p = 0;
    for (i = 0; path[i]; i++) {
        if (path[i] == L'\\' && i > 0 && path[i - 1] != L':') {
            path[i] = 0;
            if (!CreateDirectoryW(path, 0) && GetLastError() != ERROR_ALREADY_EXISTS) {
                path[i] = L'\\';
                *p = L'\\';
                return 0;
            }
            path[i] = L'\\';
        }
    }
    if (!CreateDirectoryW(path, 0) && GetLastError() != ERROR_ALREADY_EXISTS) {
        *p = L'\\';
        return 0;
    }
    *p = L'\\';
    return 1;
}

static void y_limits(double data_lo, double data_hi, double *lo, double *hi) {
    double a, b, mid, half;
    if (g_y_override) { a = g_y_lo; b = g_y_hi; }
    else if (g_vrange_index <= 0) {
        if (!(data_hi > data_lo)) { a = -4.096; b = 4.096; }
        else {
            double pad = (data_hi - data_lo) * 0.1;
            if (pad < 1e-9) pad = 1e-9;
            a = data_lo - pad;
            b = data_hi + pad;
        }
    } else {
        a = -k_vrange[g_vrange_index];
        b = k_vrange[g_vrange_index];
    }
    if (g_zoom < 0.05) g_zoom = 0.05;
    if (g_zoom > 40.0) g_zoom = 40.0;
    mid = (a + b) * 0.5;
    half = (b - a) * 0.5 / g_zoom;
    if (half < 1e-12) half = 1e-12;
    *lo = mid - half;
    *hi = mid + half;
}

static void build_graph(AdcGraph *o) {
    uint32_t win_n, last, vis0, vis1, span, step, n, i;
    int have = 0;
    double lo = 0, hi = 0;
    memset(o, 0, sizeof *o);
    o->dx = 1e-6;
    o->y = g_y;
    win_n = k_win_us[g_win_index];
    if (!g_follow) {
        double s0 = g_view_x0 * 1e6;
        double s1 = g_view_x1 * 1e6;
        if (s0 < 0) s0 = 0;
        if (s1 < s0 + 1) s1 = s0 + 1;
        vis0 = s0 > 4294967294.0 ? 4294967294u : (uint32_t)s0;
        vis1 = s1 > 4294967295.0 ? 4294967295u : (uint32_t)ceil(s1);
    } else if (g_sample_hi == 0) {
        vis0 = 0;
        vis1 = 0;
    } else {
        last = g_sample_hi - 1u;
        vis0 = (uint32_t)(((uint64_t)last / win_n) * win_n);
        vis1 = vis0 + win_n;
        if (vis1 > g_sample_hi) vis1 = g_sample_hi;
    }
    if (vis1 > vis0 && ensure_y()) {
        span = vis1 - vis0;
        step = span > ADC_PLOT_MAX ? (span + ADC_PLOT_MAX - 1u) / ADC_PLOT_MAX : 1u;
        n = (span + step - 1u) / step;
        if (n > ADC_PLOT_MAX) n = ADC_PLOT_MAX;
        for (i = 0; i < n; i++) {
            uint32_t idx = vis0 + i * step;
            int32_t code = 0;
            if (idx >= vis1 || !get_sample(idx, &code)) g_y[i] = NAN;
            else {
                g_y[i] = code_to_v(code);
                if (!have || g_y[i] < lo) lo = g_y[i];
                if (!have || g_y[i] > hi) hi = g_y[i];
                have = 1;
            }
        }
        o->show = 1;
        o->count = n;
        o->x0 = (double)vis0 / 1e6;
        o->dx = (double)step / 1e6;
        g_display_count = n;
        g_disp_min = have ? lo : 0;
        g_disp_max = have ? hi : 0;
        snprintf(g_axis, sizeof g_axis, "时间窗 %.6g s，步长 %u，显示 %u 点。不超过 1048576 点时按原始采样绘制。",
                 win_n / 1e6, step, n);
    } else {
        g_display_count = 0;
        g_disp_min = 0;
        g_disp_max = 0;
        n = 0;
        step = 1;
        snprintf(g_axis, sizeof g_axis, "时间窗 %.6g s，暂无采样点。", win_n / 1e6);
    }
    if (g_follow) {
        o->x_min = g_sample_hi ? (double)vis0 / 1e6 : 0;
        o->x_max = o->x_min + (double)win_n / 1e6;
    } else {
        o->x_min = g_view_x0;
        o->x_max = g_view_x1;
    }
    if (!(o->x_max > o->x_min)) o->x_max = o->x_min + 1e-6;
    y_limits(g_disp_min, g_disp_max, &o->y_min, &o->y_max);
    g_view_x0 = o->x_min;
    g_view_x1 = o->x_max;
    o->y = g_y;
}

static double lookup_v(double sec) {
    int32_t code = 0;
    double x;
    if (sec <= 0) return get_sample(0, &code) ? code_to_v(code) : 0;
    x = sec * 1e6;
    if (x >= 4294967295.0) return 0;
    return get_sample((uint32_t)(x + 0.5), &code) ? code_to_v(code) : 0;
}

static int parser_probe(void) {
    uint8_t pkt[PKT_BYTES];
    int be = 0;
    uint32_t seq = 1;
    int32_t code;
    double v;
    memset(pkt, 0, sizeof pkt);
    pkt[0] = 0xAA; pkt[1] = 0xBB; pkt[2] = 0xCC; pkt[3] = 0xDD;
    pkt[8] = 0x40;
    if (!decode_packet(pkt, PKT_BYTES, &be, &seq) || !be || seq != 0) return 0;
    code = (int32_t)read_u32(pkt + 8, 1);
    v = code_to_v(code);
    if (code != 0x40000000 || fabs(v - 2.048) > 1e-6) return 0;
    if (fabs(code_to_v((int32_t)0xC0000000) + 2.048) > 1e-6) return 0;
    if (fabs(code_to_v(0x20000000) - 1.024) > 1e-6) return 0;
    memset(pkt, 0, sizeof pkt);
    pkt[0] = 0xDD; pkt[1] = 0xCC; pkt[2] = 0xBB; pkt[3] = 0xAA;
    pkt[4] = 7;
    pkt[8] = 0x00; pkt[9] = 0x00; pkt[10] = 0x00; pkt[11] = 0x40;
    g_endian_mode = 0;
    if (!decode_packet(pkt, PKT_BYTES, &be, &seq) || be || seq != 7) return 0;
    if ((int32_t)read_u32(pkt + 8, 0) != 0x40000000) return 0;
    return 1;
}

void adc_init(void) {
    if (!g_cs_ok) { InitializeCriticalSection(&g_cs); g_cs_ok = 1; }
    snprintf(g_ip, sizeof g_ip, "192.168.1.10");
    g_port = 1234;
    g_target = 1000000u;
    g_t1_ms = 0;
    g_t2_ms = 1;
    g_v1 = -1;
    g_v2 = 1;
    set_status("就绪。请先打开 UDP。");
    snprintf(g_link, sizeof g_link, "UDP 未打开");
    snprintf(g_cap, sizeof g_cap, "未采集");
    snprintf(g_file, sizeof g_file, "");
    snprintf(g_axis, sizeof g_axis, "时间窗只改变显示，不改变采样率。");
    to_wide("D:\\labviewdsl\\adc_capture\\adc_data.csv", g_csv_path, 1024);
    to_wide("D:\\labviewdsl\\adc_capture\\adc_waveform.png", g_png_path, 1024);
    refresh_fpga();
    if (!g_wsa) {
        WSADATA w;
        if (WSAStartup(MAKEWORD(2, 2), &w) == 0) g_wsa = 1;
    }
}

void adc_shutdown(void) {
    adc_close();
    free_storage();
    free(g_y);
    g_y = 0;
    if (g_wsa) { WSACleanup(); g_wsa = 0; }
    if (g_cs_ok) { DeleteCriticalSection(&g_cs); g_cs_ok = 0; }
}

void adc_snap(AdcSnap *o) {
    double dt;
    memset(o, 0, sizeof *o);
    o->rx_packets = g_rx;
    o->valid_packets = g_valid;
    o->bad_packets = g_bad;
    o->lost_packets = g_lost;
    o->dup_packets = g_dup;
    o->drop_packets = g_drop;
    o->sample_count = g_sample_count;
    o->target_count = g_target;
    o->display_count = g_display_count;
    o->disp_min = g_disp_min;
    o->disp_max = g_disp_max;
    o->t1_ms = g_t1_ms;
    o->t2_ms = g_t2_ms;
    o->v1 = g_v1;
    o->v2 = g_v2;
    dt = fabs(g_t2_ms - g_t1_ms) / 1000.0;
    o->delta_t = dt;
    o->freq_hz = dt > 1e-12 ? 1.0 / dt : 0;
    o->delta_v = g_v2 - g_v1;
    o->v_at_t1 = lookup_v(g_view_x0 + g_t1_ms / 1000.0);
    o->v_at_t2 = lookup_v(g_view_x0 + g_t2_ms / 1000.0);
    o->udp_on = g_udp_on;
    o->capturing = g_capturing;
    o->complete = g_complete;
    o->paused = g_paused;
    o->parser_ok = g_parser_ok;
    o->cursors_dirty = g_cursors_dirty;
    o->graph_dirty = g_graph_dirty;
    o->push_window = g_push_window;
    o->win_index = g_win_index;
    g_cursors_dirty = 0;
    g_push_window = 0;
    snprintf(o->status, sizeof o->status, "%s", g_status);
    snprintf(o->link, sizeof o->link, "%s", g_link);
    snprintf(o->cap, sizeof o->cap, "%s", g_cap);
    snprintf(o->file, sizeof o->file, "%s", g_file);
    snprintf(o->axis, sizeof o->axis, "%s", g_axis);
    snprintf(o->endian, sizeof o->endian, "%s", g_endian_mode == 1 ? "大端序" : g_endian_mode == 2 ? "小端序" : "自动识别");
}

const char *adc_status_text(void) { return g_status; }

void adc_note_graph_sent(void) {
    if (!g_sim_pending) return;
    g_sim_pending = 0;
    set_status("已生成 1 秒 1 kHz 演示波形，显示 1000000 点");
}

void adc_note_graph_failed(void) {
    g_sim_pending = 0;
    set_status("绘图更新失败");
}

void adc_pump(void) {
    drain();
    if (g_capturing && (int32_t)(now_ms() - g_deadline) >= 0) {
        g_capturing = 0;
        g_complete = 0;
        g_start_chain = 0;
        snprintf(g_status, sizeof g_status, "超过采集时间 5 秒仍未收齐，已停止。收到 %u / %u 点。", g_sample_count, g_target);
        snprintf(g_cap, sizeof g_cap, "数据不完整");
        begin_phase(PH_STOP);
    }
    adc_save_tick();
}

void adc_cmd_tick(void) {
    uint32_t el;
    if (g_phase == PH_IDLE) return;
    el = now_ms() - g_burst_t0;
    if (g_burst_i < 8) {
        if (el >= (uint32_t)g_burst_i * 20u) {
            send_cmd(g_burst);
            g_burst_i++;
        }
        return;
    }
    if (el < 180u) return;
    if (g_phase == PH_STOP && g_start_chain) begin_phase(PH_TIME);
    else if (g_phase == PH_TIME) begin_phase(PH_START);
    else g_phase = PH_IDLE;
}

int adc_cmd_active(void) { return g_phase != PH_IDLE; }

int adc_pump_needed(void) { return g_udp_on || g_capturing || g_csv_on || g_graph_dirty || g_phase != PH_IDLE; }

uint32_t adc_cmd_next_wait(void) {
    uint32_t el, target, d;
    if (g_phase == PH_IDLE) return 0;
    el = now_ms() - g_burst_t0;
    target = g_burst_i < 8 ? (uint32_t)g_burst_i * 20u : 180u;
    if (el >= target) return 1;
    d = target - el;
    if (d > 20u) d = 20u;
    if (d < 1u) d = 1u;
    return d;
}

const char *adc_ip(void) { return g_ip; }
double adc_port(void) { return (double)g_port; }

int adc_set_ip(const char *ip) {
    unsigned a, b, c, d;
    int n = 0;
    if (!ip || sscanf(ip, " %u.%u.%u.%u%n", &a, &b, &c, &d, &n) != 4 || ip[n] != 0 || a > 255 || b > 255 || c > 255 || d > 255) {
        set_status("IP 无效，已恢复");
        return 0;
    }
    snprintf(g_ip, sizeof g_ip, "%u.%u.%u.%u", a, b, c, d);
    refresh_fpga();
    return 1;
}

int adc_set_port(double port) {
    if (port < 1 || port > 65535 || port != floor(port)) {
        set_status("端口无效，已恢复");
        return 0;
    }
    g_port = (int)port;
    refresh_fpga();
    return 1;
}

void adc_set_endian(int index) { if (index >= 0 && index <= 2) g_endian_mode = index; }

void adc_set_capture_index(int index) {
    if (index < 0 || index > 4) return;
    g_cap_index = index;
    if (!g_capturing && !g_sim_pending) g_target = k_seconds[index] * 1000000u;
}

void adc_set_window_index(int index) {
    if (index < 0 || index > 23) return;
    g_win_index = index;
    g_follow = 1;
    mark_view();
}

void adc_set_vrange_index(int index) {
    if (index < 0 || index > 6) return;
    g_vrange_index = index;
    g_y_override = 0;
    g_zoom = 1;
    mark_view();
}

void adc_set_time_cursor(int which, double ms) {
    if (which) g_t2_ms = ms; else g_t1_ms = ms;
    g_cursors_dirty = 1;
}

void adc_set_volt_cursor(int which, double v) {
    if (which) g_v2 = v; else g_v1 = v;
}

void adc_nudge_time(int which, int direction) {
    double *t = which ? &g_t2_ms : &g_t1_ms;
    *t += direction * 0.001;
    g_cursors_dirty = 1;
}

void adc_nudge_volt(int which, int direction) {
    double *v = which ? &g_v2 : &g_v1;
    *v += direction * 0.01;
}

void adc_note_graph_cursor(double a_sec, double b_sec) {
    g_t1_ms = (a_sec - g_view_x0) * 1000.0;
    g_t2_ms = (b_sec - g_view_x0) * 1000.0;
    g_cursors_dirty = 1;
}

void adc_note_x_range(double xmin, double xmax) {
    if (!(xmax > xmin) || !isfinite(xmin) || !isfinite(xmax)) return;
    if (fabs(xmin - g_view_x0) < 1e-9 && fabs(xmax - g_view_x1) < 1e-9) return;
    g_view_x0 = xmin;
    g_view_x1 = xmax;
    g_follow = 0;
    mark_view();
}

void adc_note_y_range(double ymin, double ymax) {
    if (!(ymax > ymin) || !isfinite(ymin) || !isfinite(ymax)) return;
    g_y_lo = ymin;
    g_y_hi = ymax;
    g_y_override = 1;
    g_zoom = 1;
}

void adc_open(void) {
    struct sockaddr_in local;
    BOOL yes = TRUE, no = FALSE;
    DWORD bytes = 0;
    int rcv = 8 * 1024 * 1024;
    DWORD timeout = 200;
    if (g_udp_on) { set_status("UDP 已经打开"); return; }
    if (!g_ring) g_ring = (RxSlot *)calloc(RING_N, sizeof(RxSlot));
    if (!g_ring) { set_status("UDP 打开失败"); return; }
    g_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_sock == INVALID_SOCKET) { set_status("UDP 打开失败"); return; }
    setsockopt(g_sock, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof yes);
    WSAIoctl(g_sock, SIO_UDP_CONNRESET, &no, sizeof no, 0, 0, &bytes, 0, 0);
    setsockopt(g_sock, SOL_SOCKET, SO_RCVBUF, (const char *)&rcv, sizeof rcv);
    setsockopt(g_sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout);
    memset(&local, 0, sizeof local);
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons((unsigned short)g_port);
    if (bind(g_sock, (struct sockaddr *)&local, sizeof local) != 0) {
        closesocket(g_sock);
        g_sock = INVALID_SOCKET;
        set_status("UDP 打开失败");
        return;
    }
    g_stop = 0;
    g_rr = g_rw = 0;
    g_thread = CreateThread(0, 0, rx_thread, 0, 0, 0);
    if (!g_thread) {
        closesocket(g_sock);
        g_sock = INVALID_SOCKET;
        set_status("UDP 打开失败");
        return;
    }
    g_udp_on = 1;
    refresh_fpga();
    set_status("UDP 已打开。请确认本机地址是 192.168.1.102。");
    snprintf(g_link, sizeof g_link, "已绑定 0.0.0.0:%d，发往 %s:%d", g_port, g_ip, g_port);
}

void adc_close(void) {
    if (!g_udp_on && g_sock == INVALID_SOCKET) {
        if (g_status[0] == 0 || strcmp(g_status, "就绪。请先打开 UDP。") == 0) set_status("UDP 未打开");
        else set_status("UDP 未打开");
        return;
    }
    g_stop = 1;
    g_capturing = 0;
    g_start_chain = 0;
    g_phase = PH_IDLE;
    if (g_sock != INVALID_SOCKET) { closesocket(g_sock); g_sock = INVALID_SOCKET; }
    if (g_thread) { WaitForSingleObject(g_thread, 2000); CloseHandle(g_thread); g_thread = 0; }
    g_udp_on = 0;
    set_status("UDP 已关闭");
    snprintf(g_link, sizeof g_link, "UDP 未打开");
    snprintf(g_cap, sizeof g_cap, "未采集");
}

void adc_request_start(void) {
    if (!g_udp_on) { set_status("请先打开 UDP"); return; }
    if (!alloc_storage(k_seconds[g_cap_index] * 1000000u)) { set_status("内存不足，无法开始采集"); return; }
    g_rx = g_valid = g_bad = g_lost = g_dup = g_drop = 0;
    g_complete = 0;
    g_sim_pending = 0;
    g_start_chain = 1;
    g_graph_dirty = 1;
    set_status("正在发送停止、时长和开始命令");
    snprintf(g_cap, sizeof g_cap, "准备采集 %u 秒", k_seconds[g_cap_index]);
    begin_phase(PH_STOP);
}

void adc_request_stop(void) {
    if (!g_udp_on) { set_status("请先打开 UDP"); return; }
    if (g_phase == PH_STOP && g_start_chain) { g_start_chain = 0; set_status("已取消开始"); return; }
    if (!g_capturing && g_phase == PH_IDLE) { set_status("采集未开始"); return; }
    g_capturing = 0;
    g_start_chain = 0;
    set_status("正在停止");
    begin_phase(PH_STOP);
}

void adc_clear(void) {
    int cap = g_cap_index;
    free_storage();
    g_rx = g_valid = g_bad = g_lost = g_dup = g_drop = 0;
    g_display_count = 0;
    g_disp_min = g_disp_max = 0;
    g_complete = 0;
    g_parser_ok = 0;
    g_sim_pending = 0;
    g_target = k_seconds[cap] * 1000000u;
    g_graph_dirty = 1;
    set_status("已清空波形和统计");
    snprintf(g_cap, sizeof g_cap, "未采集");
    snprintf(g_file, sizeof g_file, "");
}

void adc_toggle_pause(void) {
    g_paused = !g_paused;
    if (g_paused) set_status("显示已暂停，后台仍在接收和保存");
    else {
        set_status("显示已恢复");
        g_graph_dirty = 1;
        g_view_pending = 0;
    }
}

void adc_zoom(double factor) {
    g_zoom *= factor;
    mark_view();
}

void adc_reset_view(void) {
    g_follow = 1;
    g_zoom = 1;
    g_y_override = 0;
    mark_view();
}

void adc_selftest(void) {
    static const int32_t codes[4] = {0x40000000, (int32_t)0xC0000000, 0, 0x20000000};
    int i;
    g_endian_mode = 0;
    if (!parser_probe() || !alloc_storage(4)) {
        g_parser_ok = 0;
        set_status("自检失败");
        return;
    }
    for (i = 0; i < 4; i++) put_sample((uint32_t)i, codes[i]);
    seen_set(0);
    g_unique = 1;
    g_sample_count = 4;
    g_sample_hi = 4;
    g_valid = 1;
    g_parser_ok = 1;
    g_complete = 1;
    g_capturing = 0;
    g_sim_pending = 0;
    g_graph_dirty = 1;
    set_status("自检完成：电压换算与分包解析通过");
    snprintf(g_cap, sizeof g_cap, "自检");
}

void adc_simulate_1s(void) {
    int32_t lut[1000];
    uint32_t i, p;
    for (i = 0; i < 1000; i++) {
        if (i == 250) lut[i] = 1310720000;
        else if (i == 750) lut[i] = -1310720000;
        else lut[i] = (int32_t)llround(sin(2.0 * acos(-1.0) * (double)i / 1000.0) * 1310720000.0);
    }
    if (!alloc_storage(1000000u)) { set_status("内存不足，无法生成演示波形"); return; }
    for (i = 0; i < 1000000u; i++) put_sample(i, lut[i % 1000]);
    for (p = 0; p < g_packet_count; p++) seen_set(p);
    g_unique = g_packet_count;
    g_sample_count = 1000000u;
    g_sample_hi = 1000000u;
    g_target = 1000000u;
    g_win_index = 18;
    g_push_window = 1;
    g_follow = 1;
    g_complete = 1;
    g_capturing = 0;
    g_sim_pending = 1;
    g_graph_dirty = 1;
    set_status("正在绘制 1000000 点");
    snprintf(g_cap, sizeof g_cap, "演示 1 秒 1 kHz");
}

void adc_set_csv_path(const char *path) { if (path) to_wide(path, g_csv_path, 1024); }
void adc_set_png_path(const char *path) { if (path) to_wide(path, g_png_path, 1024); }

void adc_save_tick(void) {
    uint32_t scanned = 0, wrote = 0;
    if (!g_csv_on || !g_csv) return;
    while (g_csv_pos < g_sample_cap && scanned < 200000u && wrote < CSV_ROWS) {
        int32_t code = 0;
        scanned++;
        if (get_sample(g_csv_pos, &code)) {
            if (fprintf(g_csv, "%u,%.6f,%d,%.9f\r\n", g_csv_pos, (double)g_csv_pos / 1e6, code, code_to_v(code)) < 0) {
                fclose(g_csv); g_csv = 0; g_csv_on = 0;
                set_status("CSV 无法写入");
                snprintf(g_file, sizeof g_file, "CSV 无法写入");
                return;
            }
            g_csv_rows++;
            wrote++;
        }
        g_csv_pos++;
    }
    if (g_csv_pos >= g_sample_cap) {
        if (fflush(g_csv) != 0 || ferror(g_csv)) {
            fclose(g_csv); g_csv = 0; g_csv_on = 0;
            set_status("CSV 无法写入");
            return;
        }
        fclose(g_csv); g_csv = 0; g_csv_on = 0;
        snprintf(g_status, sizeof g_status, "CSV 已保存，共 %u 行", g_csv_rows);
        snprintf(g_file, sizeof g_file, "CSV 已保存，共 %u 行", g_csv_rows);
    }
}

void adc_begin_csv(void) {
    wchar_t path[1024];
    if (g_csv) { fclose(g_csv); g_csv = 0; g_csv_on = 0; }
    if (!g_csv_path[0]) { set_status("请先选择保存路径"); return; }
    wcscpy(path, g_csv_path);
    if (!ensure_parent(path)) { set_status("CSV 目录无法创建"); snprintf(g_file, sizeof g_file, "CSV 目录无法创建"); return; }
    g_csv = _wfopen(g_csv_path, L"wb");
    if (!g_csv) { set_status("CSV 无法写入"); snprintf(g_file, sizeof g_file, "CSV 无法写入"); return; }
    if (fwrite("\xEF\xBB\xBF", 1, 3, g_csv) != 3 ||
        fprintf(g_csv, "采样序号,时间(秒),ADC原始码,电压(伏)\r\n") < 0) {
        fclose(g_csv); g_csv = 0;
        set_status("CSV 无法写入");
        return;
    }
    g_csv_pos = 0;
    g_csv_rows = 0;
    g_csv_on = 1;
    set_status("正在保存 CSV");
    adc_save_tick();
}

typedef struct GpStartup { unsigned int ver; void *cb; int bg; int ext; } GpStartup;
typedef struct MyGuid { uint32_t a; uint16_t b, c; uint8_t d[8]; } MyGuid;
typedef struct RectF { float x, y, w, h; } RectF;

__declspec(dllimport) int __stdcall GdiplusStartup(ULONG_PTR *, const GpStartup *, void *);
__declspec(dllimport) void __stdcall GdiplusShutdown(ULONG_PTR);
__declspec(dllimport) int __stdcall GdipCreateBitmapFromScan0(int, int, int, int, unsigned char *, void **);
__declspec(dllimport) int __stdcall GdipGetImageGraphicsContext(void *, void **);
__declspec(dllimport) int __stdcall GdipDeleteGraphics(void *);
__declspec(dllimport) int __stdcall GdipDisposeImage(void *);
__declspec(dllimport) int __stdcall GdipCreatePen1(unsigned int, float, int, void **);
__declspec(dllimport) int __stdcall GdipDeletePen(void *);
__declspec(dllimport) int __stdcall GdipCreateSolidFill(unsigned int, void **);
__declspec(dllimport) int __stdcall GdipDeleteBrush(void *);
__declspec(dllimport) int __stdcall GdipFillRectangleI(void *, void *, int, int, int, int);
__declspec(dllimport) int __stdcall GdipDrawLineI(void *, void *, int, int, int, int);
__declspec(dllimport) int __stdcall GdipDrawRectangleI(void *, void *, int, int, int, int);
__declspec(dllimport) int __stdcall GdipSaveImageToFile(void *, const wchar_t *, const MyGuid *, const void *);
__declspec(dllimport) int __stdcall GdipCreateFontFamilyFromName(const wchar_t *, void *, void **);
__declspec(dllimport) int __stdcall GdipDeleteFontFamily(void *);
__declspec(dllimport) int __stdcall GdipCreateFont(void *, float, int, int, void **);
__declspec(dllimport) int __stdcall GdipDeleteFont(void *);
__declspec(dllimport) int __stdcall GdipDrawString(void *, const wchar_t *, int, void *, const RectF *, void *, void *);

static int mapx(double x, double xmin, double xmax, int left, int width) {
    double t = (x - xmin) / (xmax - xmin);
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return left + (int)(t * (width - 1));
}

static int mapy(double v, double ymin, double ymax, int top, int height) {
    double t = (ymax - v) / (ymax - ymin);
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return top + (int)(t * (height - 1));
}

void adc_save_png(void) {
    static const MyGuid png = {0x557cf406u, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    GpStartup in;
    ULONG_PTR token = 0;
    void *bmp = 0, *g = 0, *pen = 0, *fill = 0, *family = 0, *font = 0;
    wchar_t path[1024];
    wchar_t text[256];
    RectF box;
    const int W = 1200, H = 680, L = 70, T = 48, PW = 1080, PH = 540;
    double xmin, xmax, ymin, ymax;
    uint32_t vis0, vis1, span, col;
    int rc, x0, x1, y0, y1;
    if (!g_png_path[0]) { set_status("请先选择保存路径"); return; }
    wcscpy(path, g_png_path);
    if (!ensure_parent(path)) { set_status("PNG 目录无法创建"); snprintf(g_file, sizeof g_file, "PNG 目录无法创建"); return; }
    memset(&in, 0, sizeof in);
    in.ver = 1;
    if (GdiplusStartup(&token, &in, 0) != 0) { set_status("PNG 编码器不可用"); return; }
    rc = GdipCreateBitmapFromScan0(W, H, 0, 0x26200A, 0, &bmp);
    if (rc || !bmp) { GdiplusShutdown(token); set_status("PNG 编码器不可用"); return; }
    GdipGetImageGraphicsContext(bmp, &g);
    GdipCreateSolidFill(0xFFFFFFFFu, &fill);
    if (g && fill) GdipFillRectangleI(g, fill, 0, 0, W, H);
    xmin = g_view_x0;
    xmax = g_view_x1;
    if (!(xmax > xmin)) { xmin = 0; xmax = k_win_us[g_win_index] / 1e6; }
    y_limits(g_disp_min, g_disp_max, &ymin, &ymax);
    GdipCreatePen1(0xFFCBD5E1u, 1, 2, &pen);
    if (g && pen) GdipDrawRectangleI(g, pen, L, T, PW, PH);
    if (g_sample_hi) {
        vis0 = (uint32_t)(xmin <= 0 ? 0 : xmin * 1e6);
        vis1 = (uint32_t)ceil(xmax * 1e6);
        if (vis1 > g_sample_hi) vis1 = g_sample_hi;
        if (vis1 > vis0) {
            void *blue = 0;
            span = vis1 - vis0;
            GdipCreatePen1(0xFF2563EBu, 1, 2, &blue);
            for (col = 0; col < 800u && blue; col++) {
                uint32_t a = vis0 + (uint32_t)(((uint64_t)span * col) / 800u);
                uint32_t b = vis0 + (uint32_t)(((uint64_t)span * (col + 1u)) / 800u);
                uint32_t k, step;
                int have = 0;
                double lo = 0, hi = 0;
                if (b <= a) b = a + 1;
                step = (b - a) > 64u ? (b - a) / 64u : 1u;
                for (k = a; k < b && k < g_sample_cap; k += step) {
                    int32_t code = 0;
                    double v;
                    if (!get_sample(k, &code)) continue;
                    v = code_to_v(code);
                    if (!have || v < lo) lo = v;
                    if (!have || v > hi) hi = v;
                    have = 1;
                }
                if (!have) continue;
                x0 = mapx(xmin + (xmax - xmin) * ((double)col / 800.0), xmin, xmax, L, PW);
                y0 = mapy(hi, ymin, ymax, T, PH);
                y1 = mapy(lo, ymin, ymax, T, PH);
                if (y1 == y0) y1 = y0 + 1;
                GdipDrawLineI(g, blue, x0, y0, x0, y1);
            }
            if (blue) GdipDeletePen(blue);
        }
    }
    if (pen) { GdipDeletePen(pen); pen = 0; }
    GdipCreatePen1(0xFFEF4444u, 1, 2, &pen);
    x0 = mapx(g_view_x0 + g_t1_ms / 1000.0, xmin, xmax, L, PW);
    if (g && pen) GdipDrawLineI(g, pen, x0, T, x0, T + PH);
    if (pen) GdipDeletePen(pen);
    GdipCreatePen1(0xFF06B6D4u, 1, 2, &pen);
    x1 = mapx(g_view_x0 + g_t2_ms / 1000.0, xmin, xmax, L, PW);
    if (g && pen) GdipDrawLineI(g, pen, x1, T, x1, T + PH);
    if (pen) GdipDeletePen(pen);
    GdipCreatePen1(0xFF16A34Au, 1, 2, &pen);
    y0 = mapy(g_v1, ymin, ymax, T, PH);
    if (g && pen) GdipDrawLineI(g, pen, L, y0, L + PW, y0);
    if (pen) GdipDeletePen(pen);
    GdipCreatePen1(0xFFF97316u, 1, 2, &pen);
    y1 = mapy(g_v2, ymin, ymax, T, PH);
    if (g && pen) GdipDrawLineI(g, pen, L, y1, L + PW, y1);
    if (g && GdipCreateFontFamilyFromName(L"Microsoft YaHei", 0, &family) == 0 &&
        GdipCreateFont(family, 16, 0, 2, &font) == 0) {
        void *brush = 0;
        double dt = fabs(g_t2_ms - g_t1_ms) / 1000.0;
        GdipCreateSolidFill(0xFF0F172Au, &brush);
        _snwprintf(text, 255, L"dT=%.6f s   f=%.3f Hz   dV=%.4f V   points=%u",
                  dt, dt > 1e-12 ? 1.0 / dt : 0, g_v2 - g_v1, g_display_count);
        text[255] = 0;
        box.x = 70; box.y = 8; box.w = 1000; box.h = 32;
        if (brush) GdipDrawString(g, text, -1, font, &box, 0, brush);
        if (brush) GdipDeleteBrush(brush);
    }
    rc = GdipSaveImageToFile(bmp, g_png_path, &png, 0);
    if (font) GdipDeleteFont(font);
    if (family) GdipDeleteFontFamily(family);
    if (pen) GdipDeletePen(pen);
    if (fill) GdipDeleteBrush(fill);
    if (g) GdipDeleteGraphics(g);
    if (bmp) GdipDisposeImage(bmp);
    GdiplusShutdown(token);
    if (rc) { set_status("PNG 编码器不可用"); snprintf(g_file, sizeof g_file, "PNG 编码器不可用"); return; }
    set_status("PNG 已保存");
    snprintf(g_file, sizeof g_file, "PNG 已保存");
}

int adc_take_graph(AdcGraph *o) {
    if (!g_graph_dirty) return 0;
    build_graph(o);
    g_graph_dirty = 0;
    return 1;
}
