#include <math.h>
#include <stdio.h>
#include "lv_cdsl_api.h"
#include "promosxy.generated.h"
#include "receiver.h"

static ScanFrame scan;
enum { VIEW_POINTS = 768 };
static double xy[3 * VIEW_POINTS], trace[2 * VIEW_POINTS], time_axis[VIEW_POINTS], x_axis[VIEW_POINTS];
static uint32_t trace_ids[3], offset;
static char status_line[140], captions[3][24];

static void update_labels(void) {
    for (unsigned row = 0; row < 3; ++row) {
        snprintf(captions[row], sizeof(captions[row]), "CH %u%s",
                 (unsigned)offset + row + 1, offset + row < scan.channels ? "" : "  —");
    }
    promosxy_ui.captionA.text = captions[0];
    promosxy_ui.captionB.text = captions[1];
    promosxy_ui.captionC.text = captions[2];
}

static void paint(LV_Context *ctx) {
    uint32_t n = scan.points < VIEW_POINTS ? scan.points : VIEW_POINTS;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t source = i * (scan.points-1) / (n-1);
        time_axis[i] = source * (scan.interval_us / 1000000.0);
        x_axis[i] = scan.x[source];
    }
    for (uint32_t row = 0; row < 3; ++row) {
        uint32_t channel = offset + row;
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t source = i * (scan.points-1) / (n-1);
            double y = channel < scan.channels ? scan.y[channel][source] : NAN;
            xy[row*n+i] = y;
            trace[i] = x_axis[i];
            trace[n+i] = y;
        }
        lv_graph_replace_xy(ctx, trace_ids[row], 2, n, time_axis, trace);
    }
    lv_graph_replace_xy(ctx, lv_id(promosxy_ui.xy), 3, n, x_axis, xy);
    snprintf(status_line, sizeof(status_line), "模拟数据 | %u 路 | %u 点/路 | 帧 %u",
             (unsigned)scan.channels, (unsigned)scan.points, (unsigned)scan.sequence);
    promosxy_ui.status.text = status_line;
}

static void on_auto(LV_Context *ctx, const LV_BoolEvent *event) {
    if (!event->value) return;
    uint32_t main = lv_id(promosxy_ui.xy);
    for (uint32_t axis = 0; axis < 2; ++axis) {
        lv_graph_set_range(ctx, main, axis, 1, -1, 1);
        for (unsigned row = 0; row < 3; ++row)
            lv_graph_set_range(ctx, trace_ids[row], axis, 1, -1, 1);
    }
    promosxy_ui.autoScale.value = 0;
}

static void on_toggle(LV_Context *ctx, const LV_BoolEvent *event) {
    (void)ctx;
    promosxy_ui.captionA.visible = event->value;
    promosxy_ui.captionB.visible = event->value;
    promosxy_ui.captionC.visible = event->value;
    promosxy_ui.traceA.visible = event->value;
    promosxy_ui.traceB.visible = event->value;
    promosxy_ui.traceC.visible = event->value;
}

static void on_page(LV_Context *ctx, const LV_IndexEvent *event) {
    offset = (uint32_t)event->value * 3;
    update_labels();
    if (scan.points) paint(ctx);
}

static void on_frame(LV_Context *ctx, const LV_TimerEvent *event) {
    (void)event;
    if (receiver_poll(&scan)) {
        paint(ctx);
        update_labels();
    }
    lv_timer_arm(ctx, 1, 150);
}

void app_init(LV_Context *ctx) {
    trace_ids[0] = lv_id(promosxy_ui.traceA);
    trace_ids[1] = lv_id(promosxy_ui.traceB);
    trace_ids[2] = lv_id(promosxy_ui.traceC);
    if (!receiver_start()) {
        promosxy_ui.status.text = "Winsock 初始化失败";
        return;
    }
    lv_timer_arm(ctx, 1, 150);
}

void app_shutdown(LV_Context *ctx) {
    lv_timer_cancel(ctx, 1);
    receiver_stop();
}

void dsl_main(void) {
    register_signal_handler(promosxy_ui.autoScale.value_changed, on_auto);
    register_signal_handler(promosxy_ui.sideToggle.value_changed, on_toggle);
    register_signal_handler(promosxy_ui.channelPage.value_changed, on_page);
    register_timer_handler(1, on_frame);
}
