#include <stdio.h>
#include "lv_cdsl_api.h"
#include "ltc2500.generated.h"
#include "adc_core.h"

static AdcSnap shown;
static AdcGraph pending;
static int pending_on;
static int pump_on;
static int cmd_on;
static int in_publish;
static uint32_t gid;

static int text_diff(const char *a, const char *b) {
    if (!a || !b) return 1;
    while (*a && *a == *b) { a++; b++; }
    return *a != *b;
}

static void write_snap(const AdcSnap *s) {
    if (shown.rx_packets != s->rx_packets) ltc2500_ui.rxPackets.value = s->rx_packets;
    if (shown.valid_packets != s->valid_packets) ltc2500_ui.validPackets.value = s->valid_packets;
    if (shown.bad_packets != s->bad_packets) ltc2500_ui.badPackets.value = s->bad_packets;
    if (shown.lost_packets != s->lost_packets) ltc2500_ui.lostPackets.value = s->lost_packets;
    if (shown.dup_packets != s->dup_packets) ltc2500_ui.dupPackets.value = s->dup_packets;
    if (shown.drop_packets != s->drop_packets) ltc2500_ui.dropPackets.value = s->drop_packets;
    if (shown.sample_count != s->sample_count) ltc2500_ui.sampleCount.value = s->sample_count;
    if (shown.target_count != s->target_count) ltc2500_ui.targetCount.value = s->target_count;
    if (shown.display_count != s->display_count) ltc2500_ui.displayCount.value = s->display_count;
    if (shown.disp_min != s->disp_min) ltc2500_ui.dispMin.value = s->disp_min;
    if (shown.disp_max != s->disp_max) ltc2500_ui.dispMax.value = s->disp_max;
    if (shown.delta_t != s->delta_t) ltc2500_ui.deltaT.value = s->delta_t;
    if (shown.freq_hz != s->freq_hz) ltc2500_ui.freqHz.value = s->freq_hz;
    if (shown.delta_v != s->delta_v) ltc2500_ui.deltaV.value = s->delta_v;
    if (shown.v_at_t1 != s->v_at_t1) ltc2500_ui.vAtT1.value = s->v_at_t1;
    if (shown.v_at_t2 != s->v_at_t2) ltc2500_ui.vAtT2.value = s->v_at_t2;
    if (shown.t1_ms != s->t1_ms) ltc2500_ui.t1.value = s->t1_ms;
    if (shown.t2_ms != s->t2_ms) ltc2500_ui.t2.value = s->t2_ms;
    if (shown.v1 != s->v1) ltc2500_ui.v1.value = s->v1;
    if (shown.v2 != s->v2) ltc2500_ui.v2.value = s->v2;
    if (shown.udp_on != s->udp_on) ltc2500_ui.udpOn.value = s->udp_on ? 1 : 0;
    if (shown.capturing != s->capturing) ltc2500_ui.capturing.value = s->capturing ? 1 : 0;
    if (shown.complete != s->complete) ltc2500_ui.complete.value = s->complete ? 1 : 0;
    if (shown.paused != s->paused) ltc2500_ui.paused.value = s->paused ? 1 : 0;
    if ((double)shown.parser_ok != (double)s->parser_ok) ltc2500_ui.parserOk.value = s->parser_ok ? 1 : 0;
    if (text_diff(shown.status, s->status)) ltc2500_ui.status.text = s->status;
    if (text_diff(shown.link, s->link)) ltc2500_ui.linkText.text = s->link;
    if (text_diff(shown.cap, s->cap)) ltc2500_ui.capText.text = s->cap;
    if (text_diff(shown.file, s->file)) ltc2500_ui.fileText.text = s->file;
    if (text_diff(shown.axis, s->axis)) ltc2500_ui.axisNote.text = s->axis;
    if (text_diff(shown.endian, s->endian)) ltc2500_ui.endianText.text = s->endian;
    if (s->push_window) ltc2500_ui.timeWin.currentIndex = (uint32_t)s->win_index;
    shown = *s;
}

static void push_cursors(LV_Context *ctx, const AdcSnap *s, double x0) {
    lv_graph_set_cursor(ctx, gid, 0, x0 + s->t1_ms / 1000.0);
    lv_graph_set_cursor(ctx, gid, 1, x0 + s->t2_ms / 1000.0);
}

