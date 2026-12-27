#include "lv_cdsl_api.h"
#include "sqdwave.generated.h"
#include "wave_core.h"

static WaveSnap shown;
static uint32_t gids[3];
static int pump_on;
static WaveGraph pending;
static int pending_mask;

static int text_diff(const char *a, const char *b) {
    if (!a || !b) return 1;
    while (*a && *a == *b) { a++; b++; }
    return *a != *b;
}

static void push_axes(LV_Context *ctx, const WaveGraph *graph) {
    int i;
    for (i = 0; i < 3; i++) {
        lv_graph_set_range(ctx, gids[i], 0, 0, graph->xmin, graph->xmax);
        lv_graph_set_range(ctx, gids[i], 1, 0, graph->ymin[i], graph->ymax[i]);
    }
}

static void publish(LV_Context *ctx) {
    WaveSnap snap;
    WaveGraph graph;
    int32_t code;
    wave_snap(&snap);
    if (shown.valid_packets != snap.valid_packets) sqdwave_ui.validPackets.value = snap.valid_packets;
    if (shown.lost_packets != snap.lost_packets) sqdwave_ui.lostPackets.value = snap.lost_packets;
    if (shown.bad_packets != snap.bad_packets) sqdwave_ui.badPackets.value = snap.bad_packets;
    if (shown.dup_packets != snap.dup_packets) sqdwave_ui.dupPackets.value = snap.dup_packets;
    if (shown.reorder_packets != snap.reorder_packets) sqdwave_ui.reorderPackets.value = snap.reorder_packets;
    if (shown.host_drops != snap.host_drops) sqdwave_ui.hostDrops.value = snap.host_drops;
    if (shown.sample_count != snap.sample_count) sqdwave_ui.sampleCount.value = snap.sample_count;
    if (shown.target_count != snap.target_count) sqdwave_ui.targetCount.value = snap.target_count;
    if (shown.progress != snap.progress) sqdwave_ui.progress.value = snap.progress;
    if (shown.parser_ok != snap.parser_ok) sqdwave_ui.parserOk.value = snap.parser_ok;
    if (shown.adc_pp != snap.adc_pp) sqdwave_ui.adcPp.value = snap.adc_pp;
    if (shown.adc_rms != snap.adc_rms) sqdwave_ui.adcRms.value = snap.adc_rms;
    if (shown.adc_vpp != snap.adc_vpp) sqdwave_ui.adcVpp.value = snap.adc_vpp;
    if (shown.demod_pp != snap.demod_pp) sqdwave_ui.demodPp.value = snap.demod_pp;
    if (shown.demod_rms != snap.demod_rms) sqdwave_ui.demodRms.value = snap.demod_rms;
    if (shown.integral_pp != snap.integral_pp) sqdwave_ui.integralPp.value = snap.integral_pp;
    if (shown.integral_rms != snap.integral_rms) sqdwave_ui.integralRms.value = snap.integral_rms;
    if (shown.udp_on != snap.udp_on) sqdwave_ui.udpOn.value = snap.udp_on ? 1 : 0;
    if (shown.running != snap.running) sqdwave_ui.running.value = snap.running ? 1 : 0;
    if (shown.complete != snap.complete) sqdwave_ui.complete.value = snap.complete ? 1 : 0;
    if (shown.discontinuous != snap.discontinuous) sqdwave_ui.discontinuous.value = snap.discontinuous ? 1 : 0;
    if (text_diff(shown.status, snap.status)) sqdwave_ui.status.text = snap.status;
    if (text_diff(shown.flags, snap.flags)) sqdwave_ui.flagText.text = snap.flags;
    if (text_diff(shown.cursor, snap.cursor)) sqdwave_ui.cursorText.text = snap.cursor;
    if (text_diff(shown.freq, snap.freq)) sqdwave_ui.freqText.text = snap.freq;
    if (text_diff(shown.adc_stats, snap.adc_stats)) sqdwave_ui.adcStats.text = snap.adc_stats;
    if (text_diff(shown.demod_stats, snap.demod_stats)) sqdwave_ui.demodStats.text = snap.demod_stats;
    if (text_diff(shown.integral_stats, snap.integral_stats)) sqdwave_ui.integralStats.text = snap.integral_stats;
    if (text_diff(shown.local_ip, snap.local_ip)) sqdwave_ui.localIp.text = snap.local_ip;
    if (text_diff(shown.fpga_ip, snap.fpga_ip)) sqdwave_ui.fpgaIp.text = snap.fpga_ip;
    shown = snap;
    if (snap.push_cursor) {
        int i;
        for (i = 0; i < 3; i++) {
            lv_graph_set_cursor(ctx, gids[i], 0, snap.cursor_a);
            lv_graph_set_cursor(ctx, gids[i], 1, snap.cursor_b);
        }
    }
    if (wave_take_graph(&graph)) {
        if (!graph.show) {
            int i;
            pending_mask = 0;
            for (i = 0; i < 3; i++) lv_graph_clear(ctx, gids[i]);
            push_axes(ctx, &graph);
            return;
        }
        pending = graph;
        pending_mask = 7;
    } else if (!pending_mask) {
        return;
    }
    for (code = 0; code < 3; code++) {
        int32_t rc;
        if (!(pending_mask & (1 << code))) continue;
        rc = lv_graph_replace_time(ctx, gids[code], pending.x0, pending.dx, 1, pending.bins, pending.plots[code]);
        if (rc == 0) pending_mask &= ~(1 << code);
        else if (rc == -5) break;
        else {
            pending_mask &= ~(1 << code);
            sqdwave_ui.status.text = "绘图更新失败";
        }
    }
    if (!pending_mask) push_axes(ctx, &pending);
}

