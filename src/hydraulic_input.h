#ifndef HYDRAULIC_INPUT_H
#define HYDRAULIC_INPUT_H

#include <stdint.h>

/* Supplied axes and wheel statuses; callers own enable and event selection. */
typedef struct {
    float axis_30c, axis_310;
    int8_t latch;
    float extension[4];
} HydraulicExtension;

typedef struct {
    float axis_304, axis_308;
    float bounce[4];
} HydraulicBounce;

typedef struct {
    uint32_t started;
    uint8_t pressed, mode;
} HydraulicButton;

typedef struct {
    HydraulicButton button;
    HydraulicExtension extension;
    HydraulicBounce bounce;
    uint8_t enabled;
} HydraulicControl;

int hydraulic_input_enabled(float speed, int button_check, int master_enabled,
                            int blocked);
void hydraulic_extension_event(HydraulicExtension *state, float axis_30c,
                               float axis_310);
int hydraulic_extension_axis_event(HydraulicExtension *state, unsigned id,
                                   uint8_t value, int level, int enabled);
void hydraulic_extension_update(HydraulicExtension *state, int mode,
                                const int status[4]);
int hydraulic_bounce_axis_event(HydraulicBounce *state, unsigned id,
                                uint8_t value, int level, int enabled);
void hydraulic_bounce_update(HydraulicBounce *state, int mode);
int hydraulic_button_event(HydraulicButton *state, unsigned id, uint8_t value,
                           int level, int enabled, uint32_t now);
void hydraulic_button_update(HydraulicButton *state, uint32_t now,
                             int can_switch);
void hydraulic_control_set_enabled(HydraulicControl *state, int enabled);
int hydraulic_control_event(HydraulicControl *state, unsigned id, uint8_t value,
                            int level, uint32_t now);
void hydraulic_control_update(HydraulicControl *state, int enabled,
                              uint32_t now, int can_switch, const int status[4]);

#endif