static void finish_graph(LV_Context *ctx, const AdcGraph *g) {
    lv_graph_set_range(ctx, gid, 0, 0, g->x_min, g->x_max);
    lv_graph_set_range(ctx, gid, 1, 0, g->y_min, g->y_max);
}

static void publish(LV_Context *ctx) {
    AdcSnap snap;
    AdcGraph graph;
    int32_t rc;
    if (in_publish) return;
    in_publish = 1;
    if (adc_take_graph(&graph)) {
        pending = graph;
        pending_on = 1;
    }
    adc_snap(&snap);
    write_snap(&snap);
    if (snap.cursors_dirty) push_cursors(ctx, &snap, pending_on ? pending.x_min : 0);
    if (!pending_on) { in_publish = 0; return; }
    if (!pending.show) {
        pending_on = 0;
        lv_graph_clear(ctx, gid);
        finish_graph(ctx, &pending);
        in_publish = 0;
        return;
    }
    rc = lv_graph_replace_time(ctx, gid, pending.x0, pending.dx, 1, pending.count, pending.y);
    if (rc == 0) {
        pending_on = 0;
        finish_graph(ctx, &pending);
        push_cursors(ctx, &snap, pending.x_min);
        adc_note_graph_sent();
        if (text_diff(shown.status, adc_status_text())) {
            ltc2500_ui.status.text = adc_status_text();
            snprintf(shown.status, sizeof shown.status, "%s", adc_status_text());
        }
    } else if (rc == -5) {
        in_publish = 0;
        return;
    } else {
        pending_on = 0;
        adc_note_graph_failed();
        ltc2500_ui.status.text = adc_status_text();
        snprintf(shown.status, sizeof shown.status, "%s", adc_status_text());
    }
    in_publish = 0;
}

static void arm_pump(LV_Context *ctx) {
    int32_t code;
    if (pump_on) return;
    code = lv_timer_arm(ctx, 1, 50);
    if (code) lv_app_fail(ctx, code);
    else pump_on = 1;
}

static void kick_cmd(LV_Context *ctx) {
    uint32_t wait;
    int32_t code;
    if (!adc_cmd_active()) {
        if (cmd_on) { lv_timer_cancel(ctx, 2); cmd_on = 0; }
        return;
    }
    wait = adc_cmd_next_wait();
    if (!wait) wait = 1;
    if (cmd_on) lv_timer_cancel(ctx, 2);
    code = lv_timer_arm(ctx, 2, wait);
    if (code) lv_app_fail(ctx, code);
    else cmd_on = 1;
}

static void on_pump(LV_Context *ctx, const LV_TimerEvent *event) {
    int32_t code;
    (void)event;
    pump_on = 0;
    adc_pump();
    publish(ctx);
    code = lv_timer_arm(ctx, 1, 50);
    if (code) lv_app_fail(ctx, code);
    else pump_on = 1;
}

static void on_cmd(LV_Context *ctx, const LV_TimerEvent *event) {
    (void)event;
    cmd_on = 0;
    adc_cmd_tick();
    publish(ctx);
    kick_cmd(ctx);
}

static void on_graph(LV_Context *ctx, const LV_GraphEvent *event) {
    if (event->changes & 3u) adc_note_graph_cursor(event->cursor_a, event->cursor_b);
    if (event->changes & 4u) adc_note_x_range(event->x_min, event->x_max);
    if (event->changes & 8u) adc_note_y_range(event->y_min, event->y_max);
    publish(ctx);
}

static void on_ip(LV_Context *ctx, const LV_TextEvent *event) {
    if (!adc_set_ip(event->value)) ltc2500_ui.fpgaIp.text = adc_ip();
    publish(ctx);
}

static void on_port(LV_Context *ctx, const LV_NumberEvent *event) {
    if (!adc_set_port(event->value)) ltc2500_ui.udpPort.value = adc_port();
    publish(ctx);
}

static void on_endian(LV_Context *ctx, const LV_IndexEvent *event) {
    adc_set_endian((int)event->value);
    publish(ctx);
}

static void on_cap(LV_Context *ctx, const LV_IndexEvent *event) {
    adc_set_capture_index((int)event->value);
    publish(ctx);
}

static void on_win(LV_Context *ctx, const LV_IndexEvent *event) {
    adc_set_window_index((int)event->value);
    publish(ctx);
}

static void on_volt(LV_Context *ctx, const LV_IndexEvent *event) {
    adc_set_vrange_index((int)event->value);
    publish(ctx);
}

