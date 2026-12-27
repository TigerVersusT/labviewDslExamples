#ifndef WAVE_CORE_H
#define WAVE_CORE_H
#include <stdint.h>

#define WAVE_BINS 2048

typedef struct WaveSnap {
    double valid_packets;
    double lost_packets;
    double bad_packets;
    double dup_packets;
    double reorder_packets;
    double host_drops;
    double sample_count;
    double target_count;
    double progress;
    double parser_ok;
    double adc_pp, adc_rms, adc_vpp;
    double demod_pp, demod_rms;
    double integral_pp, integral_rms;
    int udp_on;
    int running;
    int complete;
    int discontinuous;
    int graph_dirty;
    int push_cursor;
    double cursor_a, cursor_b;
    char local_ip[64];
    char fpga_ip[64];
    char status[512];
    char flags[256];
    char cursor[320];
    char freq[64];
    char adc_stats[256];
    char demod_stats[256];
    char integral_stats[256];
} WaveSnap;

typedef struct WaveGraph {
    int show;
    uint32_t bins;
    double x0, dx;
    double xmin, xmax;
    double ymin[3], ymax[3];
    const double *plots[3];
} WaveGraph;

void wave_init(void);
void wave_shutdown(void);
void wave_snap(WaveSnap *out);
void wave_pump(void);

int wave_set_local_ip(const char *ip);
int wave_set_fpga_ip(const char *ip);
int wave_set_port(double port);
const char *wave_local_ip(void);
const char *wave_fpga_ip(void);
double wave_port(void);
int wave_cap_index(void);
int wave_win_index(void);

int wave_set_cap_index(int index);
int wave_set_win_index(int index);
void wave_set_delay_index(int index);

void wave_start_realtime(void);
void wave_start_capture(void);
void wave_stop(void);
void wave_restore_view(void);
void wave_selftest(void);
void wave_simulate_1s(void);
void wave_request_graph(void);

void wave_set_csv_path(const char *path);
void wave_set_npz_path(const char *path);
void wave_save_csv(void);
void wave_save_npz(void);

void wave_on_graph(int which, uint32_t changes, double cursor_a, double cursor_b,
                   double xmin, double xmax, double ymin, double ymax);
int wave_take_graph(WaveGraph *out);
#endif
