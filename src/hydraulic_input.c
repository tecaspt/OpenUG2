#include "hydraulic_input.h"
#include <math.h>
#include <limits.h>

int hydraulic_input_enabled(float speed, int button_check, int master_enabled,
                            int blocked)
{
    float limit = button_check ? 10.0f : 30.0f;
    return master_enabled && !blocked &&
           !((double)speed * (double)2.237f > (double)limit);
}

void hydraulic_extension_event(HydraulicExtension *s, float a, float b)
{
    s->axis_30c = a;
    s->axis_310 = b;
    if (fabsf(a) < .2f && fabsf(b) < .2f)
        s->latch = 0;
}

int hydraulic_extension_axis_event(HydraulicExtension *s, unsigned id,
                                   uint8_t value, int level, int enabled)
{
    if (!level || !enabled)
        return 0;
    float axis = (128 - (int)value) * (1.0f / 128.0f);
    if (id == 0xab || id == 0xad)
        hydraulic_extension_event(s, s->axis_30c, axis);
    else if ((id == 0xac || id == 0xae) && level > 1)
        hydraulic_extension_event(s, axis, s->axis_310);
    else
        return 0;
    return 1;
}

void hydraulic_extension_update(HydraulicExtension *s, int mode,
                                const int status[4])
{
    if (mode != 1)
        return;
    unsigned mask = s->axis_310 < -.8f ? 12 :
                    s->axis_310 > .8f ? 3 :
                    s->axis_30c < -.8f ? 6 :
                    s->axis_30c > .8f ? 9 : 0;
    if (s->latch == 0) {
        for (int i = 0; i < 4; ++i) {
            if (!(mask & (1u << i)))
                continue;
            if (status[i] == 0)
                s->latch = 1;
            else if (status[i] == 1 && s->latch == 0)
                s->latch = -1;
        }
    }
    if (s->latch != 0)
        for (int i = 0; i < 4; ++i)
            if (mask & (1u << i))
                s->extension[i] = s->latch > 0 ? 1.0f : 0.0f;
}

int hydraulic_bounce_axis_event(HydraulicBounce *s, unsigned id,
                                uint8_t value, int level, int enabled)
{
    if (!level || !enabled)
        return 0;
    float axis = (128 - (int)value) * (1.0f / 128.0f);
    if (id == 0xa6 || id == 0xa8)
        s->axis_308 = axis;
    else if (id == 0xa7 || id == 0xa9)
        s->axis_304 = axis;
    else
        return 0;
    return 1;
}

void hydraulic_bounce_update(HydraulicBounce *s, int mode)
{
    if (mode != 2)
        return;
    for (int i = 0; i < 4; ++i)
        s->bounce[i] = 0;
    if (s->axis_308 < -.8f)
        s->bounce[2] = s->bounce[3] = -s->axis_308;
    else if (s->axis_308 > .8f)
        s->bounce[0] = s->bounce[1] = s->axis_308;
    else if (s->axis_304 < -.8f)
        s->bounce[1] = s->bounce[2] = -s->axis_304;
    else if (s->axis_304 > .8f)
        s->bounce[0] = s->bounce[3] = s->axis_304;
}

int hydraulic_button_event(HydraulicButton *s, unsigned id, uint8_t value,
                           int level, int enabled, uint32_t now)
{
    if (!level || !enabled || (id != 0xa5 && id != 0xaa))
        return 0;
    if (value) {
        if (!s->pressed)
            s->started = now;
        s->pressed = (uint8_t)id;
    } else {
        if (s->pressed && s->mode) {
            s->mode = 0;
            s->started = 0;
        }
        s->pressed = 0;
    }
    return 1;
}

void hydraulic_button_update(HydraulicButton *s, uint32_t now, int can_switch)
{
    if (s->started == 0 || s->started == INT32_MAX)
        return;
    int64_t ticks = (uint32_t)(now - s->started);
    if (ticks > INT32_MAX)
        ticks -= INT64_C(0x100000000);
    if ((double)ticks * (double).00025f > (double).22f) {
        if (can_switch && s->pressed)
            s->mode = s->pressed == 0xaa ? 1 : 2;
        s->started = 0;
    }
}

void hydraulic_control_set_enabled(HydraulicControl *s, int enabled)
{
    if (!enabled && s->enabled) {
        for (int i = 0; i < 4; ++i) {
            s->bounce.bounce[i] = 0;
            s->extension.extension[i] = 0;
        }
        s->button.mode = 0;
        s->bounce.axis_304 = 0;
        s->bounce.axis_308 = 0;
        s->extension.axis_310 = 0;
    }
    s->enabled = !!enabled;
}

int hydraulic_control_event(HydraulicControl *s, unsigned id, uint8_t value,
                            int level, uint32_t now)
{
    if (id == 0xa5 || id == 0xaa)
        return hydraulic_button_event(&s->button, id, value, level, s->enabled, now);
    if (id >= 0xa6 && id <= 0xa9)
        return hydraulic_bounce_axis_event(&s->bounce, id, value, level, s->enabled);
    return hydraulic_extension_axis_event(&s->extension, id, value, level, s->enabled);
}

void hydraulic_control_update(HydraulicControl *s, int enabled,
                              uint32_t now, int can_switch, const int status[4])
{
    hydraulic_control_set_enabled(s, enabled);
    hydraulic_button_update(&s->button, now, can_switch);
    hydraulic_bounce_update(&s->bounce, s->button.mode);
    hydraulic_extension_update(&s->extension, s->button.mode, status);
}
