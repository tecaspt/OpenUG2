#ifndef TUNE_RANGE_H
#define TUNE_RANGE_H
#include <stddef.h>
#include <stdint.h>
#ifndef CD_TUNE_DESC_DEFINED
#define CD_TUNE_DESC_DEFINED
typedef struct { uint32_t part; int8_t grade; uint8_t id, rule; float a, b; } CdTuneDesc;
#endif
/* The baseline snapshot is captured after installed parts have been composed.
 * scalar[0..22] and curve[0..1][0..8] have the layout of 0x5a79f0's object. */
typedef struct { float scalar[23], curve[2][9]; } TuneBaseline;
typedef struct { float car_low, car_high, baseline, low, high; } TuneRange;
/* row points to one complete 0x890-byte GLOBALB car row. pair is 0 or 1
 * for paired quantities, 0..8 for curves. Returns zero for unsupported IDs. */
int tune_range_car(const unsigned char *row, size_t size, const TuneBaseline *base,
                   const CdTuneDesc *desc, unsigned pair, int mean_pair, TuneRange *out);
/* Apply 0x5b2980's rules to an already descriptor-expanded envelope. */
int tune_range_apply(const CdTuneDesc *desc, float low, float high, float baseline,
                     float *out_low, float *out_high);

/* Apply one saved curve sample with caller-supplied 0x5b2980 bounds.
 * Primary is the composed retail curve, including secondary. Returns zero
 * for invalid input; propagation and the later sum correction are separate. */
int tune_curve_point(unsigned id, unsigned char byte, float baseline,
                     float low, float high, float *primary, float *secondary);
/* Build a curve point interval from the source car and captured baseline. */
int tune_curve_range(const unsigned char *row, size_t size, const TuneBaseline *base,
                     const CdTuneDesc *desc, unsigned point, float min_rpm,
                     float max_rpm, TuneRange *out);
/* Preserve the pre-edit primary sum after both curves have been applied. */
float tune_curve_sum(const float primary[9]);
void tune_curve_correct(float primary[9], float target_sum);
/* Apply one ECU (23) or turbo (24) point with propagation disabled.
 * Bounds must already include the point-dependent constraint. */
int tune_curve_set(float primary[9], float secondary[9], int id, unsigned point,
                   float requested, float low, float high);
/* Interactive point setter with caller-supplied intervals and runtime weights.
 * Invalid inputs leave both curves unchanged; sum correction is separate. */
int tune_curve_propagate(float primary[9], float secondary[9], int id, unsigned point,
                         float requested, const float low[9], const float high[9],
                         const float weights[9]);
/* Export one curve's nine clipped values using captured baselines and ranges. */
int tune_curve_export(const float primary[9], const float secondary[9], int id,
                      const float baseline[9], const float low[9], const float high[9],
                      uint8_t out[9]);
#endif