static void on_t1(LV_Context *ctx, const LV_NumberEvent *event) {
    adc_set_time_cursor(0, event->value);
    publish(ctx);
}

static void on_t2(LV_Context *ctx, const LV_NumberEvent *event) {
    adc_set_time_cursor(1, event->value);
    publish(ctx);
}

static void on_v1(LV_Context *ctx, const LV_NumberEvent *event) {
    adc_set_volt_cursor(0, event->value);
    publish(ctx);
}

static void on_v2(LV_Context *ctx, const LV_NumberEvent *event) {
    adc_set_volt_cursor(1, event->value);
    publish(ctx);
}

static void button_reset(int id_kind) {
    if (id_kind == 1) ltc2500_ui.openUdp.value = 0;
    else if (id_kind == 2) ltc2500_ui.closeUdp.value = 0;
    else if (id_kind == 3) ltc2500_ui.startCap.value = 0;
    else if (id_kind == 4) ltc2500_ui.stopCap.value = 0;
    else if (id_kind == 5) ltc2500_ui.clearData.value = 0;
    else if (id_kind == 6) ltc2500_ui.selfTest.value = 0;
    else if (id_kind == 7) ltc2500_ui.sim1s.value = 0;
    else if (id_kind == 8) ltc2500_ui.pauseBtn.value = 0;
    else if (id_kind == 9) ltc2500_ui.zoomIn.value = 0;
    else if (id_kind == 10) ltc2500_ui.zoomOut.value = 0;
    else if (id_kind == 11) ltc2500_ui.resetView.value = 0;
    else if (id_kind == 12) ltc2500_ui.saveCsv.value = 0;
    else if (id_kind == 13) ltc2500_ui.savePng.value = 0;
    else if (id_kind == 14) ltc2500_ui.t1Left.value = 0;
    else if (id_kind == 15) ltc2500_ui.t1Right.value = 0;
    else if (id_kind == 16) ltc2500_ui.t2Left.value = 0;
    else if (id_kind == 17) ltc2500_ui.t2Right.value = 0;
    else if (id_kind == 18) ltc2500_ui.v1Down.value = 0;
    else if (id_kind == 19) ltc2500_ui.v1Up.value = 0;
    else if (id_kind == 20) ltc2500_ui.v2Down.value = 0;
    else if (id_kind == 21) ltc2500_ui.v2Up.value = 0;
}

static void on_open(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(1);
    adc_open();
    publish(ctx);
}

static void on_close(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(2);
    adc_close();
    kick_cmd(ctx);
    publish(ctx);
}

static void on_start(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(3);
    adc_request_start();
    kick_cmd(ctx);
    publish(ctx);
}

static void on_stop(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(4);
    adc_request_stop();
    kick_cmd(ctx);
    publish(ctx);
}

static void on_clear(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(5);
    adc_clear();
    publish(ctx);
}

static void on_self(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(6);
    adc_selftest();
    publish(ctx);
}

static void on_sim(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(7);
    adc_simulate_1s();
    publish(ctx);
}

static void on_pause(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(8);
    adc_toggle_pause();
    publish(ctx);
}

static void on_zoom_in(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(9);
    adc_zoom(1.25);
    publish(ctx);
}

static void on_zoom_out(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(10);
    adc_zoom(0.8);
    publish(ctx);
}

static void on_reset(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(11);
    adc_reset_view();
    publish(ctx);
}

static void on_csv_path(LV_Context *ctx, const LV_TextEvent *event) {
    adc_set_csv_path(event->value);
    publish(ctx);
}

static void on_png_path(LV_Context *ctx, const LV_TextEvent *event) {
    adc_set_png_path(event->value);
    publish(ctx);
}

static void on_save_csv(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(12);
    adc_begin_csv();
    publish(ctx);
}

static void on_save_png(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(13);
    adc_save_png();
    publish(ctx);
}

static void on_t1_left(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(14);
    adc_nudge_time(0, -1);
    publish(ctx);
}

static void on_t1_right(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(15);
    adc_nudge_time(0, 1);
    publish(ctx);
}

static void on_t2_left(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(16);
    adc_nudge_time(1, -1);
    publish(ctx);
}

static void on_t2_right(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(17);
    adc_nudge_time(1, 1);
    publish(ctx);
}