static void arm_pump(LV_Context *ctx) {
    int32_t code;
    if (pump_on) return;
    code = lv_timer_arm(ctx, 1, 50);
    if (code) lv_app_fail(ctx, code);
    else pump_on = 1;
}

static void on_pump(LV_Context *ctx, const LV_TimerEvent *event) {
    int32_t code;
    (void)event;
    wave_pump();
    publish(ctx);
    code = lv_timer_arm(ctx, 1, 50);
    if (code) lv_app_fail(ctx, code);
}

static int which_graph(uint32_t id) {
    int i;
    for (i = 0; i < 3; i++) if (gids[i] == id) return i;
    return -1;
}

static void on_graph(LV_Context *ctx, const LV_GraphEvent *event) {
    int src = which_graph(event->ui_id);
    int i;
    wave_on_graph(src, event->changes, event->cursor_a, event->cursor_b,
                  event->x_min, event->x_max, event->y_min, event->y_max);
    for (i = 0; i < 3; i++) {
        if (i == src) continue;
        if (event->changes & 1u) lv_graph_set_cursor(ctx, gids[i], 0, event->cursor_a);
        if (event->changes & 2u) lv_graph_set_cursor(ctx, gids[i], 1, event->cursor_b);
    }
    /* X range is applied in publish together with the new samples, so one
       channel cannot keep an older, narrower curve on a wider axis. */
    publish(ctx);
}

static void on_local_ip(LV_Context *ctx, const LV_TextEvent *event) {
    if (!wave_set_local_ip(event->value)) sqdwave_ui.localIp.text = wave_local_ip();
    publish(ctx);
}

static void on_fpga_ip(LV_Context *ctx, const LV_TextEvent *event) {
    if (!wave_set_fpga_ip(event->value)) sqdwave_ui.fpgaIp.text = wave_fpga_ip();
    publish(ctx);
}

static void on_port(LV_Context *ctx, const LV_NumberEvent *event) {
    if (!wave_set_port(event->value)) sqdwave_ui.udpPort.value = wave_port();
    publish(ctx);
}

static void on_cap(LV_Context *ctx, const LV_IndexEvent *event) {
    if (!wave_set_cap_index((int)event->value)) sqdwave_ui.capDur.currentIndex = (uint32_t)wave_cap_index();
    publish(ctx);
}

static void on_win(LV_Context *ctx, const LV_IndexEvent *event) {
    wave_set_win_index((int)event->value);
    publish(ctx);
}

