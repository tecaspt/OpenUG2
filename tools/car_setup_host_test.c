/* Exercise setup routing without opening a window or launching a race. */
static int unused_game_main(int, char **);
#define fem_car_setup test_car_setup
#define fem_car_career test_car_career
#define fem_garage_saved test_garage_saved
#define main unused_game_main
#include "../src/main.c"
#undef main
#undef fem_car_setup
#undef fem_car_career
#undef fem_garage_saved
#include <assert.h>
static int source = -1;
static CareerState selected;
static GarageConfig custom;
int test_car_setup(const FeMenu *menu) { (void)menu; return source; }
const CareerState *test_car_career(FeMenu *menu) { (void)menu; return source == FEM_CAR_CAREER ? &selected : NULL; }
int test_garage_saved(const FeMenu *menu, const char *car, GarageConfig *out) {
    (void)menu; (void)car; *out = custom; return ST_OK;
}
/* Invented values exercise the host call sites without loading game records. */
static void drag_host_fixture(void) {
    PlayerDrag drag;
    DrvCar *car = &g_stage1.drivetrain.car;
    CareerState before;
    int previous = 0;
    float pos[2][3] = {{0}}, vel[2][2] = {{0}}, heading[2] = {0}, speed[2] = {0};
    PhysManual manual[2] = {{0}};

    memset(&g_stage1, 0, sizeof g_stage1);
    g_stage1.ready = g_stage1_requested = 1;
    car->mass = 1.2f; car->idle_rpm = 900; car->shift_rpm = 6000; car->max_rpm = 7000;
    car->final_front = 3; car->gear_count = 2; car->ratio[0] = -3;
    car->ratio[2] = 2; car->ratio[3] = 1;
    car->wheel_radius[0] = car->wheel_radius[2] = .3f;
    for (int i = 0; i < 9; ++i) car->torque[i] = .1f;
    car->nos_torque = .1f; g_stage1.nos_capacity = 1;
    drv_tune_default(&g_stage1.drivetrain.tune);
    g_dbg.perf_power_level = 2; g_dbg.perf_transmission_level = 3;
    g_career.race = 0;
    g_career.st.extra_visual[1][NOS_PURGE_SLOT] = 101;
    selected.extra_visual[1][NOS_PURGE_SLOT] = 202;
    before = g_career.st;

    source = -1;
    player_drag_setup(&drag, "MIATA", 1);
    assert(drag.composed && drag.bottle && drag.config.source == &drag.source);
    assert(drag.config.power_level == 0 && drag.config.transmission_level == 0);
    assert(player_purge_key("MIATA") == 101);
    g_career.race = -1;
    player_drag_setup(&drag, "MIATA", 1);
    assert(!drag.composed && !drag.bottle);
    g_career.race = 0;

    source = FEM_CAR_CAREER;
    player_drag_setup(&drag, "MIATA", 1);
    assert(drag.composed && drag.bottle && drag.config.source == &drag.source);
    assert(drag.config.power_level == 0 && drag.config.transmission_level == 0);
    assert(player_purge_key("MIATA") == 202 && !player_purge_key("GOLF"));
    player_drag_setup(&drag, "GOLF", 1);
    assert(!drag.composed && !drag.bottle);
    player_drag_setup(&drag, "MIATA", 0);
    assert(!drag.composed && !drag.bottle);
    source = FEM_CAR_STOCK;
    player_drag_setup(&drag, "MIATA", 1);
    assert(!drag.composed && !drag.bottle && !player_purge_key("MIATA"));
    assert(drag.config.power_level == 2 && drag.config.transmission_level == 3);
    source = FEM_CAR_CUSTOM;
    player_drag_setup(&drag, "MIATA", 1);
    assert(!drag.composed && !drag.bottle && !player_purge_key("MIATA"));
    source = FEM_CAR_CAREER;
    car->ratio[2] = 0;
    player_drag_setup(&drag, "MIATA", 1);
    assert(!drag.composed && !drag.bottle && !drag.config.source);
    car->ratio[2] = 2;
    g_stage1_requested = 0;
    player_drag_setup(&drag, "MIATA", 1);
    assert(!drag.composed && !drag.bottle);
    g_stage1_requested = 1;
    car->nos_torque = 0;
    player_drag_setup(&drag, "MIATA", 1);
    assert(drag.composed && !drag.bottle);
    car->nos_torque = .1f;
    player_drag_setup(&drag, "MIATA", 1);
    assert(drag.composed && drag.bottle);

    stage1_nos_fill(&g_stage1);
    assert(!player_bottle_tick(&g_stage1, &previous, 0, 1));
    assert(g_stage1.nos_remaining == g_stage1.nos_capacity);
    assert(player_bottle_tick(&g_stage1, &previous, 1, 1));
    assert(g_stage1.nos_remaining < g_stage1.nos_capacity);
    assert(stage1_drag_nos_torque(&g_stage1, 2000, 1) > 0);
    for (int i = 0; i < 2; ++i) {
        phys_drag_step_nos(&manual[i], &drag.config, pos[i], vel[i], &heading[i], &speed[i],
                           1, 0, 0, 0, NULL, NULL, NULL,
                           i ? stage1_drag_nos_torque : NULL, &g_stage1);
    }
    assert(speed[1] > speed[0]);
    float remaining = g_stage1.nos_remaining;
    PhysClock clock = {0};
    for (int frames = 0; frames < 2; ++frames) {
        int ticks = phys_clock_steps(&clock, frames ? 4.0 / PHYS_TICKRATE : 0.0);
        assert(ticks == 4 * frames);
        for (int i = 0; i < ticks; ++i)
            assert(player_bottle_tick(&g_stage1, &previous, 1, 1));
        assert(fabsf(g_stage1.nos_remaining - (remaining - ticks / PHYS_TICKRATE)) < 1e-6f);
    }
    remaining = g_stage1.nos_remaining;
    assert(!player_bottle_tick(&g_stage1, &previous, 1, 0));
    assert(g_stage1.nos_remaining == remaining);
    g_stage1.nos_remaining = .5f / PHYS_TICKRATE;
    assert(!player_bottle_tick(&g_stage1, &previous, 1, 1));
    assert(g_stage1.nos_remaining == 0 && !g_stage1.nos_on);
    assert(!player_bottle_tick(&g_stage1, &previous, 1, 1));
    assert(!player_bottle_tick(&g_stage1, &previous, 0, 1));
    assert(player_bottle_tick(&g_stage1, &previous, 1, 1));
    assert(g_stage1.nos_remaining > 0);
    assert(!memcmp(&before, &g_career.st, sizeof before));
}
int main(void) {
    GarageConfig out;
    DrvUpgrade upgrade;
    selected.nowned = 2; selected.active = 1;
    strcpy(selected.owned[0], "GOLF"); strcpy(selected.owned[1], "MIATA");
    strcpy(selected.car, "MIATA");
    selected.config[1].car.body_kit = 2;
    selected.unique_perf[1] = 3;
    custom.car.body_kit = 1;
    g_career.active = 1;
    g_career.st = selected;
    g_career.st.config[1].car.body_kit = 4;
    source = FEM_CAR_STOCK;
    assert(!selected_car_baseline("MIATA") && !selected_car_loan("MIATA"));
    GarageRequest request = {.action = GAR_PREVIEW, .slot = N2_PART_FRONT, .config = custom};
    cr_visual_request_config(selected_car_career("MIATA"), &g_career.cd, &request, &out);
    assert(out.car.body_kit == 1);
    /* A stock lookup must leave the caller's custom configuration alone. */
    memcpy(&out, &custom, sizeof out);
    assert(car_look_saved(NULL, "MIATA", &out) == ST_E_NOTFOUND);
    assert(!memcmp(&out, &custom, sizeof out));
    assert(!selected_car_career("MIATA") && !career_drv_upgrade("MIATA", &upgrade));
    source = FEM_CAR_CUSTOM;
    assert(!selected_car_baseline("MIATA") && !selected_car_loan("MIATA"));
    assert(car_look_saved(NULL, "MIATA", &out) == ST_OK && out.car.body_kit == 1);
    assert(!selected_car_career("MIATA") && !career_drv_upgrade("MIATA", &upgrade));
    source = FEM_CAR_CAREER;
    assert(selected_car_baseline("MIATA") == &selected.config[1]);
    assert(!selected_car_loan("MIATA"));
    assert(car_look_saved(NULL, "MIATA", &out) == ST_OK && out.car.body_kit == 2);
    assert(car_look_saved(NULL, "GOLF", &out) == ST_E_NOTFOUND);
    assert(career_drv_upgrade("MIATA", &upgrade) && upgrade.unique == 3);
    assert(!career_drv_upgrade("GOLF", &upgrade));
    assert(g_career.st.config[1].car.body_kit == 4 && g_career.st.active == 1);
    source = -1;
    assert(selected_car_baseline("MIATA") == &g_career.st.config[1]);
    assert(car_look_saved(NULL, "MIATA", &out) == ST_OK && out.car.body_kit == 4);
    assert(career_drv_upgrade("MIATA", &upgrade) && upgrade.unique == 3);
    drag_host_fixture();
    puts("car_setup_host_test: PASS");
    return 0;
}