static void on_v1_down(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(18);
    adc_nudge_volt(0, -1);
    publish(ctx);
}

static void on_v1_up(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(19);
    adc_nudge_volt(0, 1);
    publish(ctx);
}

static void on_v2_down(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(20);
    adc_nudge_volt(1, -1);
    publish(ctx);
}

static void on_v2_up(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    button_reset(21);
    adc_nudge_volt(1, 1);
    publish(ctx);
}

void app_init(LV_Context *ctx) {
    adc_init();
    gid = lv_id(ltc2500_ui.wave);
    pending.x_min = 0;
    pending.x_max = 0.02;
    pending.y_min = -4.096;
    pending.y_max = 4.096;
    lv_graph_set_range(ctx, gid, 0, 0, 0, 0.02);
    lv_graph_set_range(ctx, gid, 1, 0, -4.096, 4.096);
    lv_graph_set_cursor(ctx, gid, 0, 0);
    lv_graph_set_cursor(ctx, gid, 1, 0.001);
    lv_graph_on_change(ctx, gid, on_graph);
    publish(ctx);
    arm_pump(ctx);
}

void app_shutdown(LV_Context *ctx) {
    lv_timer_cancel(ctx, 1);
    lv_timer_cancel(ctx, 2);
    pump_on = 0;
    cmd_on = 0;
    lv_graph_on_change(ctx, gid, 0);
    adc_shutdown();
}

void dsl_main(void) {
    register_signal_handler(ltc2500_ui.fpgaIp.value_changed, on_ip);
    register_signal_handler(ltc2500_ui.udpPort.value_changed, on_port);
    register_signal_handler(ltc2500_ui.endianMode.value_changed, on_endian);
    register_signal_handler(ltc2500_ui.capTime.value_changed, on_cap);
    register_signal_handler(ltc2500_ui.timeWin.value_changed, on_win);
    register_signal_handler(ltc2500_ui.voltRange.value_changed, on_volt);
    register_signal_handler(ltc2500_ui.t1.value_changed, on_t1);
    register_signal_handler(ltc2500_ui.t2.value_changed, on_t2);
    register_signal_handler(ltc2500_ui.v1.value_changed, on_v1);
    register_signal_handler(ltc2500_ui.v2.value_changed, on_v2);
    register_signal_handler(ltc2500_ui.openUdp.value_changed, on_open);
    register_signal_handler(ltc2500_ui.closeUdp.value_changed, on_close);
    register_signal_handler(ltc2500_ui.startCap.value_changed, on_start);
    register_signal_handler(ltc2500_ui.stopCap.value_changed, on_stop);
    register_signal_handler(ltc2500_ui.clearData.value_changed, on_clear);
    register_signal_handler(ltc2500_ui.selfTest.value_changed, on_self);
    register_signal_handler(ltc2500_ui.sim1s.value_changed, on_sim);
    register_signal_handler(ltc2500_ui.pauseBtn.value_changed, on_pause);
    register_signal_handler(ltc2500_ui.zoomIn.value_changed, on_zoom_in);
    register_signal_handler(ltc2500_ui.zoomOut.value_changed, on_zoom_out);
    register_signal_handler(ltc2500_ui.resetView.value_changed, on_reset);
    register_signal_handler(ltc2500_ui.csvPath.value_changed, on_csv_path);
    register_signal_handler(ltc2500_ui.pngPath.value_changed, on_png_path);
    register_signal_handler(ltc2500_ui.saveCsv.value_changed, on_save_csv);
    register_signal_handler(ltc2500_ui.savePng.value_changed, on_save_png);
    register_signal_handler(ltc2500_ui.t1Left.value_changed, on_t1_left);
    register_signal_handler(ltc2500_ui.t1Right.value_changed, on_t1_right);
    register_signal_handler(ltc2500_ui.t2Left.value_changed, on_t2_left);
    register_signal_handler(ltc2500_ui.t2Right.value_changed, on_t2_right);
    register_signal_handler(ltc2500_ui.v1Down.value_changed, on_v1_down);
    register_signal_handler(ltc2500_ui.v1Up.value_changed, on_v1_up);
    register_signal_handler(ltc2500_ui.v2Down.value_changed, on_v2_down);
    register_signal_handler(ltc2500_ui.v2Up.value_changed, on_v2_up);
    register_timer_handler(1, on_pump);
    register_timer_handler(2, on_cmd);
}
