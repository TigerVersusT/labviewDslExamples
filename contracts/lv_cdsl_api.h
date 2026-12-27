/* Proposed compiler/runtime source API for the integration case.
 * UI ids and register_* are Clang CDSL builtins, not ordinary C macros that
 * silently discard semantics. This header intentionally rejects stock compilers.
 */
#ifndef LV_CDSL_API_H
#define LV_CDSL_API_H
#include <stdbool.h>
#include <stdint.h>
#ifndef __has_feature
#define __has_feature(x) 0
#endif
#if !__has_feature(cdsl_ui)
#error "Requires the implemented Clang CDSL UI extension; use reference/run_checks.py for the ordinary C oracle"
#endif
typedef struct LV_Context LV_Context;
typedef struct { uint64_t event_id; uint32_t value; } LV_BoolEvent;
typedef struct { uint64_t event_id; double value; } LV_NumberEvent;
typedef struct { uint64_t event_id; uint32_t value; } LV_IndexEvent;
/* value is NUL-terminated UTF-8, borrowed for this handler only. */
typedef struct { uint64_t event_id; const char *value; uint32_t byte_length; } LV_TextEvent;
typedef struct { uint32_t timer_id; uint64_t deadline_ns; } LV_TimerEvent;
#define lv_id(object) __builtin_lv_ui_id(object)
#define register_signal_handler(signal,fn) __builtin_lv_register(signal,fn)
#define register_timer_handler(timer,fn) __builtin_lv_register_timer(timer,fn)
#define register_test_signal_handler(name,fn) __builtin_lv_register_test_signal(name,fn)

#ifndef LV_GRAPH_EVENT_DEFINED
#define LV_GRAPH_EVENT_DEFINED
typedef struct {
 uint64_t event_id;
 uint32_t ui_id, changes; /* bit0=A, bit1=B, bit2=X range, bit3=Y range */
 double cursor_a, cursor_b, x_min, x_max, y_min, y_max;
} LV_GraphEvent;
typedef void (*LV_GraphHandler)(LV_Context*,const LV_GraphEvent*);
#endif
/* Call from app_init/worker. NULL unregisters. UI snapshots are coalesced by host. */
int32_t lv_graph_on_change(LV_Context*,uint32_t ui_id,LV_GraphHandler);
int32_t lv_graph_set_cursor(LV_Context*,uint32_t ui_id,uint32_t cursor,double x);
int32_t lv_timer_arm(LV_Context*,uint32_t timer_id,uint32_t delay_ms);
int32_t lv_timer_cancel(LV_Context*,uint32_t timer_id);
int32_t lv_chart_append(LV_Context*,uint32_t ui_id,uint64_t first,uint32_t plots,
                        uint32_t samples,const double *plot_major);
int32_t lv_chart_clear(LV_Context*,uint32_t ui_id);
int32_t lv_graph_replace(LV_Context*,uint32_t ui_id,uint64_t first,uint32_t plots,
                         uint32_t samples,const double *plot_major);
/* Explicit-X graph only (LVQML xMode: "explicit"). X is a shared strictly
 * increasing finite vector; Y is plot-major and may contain NaN gaps.
 * 1..32 plots, 0..min(maxSamples,1048576) points; copies data before returning. */
int32_t lv_graph_replace_xy(LV_Context *, uint32_t id, uint32_t plot_count,
                          uint32_t samples, const double *x, const double *y);
int32_t lv_graph_replace_time(LV_Context*,uint32_t,double,double,uint32_t,uint32_t,const double*);
int32_t lv_graph_set_range(LV_Context*,uint32_t,uint32_t,uint32_t,double,double);
int32_t lv_graph_clear(LV_Context*,uint32_t ui_id);
void lv_app_fail(LV_Context*,int32_t error);
#ifdef __LV_NATIVE_VI__
#include "lv_native_vi_api.h"
#endif
#endif
