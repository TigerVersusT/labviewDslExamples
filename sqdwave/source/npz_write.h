#ifndef NPZ_WRITE_H
#define NPZ_WRITE_H
#include <stdint.h>
#include <wchar.h>
int npz_write(const wchar_t *path, int64_t sample_rate, uint32_t count,
              const uint32_t *raw, const int32_t *adc, const int32_t *demod, const int32_t *integral,
              char *err, int err_n);
#endif