static void on_delay(LV_Context *ctx, const LV_IndexEvent *event) {
    wave_set_delay_index((int)event->value);
    publish(ctx);
}

static void on_start_rt(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    sqdwave_ui.startRt.value = 0;
    wave_start_realtime();
    publish(ctx);
}

static void on_start_cap(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    sqdwave_ui.startCap.value = 0;
    wave_start_capture();
    publish(ctx);
}

static void on_stop(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    sqdwave_ui.stopBtn.value = 0;
    wave_stop();
    publish(ctx);
}

static void on_full(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    sqdwave_ui.fullView.value = 0;
    wave_restore_view();
    publish(ctx);
}

static void on_self(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    sqdwave_ui.selfTest.value = 0;
    wave_selftest();
    publish(ctx);
}

static void on_sim(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    sqdwave_ui.sim1s.value = 0;
    wave_simulate_1s();
    publish(ctx);
}

static void on_csv_path(LV_Context *ctx, const LV_TextEvent *event) {
    wave_set_csv_path(event->value);
    publish(ctx);
}

static void on_npz_path(LV_Context *ctx, const LV_TextEvent *event) {
    wave_set_npz_path(event->value);
    publish(ctx);
}

static void on_save_csv(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    sqdwave_ui.saveCsv.value = 0;
    wave_save_csv();
    publish(ctx);
}

static void on_save_npz(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    sqdwave_ui.saveNpz.value = 0;
    wave_save_npz();
    publish(ctx);
}

void app_init(LV_Context *ctx) {
    int i;
    wave_init();
    gids[0] = lv_id(sqdwave_ui.adc);
    gids[1] = lv_id(sqdwave_ui.demod);
    gids[2] = lv_id(sqdwave_ui.integral);
    for (i = 0; i < 3; i++) {
        lv_graph_set_range(ctx, gids[i], 0, 0, -0.01, 0);
        lv_graph_set_range(ctx, gids[i], 1, 0, -1, 1);
        lv_graph_set_cursor(ctx, gids[i], 0, -0.001);
        lv_graph_set_cursor(ctx, gids[i], 1, 0);
    }
    for (i = 0; i < 3; i++) lv_graph_on_change(ctx, gids[i], on_graph);
    publish(ctx);
    arm_pump(ctx);
}

void app_shutdown(LV_Context *ctx) {
    int i;
    lv_timer_cancel(ctx, 1);
    pump_on = 0;
    for (i = 0; i < 3; i++) lv_graph_on_change(ctx, gids[i], 0);
    wave_shutdown();
}

void dsl_main(void) {
    register_signal_handler(sqdwave_ui.localIp.value_changed, on_local_ip);
    register_signal_handler(sqdwave_ui.fpgaIp.value_changed, on_fpga_ip);
    register_signal_handler(sqdwave_ui.udpPort.value_changed, on_port);
    register_signal_handler(sqdwave_ui.capDur.value_changed, on_cap);
    register_signal_handler(sqdwave_ui.dispWin.value_changed, on_win);
    register_signal_handler(sqdwave_ui.delayType.value_changed, on_delay);
    register_signal_handler(sqdwave_ui.startRt.value_changed, on_start_rt);
    register_signal_handler(sqdwave_ui.startCap.value_changed, on_start_cap);
    register_signal_handler(sqdwave_ui.stopBtn.value_changed, on_stop);
    register_signal_handler(sqdwave_ui.fullView.value_changed, on_full);
    register_signal_handler(sqdwave_ui.selfTest.value_changed, on_self);
    register_signal_handler(sqdwave_ui.sim1s.value_changed, on_sim);
    register_signal_handler(sqdwave_ui.csvPath.value_changed, on_csv_path);
    register_signal_handler(sqdwave_ui.npzPath.value_changed, on_npz_path);
    register_signal_handler(sqdwave_ui.saveCsv.value_changed, on_save_csv);
    register_signal_handler(sqdwave_ui.saveNpz.value_changed, on_save_npz);
    register_timer_handler(1, on_pump);
}
