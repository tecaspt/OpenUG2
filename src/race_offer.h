#ifndef OPENUG2_RACE_OFFER_H
#define OPENUG2_RACE_OFFER_H
#include <stdint.h>
#include <stdio.h>
#include "career_data.h"
#include "race.h"
typedef struct RaceOfferKeys {
    char body[96];
    const char *subject;
    uint32_t sender;
    const char *sender_name;
} RaceOfferKeys;
static inline RaceOfferKeys race_offer_keys(const CdRace *race, uint32_t random_value)
{
    static const char *const kind[] = {"CIRCUIT", "SPRINT", "STREET", "DRAG", "DRIFT", "URL", "SUV"};
    static const int normal[] = {18,15,14,12,13,12,9};
    static const int sponsor[] = {11,10,10,8,11,0,0};
    static const char *const subject[] = {"DEBUG_ASK_ENTER_CIRCUIT_SUBJECT", "DEBUG_ASK_ENTER_SPRINT_SUBJECT", "ASK_ENTER_SHORT_TRACK_SUBJECT", "ASK_ENTER_DRAG_SUBJECT", "ASK_ENTER_DRIFT_SUBJECT", "ASK_ENTER_URL_SUBJECT", "DEBUG_ASK_ENTER_CIRCUIT_SUBJECT"};
    static const char *const subject_sponsor[] = {"ASK_ENTER_SPON_CIRCUIT_SUBJECT", "ASK_ENTER_SPON_SPRINT_SUBJECT", "ASK_ENTER_SPON_SHORT_TRACK_SUBJECT", "ASK_ENTER_SPON_DRAG_SUBJECT", "ASK_ENTER_SPON_DRIFT_SUBJECT"};
    RaceOfferKeys keys = {{0}, NULL, 0, NULL};
    int k = race->suv ? 6 : race->category == CD_CAT_URL ? 5 :
            race->kind == N2_RACE_SPRINT ? 1 : race->kind == N2_RACE_STREETX ? 2 :
            race->kind == N2_RACE_DRAG ? 3 : race->kind == N2_RACE_DRIFT ? 4 : 0;
    int sponsored = race->category == CD_CAT_SPONSOR && k < 5;
    int count = sponsored ? sponsor[k] : normal[k];
    if (!race->stage) snprintf(keys.body, sizeof keys.body, "ENGAGE_%s", race->name);
    else snprintf(keys.body, sizeof keys.body, "ENGAGE_%s%s_RANDOM_%u", sponsored ? "SPON_" : "", kind[k], 1u + random_value % (uint32_t)count);
    int subject_kind = !race->suv && race->category == CD_CAT_URL ? 5 :
        race->kind == N2_RACE_SPRINT ? 1 : race->kind == N2_RACE_STREETX ? 2 :
        race->kind == N2_RACE_DRAG ? 3 : race->kind == N2_RACE_DRIFT ? 4 : 0;
    if (race->category == CD_CAT_INTRO && !race->suv) subject_kind = 0;
    keys.subject = !race->suv && race->category == CD_CAT_SPONSOR ? subject_sponsor[subject_kind] : subject[subject_kind];
    keys.sender = (uint32_t)race->raw[132] | ((uint32_t)race->raw[133] << 8) |
                  ((uint32_t)race->raw[134] << 16) | ((uint32_t)race->raw[135] << 24);
    keys.sender_name = race->opponent[0];
    return keys;
}
#endif
