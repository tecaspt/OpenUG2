#include "drive_stage1.h"
#include <assert.h>
#include <math.h>

int main(void)
{
    Stage1Drive drive = {0};
    drive.drivetrain.gear = 2; /* first */
    drive.drivetrain.mode = DRV_CLUTCH_LOCKED;
    assert(!stage1_flame_tick(&drive, 0.67f, 0));
    for (int i = 0; i < 31; ++i)
        assert(!stage1_flame_tick(&drive, 0.67f, 1.0 / 60));
    drive.drivetrain.gear = 3;
    drive.drivetrain.mode = DRV_CLUTCH_OPEN;
    assert(stage1_flame_tick(&drive, 0.67f, 1.0 / 60));
    assert(drive.flame.count == 1);
    assert(fabsf(drive.flame.last_value - 2.0f * 0.2857143f) < 0.000001f);
    drive.drivetrain.gear = 4;
    assert(!stage1_flame_tick(&drive, 1.0f, 1.0 / 60));
    for (int i = 0; i < 31; ++i)
        assert(!stage1_flame_tick(&drive, 1.0f, 1.0 / 60));
    drive.drivetrain.gear = 5;
    drive.drivetrain.mode = DRV_CLUTCH_LOCKED;
    assert(stage1_flame_tick(&drive, 1.0f, 1.0 / 60));
    assert(drive.flame.count == 2);
    assert(fabsf(drive.flame.last_value - 3.0f * 0.2857143f) < 0.000001f);
    for (int i = 0; i < 31; ++i)
        assert(!stage1_flame_tick(&drive, 0.0f, 1.0 / 60));
    drive.drivetrain.gear = 4;
    assert(!stage1_flame_tick(&drive, 0.0f, 1.0 / 60));
    assert(drive.flame.count == 2);
    PhysManual drag = {.gear = 1};
    assert(!stage1_flame_drag_tick(&drive, &drag, 1.0f, 0));
    drag.gear = 2; drag.shift = 0.15f;
    assert(stage1_flame_drag_tick(&drive, &drag, 1.0f, 1.0 / 60));
    drag.shift = 0;
    assert(!stage1_flame_drag_tick(&drive, &drag, 1.0f, 1.0 / 60));
    drag.gear = 3; drag.shift = 0.15f;
    assert(!stage1_flame_drag_tick(&drive, &drag, 1.0f, 1.0 / 60));
    drag.shift = 0;
    assert(stage1_flame_drag_tick(&drive, &drag, 1.0f, 1.0 / 60));
    assert(!stage1_flame_drag_tick(&drive, &drag, 1.0f, 1.0 / 60));
    assert(drive.flame.count == 4);
    return 0;
}
