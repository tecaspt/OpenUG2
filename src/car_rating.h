/* car_rating: car-select rating bars (acceleration / top speed / handling) from the GLOBALB car records
 * and range table. Facts: retail setters 0x5b53a0 / 0x5b6a20 / 0x5b5490 (stock and installed parts). */
#ifndef CAR_RATING_H
#define CAR_RATING_H
#include <stddef.h>
#include <stdint.h>
typedef struct CratData CratData;
typedef struct { float cap_mps; float acceleration[64]; } CratRoadProfile;
/* Profiles belong to d. Invalid data or class returns NULL. */
const CratRoadProfile *crat_road_profile(const CratData *d, int class_id);
/* Endpoint-clamped interpolation. Returns NAN for invalid input or profile. */
float crat_road_acceleration(const CratRoadProfile *profile, float speed_mps);
struct DrvCar;
float crat_shift_score(const struct DrvCar *car, float drag);
/* Drag-limited top speed in m/s with the car's governor applied (0x5b5930). */
float crat_top_speed(const struct DrvCar *car, float drag, float governor_mph);
/* Stock raw performance score normalized to the comparison's 0–1 scale. */
int crat_stock_opponent_score(const CratData *d, const char *name, float *out);
/* Same normalization for an already computed shift score and an in-memory
 * GLOBALB image. No catalogue or package tables need to be constructed. */
int crat_normalize_opponent_score(const unsigned char *buf, size_t len, float score, float *out);
/* Reads root/GLOBAL/GLOBALB.BUN. Returns 1 on success. */
int crat_load(CratData **out, const char *root);
/* Parses an in-memory GLOBALB.BUN image (copied; buffer may be freed). Returns 1 on success. */
int crat_parse(CratData **out, const unsigned char *buf, size_t len);
void crat_free(CratData *d);
/* out = accel, top speed, handling, clamped [0.03,1]. Returns 0 if the record name is unknown. */
int crat_rating(const CratData *d, const char *car_name, float out[3]);
/* Component bits use GLOBALB 0x34A15 IDs, as in the career save. Unique bits
 * use the category order below. Supply the currently installed components. */
enum {
    CRAT_UNIQUE_WEIGHT = 1u << 0,
    CRAT_UNIQUE_TRANSMISSION = 1u << 1,
    CRAT_UNIQUE_NITROUS = 1u << 2,
    CRAT_UNIQUE_ENGINE = 1u << 3,
    CRAT_UNIQUE_TURBO = 1u << 4,
    CRAT_UNIQUE_BRAKES = 1u << 6,
    CRAT_UNIQUE_ECU = 1u << 7,
    CRAT_UNIQUE_TIRES = 1u << 8
};
typedef struct {
    uint32_t components[3];
    unsigned unique;
} CratParts;
/* NULL parts gives the stock rating. Returns 0 if the car is unknown or
 * installed component bits require an unavailable performance table. */
int crat_rating_parts(const CratData *d, const char *car_name, const CratParts *parts, float out[3]);
/* Engine peaks of the car with these parts (parts page of the Performance Shop, 0x5b5810 and 0x5b56e0): torque in Nm
 * and power in kW, searched every 50 rpm from idle to the limiter; bar = the same as shares of the range table. */
int crat_engine_peaks(const CratData *d, const char *car_name, const CratParts *parts, float peak[2], float bar[2]);
/* First and last raw scores in the car's 0x34A31 table. */
int crat_package_score_bounds(const CratData *d, const char *car_name, float *low, float *high);
/* Convert the mode-0/3 value to a reference car's raw score and handling
 * targets. Values are clamped to [0,10]; the caller decides whether the
 * handling target applies for the current race mode. */
int crat_package_targets(const CratData *d, const char *reference_car, float value,
                         float *score, float *handling);
/* Select the nearest 0x34A31 score row for a finite raw score, preferring the
 * later row on a tie. This is the first package-selection pass; handling
 * correction and subsequent category changes are separate operations. Writes
 * the row's bit mask to out->components and leaves out->unique unchanged; applying it
 * to an existing vehicle also requires the loaded groups' clearing rules. */
int crat_package_for_score(const CratData *d, const char *car_name, float score, CratParts *out);
/* Apply that first pass to an existing selection, clearing components listed
 * in the loaded groups and retaining other bits and unique parts. */
int crat_apply_package_for_score(const CratData *d, const char *car_name, float score, CratParts *parts);

/* Apply the optional second score selection. selected_handling must come
 * from the first package after the caller has rebuilt it for the event. */
int crat_apply_handling_correction(const CratData *d, const char *car_name,
                                   float score, float target_handling,
                                   float selected_handling, CratParts *parts);
/* Select a category-9 package for a finite 0..1 target. Returns 0 on
 * unsupported data or nonconvergent candidate cycles, leaving parts unchanged. */
int crat_aero_package(const CratData *d, float target, CratParts *parts);
/* Apply the package search to edited bits using category levels rebuilt from
 * the previous mask. Neither input is changed on failure. */
int crat_aero_preview(const CratData *d, const CratParts *previous, CratParts *edited);
/* Number of car records and name of record i (NULL if out of range). */
int crat_count(const CratData *d);
const char *crat_name(const CratData *d, int i);
#endif
