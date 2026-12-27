#ifndef ADC_CORE_H
#define ADC_CORE_H
#include <stdint.h>

#define ADC_PLOT_MAX 1048576u

typedef struct AdcSnap {
    double rx_packets, valid_packets, bad_packets, lost_packets;
    double dup_packets, drop_packets, sample_count, target_count;
    double display_count, disp_min, disp_max;
    double delta_t, freq_hz, delta_v, v_at_t1, v_at_t2;
    double t1_ms, t2_ms, v1, v2;
    int udp_on, capturing, complete, paused, parser_ok;
    int cursors_dirty, graph_dirty, push_window;
    int win_index;
    char status[384], link[192], cap[384], file[384], axis[384], endian[32];
} AdcSnap;

typedef struct AdcGraph {
    int show;
    uint32_t count;
    double x0, dx, x_min, x_max, y_min, y_max;
    const double *y;
} AdcGraph;

void adc_init(void);
void adc_shutdown(void);
void adc_snap(AdcSnap *out);
void adc_pump(void);
void adc_save_tick(void);
void adc_cmd_tick(void);
int adc_cmd_active(void);
int adc_pump_needed(void);
uint32_t adc_cmd_next_wait(void);

int adc_set_ip(const char *ip);
const char *adc_ip(void);
int adc_set_port(double port);
double adc_port(void);
void adc_set_endian(int index);
void adc_set_capture_index(int index);
void adc_set_window_index(int index);
void adc_set_vrange_index(int index);
void adc_set_time_cursor(int which, double ms);
void adc_set_volt_cursor(int which, double volts);
void adc_nudge_time(int which, int direction);
void adc_nudge_volt(int which, int direction);
void adc_note_graph_cursor(double a_sec, double b_sec);
void adc_note_x_range(double xmin, double xmax);
void adc_note_y_range(double ymin, double ymax);

void adc_open(void);
void adc_close(void);
void adc_request_start(void);
void adc_request_stop(void);
void adc_clear(void);
void adc_toggle_pause(void);
void adc_zoom(double factor);
void adc_reset_view(void);
void adc_selftest(void);
void adc_simulate_1s(void);

void adc_set_csv_path(const char *path);
void adc_set_png_path(const char *path);
void adc_begin_csv(void);
void adc_save_png(void);

int adc_take_graph(AdcGraph *out);
void adc_note_graph_sent(void);
void adc_note_graph_failed(void);
const char *adc_status_text(void);
#endif
