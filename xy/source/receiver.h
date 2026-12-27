#ifndef PROMO_XY_RECEIVER_H
#define PROMO_XY_RECEIVER_H

#include <stdint.h>

enum { MAX_CHANNELS = 8, MAX_POINTS = 10000 };

typedef struct {
    uint32_t sequence, channels, points, interval_us;
    double x[MAX_POINTS];
    double y[MAX_CHANNELS][MAX_POINTS];
} ScanFrame;

int receiver_start(void);
int receiver_poll(ScanFrame *frame);
void receiver_stop(void);

#endif
