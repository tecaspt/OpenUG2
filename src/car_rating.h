/* car_rating: car-select rating bars (acceleration / top speed / handling) from the GLOBALB car records
 * and range table. Facts: retail setters 0x5b53a0 / 0x5b6a20 / 0x5b5490 (stock and installed parts). */
#ifndef CAR_RATING_H
#define CAR_RATING_H
#include <stddef.h>
#include <stdint.h>
typedef struct CratData CratData;
struct DrvCar;
float crat_shift_score(const struct DrvCar *car, float drag);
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
/* Number of car records and name of record i (NULL if out of range). */
int crat_count(const CratData *d);
const char *crat_name(const CratData *d, int i);
#endif
