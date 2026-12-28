/* Exercise a profile-free garage Keep through the real menu save callback. */
#include "../src/fe_menu.c"
#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>

static int nav_events[16], nav_count;
static void record_nav(void *user, int event) {
    (void)user;
    if (nav_count < 16) nav_events[nav_count++] = event;
}
static void menu_key(FeMenu *m, SDL_Keycode key) {
    SDL_Event e = {0};
    e.type = SDL_KEYDOWN;
    e.key.keysym.sym = key;
    fem_event(m, &e, NULL);
    fem_update(m, 0);
}
static void test_lot_sound(FeMenu *m) {
    FeLotCar car = {0};
    strcpy(car.name, "SYNTH"); car.price = 100;
    m->open = 1; m->screen = FEM_SCR_CAREER_LOT; m->locked = 0;
    gv_set_nav_hook(record_nav, NULL);
    fel_open(&m->lot, &car, 1, 1, 0);
    nav_count = 0;
    menu_key(m, SDLK_RETURN);                       /* insufficient bank */
    assert(nav_count == 1 && nav_events[0] == GV_NAV_ERROR);
    nav_count = 0;
    pointer_press(m, 60, 450); pointer_release(m, 60, 450); /* touch Back */
    fem_update(m, 0);
    assert(nav_count == 1 && nav_events[0] == GV_NAV_ERROR);
    m->lot.bank = 100;
    nav_count = 0;
    menu_key(m, SDLK_RETURN);                       /* opens confirmation */
    assert(m->lot.purchase.open && nav_count == 1 && nav_events[0] == GV_NAV_ACCEPT);
    nav_count = 0;
    menu_key(m, SDLK_ESCAPE);                       /* cancels confirmation */
    assert(m->lot.purchase.closing && nav_count == 1 && nav_events[0] == GV_NAV_BACK);
    fem_update(m, 1);
    fel_open(&m->lot, &car, 1, 0, 100);
    nav_count = 0;
    pointer_press(m, 60, 450); pointer_release(m, 60, 450);
    FemRequest req = fem_update(m, 0);
    assert(req.kind == FEM_REQ_CAREER_ROAM && nav_count == 1 && nav_events[0] == GV_NAV_BACK);
    gv_set_nav_hook(NULL, NULL);
    m->open = 0; m->locked = 0;
}

static void test_track_and_dialog_sound(FeMenu *m) {
    m->open = 1; m->screen = FEM_SCR_QR_TRACK; m->visual = 1; m->locked = 0;
    m->choice.nevents = 1; m->choice.selected = 0; m->choice.event_locked[0] = 1;
    gv_set_nav_hook(record_nav, NULL);
    nav_count = 0;
    menu_key(m, SDLK_RETURN);
    assert(nav_count == 1 && nav_events[0] == GV_NAV_ERROR);
    m->visual = 0;
    GdSpec spec; gd_spec(&spec, GD_MAP_GPS, NULL);
    gd_open(&m->map_confirm, &spec);
    nav_count = 0;
    menu_key(m, SDLK_ESCAPE);
    assert(m->map_confirm.closing && nav_count == 1 && nav_events[0] == GV_NAV_BACK);
    memset(&m->map_confirm, 0, sizeof m->map_confirm);
    gv_set_nav_hook(NULL, NULL);
    m->open = 0;
}

int main(void) {
    (void)mkdir("build/scratch", 0700);
    char session_root[] = "build/scratch/menu-session-XXXXXX";
    assert(mkdtemp(session_root));
    char *absolute_root = realpath(session_root, NULL);
    assert(absolute_root);
    size_t root_len = strlen(absolute_root);
    char *config_root = malloc(root_len + sizeof "/config");
    char *data_root = malloc(root_len + sizeof "/data");
    assert(config_root && data_root);
    memcpy(config_root, absolute_root, root_len);
    memcpy(config_root + root_len, "/config", sizeof "/config");
    memcpy(data_root, absolute_root, root_len);
    memcpy(data_root + root_len, "/data", sizeof "/data");
    assert(!mkdir(config_root, 0700) && !mkdir(data_root, 0700));
    assert(!setenv("XDG_CONFIG_HOME", config_root, 1));
    assert(!setenv("XDG_DATA_HOME", data_root, 1));
    FeMenu *m = fem_create("/missing", NULL, 0);
    assert(m && m->profile);
    test_lot_sound(m);
    test_track_and_dialog_sound(m);
    m->profile->valid = 0;
    GarageCatalog *catalog = calloc(1, sizeof *catalog);
    assert(catalog);
    strcpy(catalog->car, "SYNTH");
    catalog->menu[GARAGE_KIT].count = 2;
    catalog->menu[GARAGE_KIT].options[1].value = 1;
    GarageConfig initial = {0}, loaded = {0};
    assert(feg_use_catalog(m->garage, catalog, &initial));
    assert(feg_input(m->garage, FES_IN_ACCEPT) == 1);
    assert(feg_input(m->garage, FES_IN_ACCEPT) == 1);
    feg_input(m->garage, FES_IN_RIGHT);
    feg_advance(m->garage, 1);
    GarageRequest req;
    assert(fem_garage_take(m, &req));
    fem_garage_ack(m, req.serial, 1, NULL);
    feg_input(m->garage, FES_IN_ACCEPT);
    assert(fem_garage_take(m, &req) && req.action == GAR_KEEP);
    fem_garage_ack(m, req.serial, 1, NULL);
    assert(feg_advance(m->garage, 0) && !feg_busy(m->garage));
    assert(!fem_garage_take(m, &req));
    assert(fem_garage_saved(m, "SYNTH", &loaded) == ST_OK && loaded.car.body_kit == 1);
    assert(feg_current(m->garage, "OTHER", &initial));
    assert(fem_garage_saved(m, "OTHER", &initial) == ST_E_NOTFOUND);
    assert(feg_current(m->garage, "SYNTH", &loaded));
    assert(fem_garage_saved(m, "SYNTH", &loaded) == ST_OK && loaded.car.body_kit == 1);
    assert(feg_use_catalog(m->garage, catalog, &loaded));
    assert(feg_input(m->garage, FES_IN_ACCEPT) == 1);
    assert(feg_input(m->garage, FES_IN_ACCEPT) == 1);
    feg_input(m->garage, FES_IN_LEFT);
    feg_advance(m->garage, 1);
    assert(fem_garage_take(m, &req));
    fem_garage_ack(m, req.serial, 1, NULL);
    feg_input(m->garage, FES_IN_BACK);
    assert(fem_garage_take(m, &req) && req.action == GAR_RESTORE && req.config.car.body_kit == 1);
    fem_garage_ack(m, req.serial, 1, NULL);
    assert(feg_advance(m->garage, 0));
    assert(!strstr(feg_status(m->garage), "Save Failed"));
    assert(!strstr(feg_status(m->garage), "-5"));
    assert(!m->profile->valid);
    assert(m->profile->count == 0 && !m->profile->persisted);

    /* Filtering and the delete question work on the session's saved setup. */
    GameCatalog *cars=calloc(1,sizeof *cars);assert(cars);cars->ncar=2;
    strcpy(cars->car[0].name,"SYNTH");strcpy(cars->car[1].name,"OTHER");
    m->cat=cars;m->choice.cat=cars;m->choice.customize=1;m->choice.car_index=0;
    m->choice.custom_cars[0]=1;m->choice.car_region=0;
    assert(fec_filter(&m->choice,FEM_CAR_STOCK)&&m->choice.ncars==1&&m->choice.car_index==1);
    assert(fec_filter(&m->choice,FEM_CAR_CUSTOM)&&m->choice.ncars==1&&m->choice.car_index==0);
    assert(!fec_filter(&m->choice,FEM_CAR_CAREER));
    m->open=1;m->screen=FEM_SCR_QR_CAR;m->visual=1;m->locked=0;
    menu_key(m,SDLK_DELETE);assert(m->prof_del.open);
    menu_key(m,SDLK_ESCAPE);fem_update(m,1);
    assert(fem_garage_saved(m,"SYNTH",&loaded)==ST_OK);
    menu_key(m,SDLK_DELETE);assert(m->prof_del.open);
    menu_key(m,SDLK_LEFT);menu_key(m,SDLK_RETURN);fem_update(m,1);
    assert(fem_garage_saved(m,"SYNTH",&loaded)==ST_E_NOTFOUND);
    assert(m->choice.car_filter==FEM_CAR_STOCK&&m->choice.car_index==0);
    assert(fem_take_car_reload(m));
    /* Player two chooses its source independently; stock never inherits player one's paint. */
    cars->nev=1;cars->ev[0].id=42;m->choice.event_index=0;m->mode_focus=FE_MODE_CIRCUIT;
    m->track_state.nowned=1;m->track_state.active=0;strcpy(m->track_state.owned[0],"SYNTH");
    m->choice.filter_career=&m->track_state;m->choice.customize=0;m->choice.split=1;
    m->choice.car_index=0;m->choice.car_filter=FEM_CAR_CAREER;m->car_setup=FEM_CAR_CAREER;
    m->visual=1;m->locked=0;menu_key(m,SDLK_RETURN);
    assert(m->choice.split==2 && m->split_setup==FEM_CAR_CAREER && m->choice.car_filter==FEM_CAR_STOCK);
    m->visual=1;assert(fec_filter(&m->choice,FEM_CAR_STOCK));m->choice.car_index=1;
    menu_input(m,FES_IN_ACCEPT);FemRequest split_req=fem_update(m,0);
    assert(split_req.kind==FEM_REQ_QUICK_RACE && !strcmp(split_req.car,"SYNTH") && !strcmp(split_req.car2,"OTHER"));
    assert(fem_car_setup(m)==FEM_CAR_CAREER && fem_car_career(m)->active==0);
    assert(!split_req.car2_aux.career && !split_req.car2_aux.paint[0]);
    m->track_state.paint[0][2]=123; m->track_state.config[0].car.parts[N2_PART_ENGINE]=103;
    m->choice.split=1;m->choice.car_index=0;m->choice.car_filter=FEM_CAR_STOCK;m->car_setup=FEM_CAR_STOCK;
    m->open=1;m->screen=FEM_SCR_QR_CAR;m->visual=1;m->locked=0;menu_key(m,SDLK_RETURN);
    assert(m->choice.split==2);
    menu_key(m,SDLK_DOWN);
    assert(m->choice.car_filter==FEM_CAR_CAREER && m->car_setup==FEM_CAR_CAREER);
    menu_key(m,SDLK_ESCAPE);
    assert(m->choice.split==1 && m->car_setup==FEM_CAR_STOCK);
    m->visual=1;m->locked=0;menu_key(m,SDLK_RETURN);
    assert(m->choice.split==2);m->visual=1;
    menu_key(m,SDLK_DOWN);
    assert(m->choice.car_filter==FEM_CAR_CAREER && m->car_setup==FEM_CAR_CAREER);
    menu_input(m,FES_IN_ACCEPT);split_req=fem_update(m,0);
    assert(split_req.kind==FEM_REQ_QUICK_RACE && !strcmp(split_req.car,"SYNTH") && !strcmp(split_req.car2,"SYNTH"));
    assert(split_req.car2_aux.career && split_req.car2_aux.paint[0]==123);
    assert(split_req.car2_aux.config.car.parts[N2_PART_ENGINE]==103);
    assert(fem_car_setup(m)==FEM_CAR_STOCK);
    m->track_state.paint[0][2]=456;
    assert(split_req.car2_aux.paint[0]==123);
    m->open=0;m->visual=0;m->locked=0;m->cat=NULL;m->choice.cat=NULL;free(cars);

    /* Opening Options reloads the persisted profile, then samples the live camera before the save baseline. */
    st_profile_defaults(&m->profile->value, 0);
    snprintf(m->profile->value.name, sizeof m->profile->value.name, "%s", "CAMERA");
    m->profile->valid = 1;
    m->profile->value.player[0].camera = 0;
    st_save_set_mode(&m->profile->value, ST_SAVE_PROMPT);
    assert(fep_save(m->profile) == ST_OK);
    int runtime_option = 3;
    fem_set_camera_option(m, &runtime_option);
    fem_open(m, FEM_SCR_MAIN);
    fem_open(m, FEM_SCR_OPTIONS);
    assert(m->profile->value.player[0].camera == 3);
    options_left(m);
    assert(!m->save_ask && !m->profile->unsaved);
    om_close(&m->options);
    fem_open(m, FEM_SCR_MAIN);
    runtime_option = 1;
    fem_open(m, FEM_SCR_OPTIONS);
    assert(m->profile->value.player[0].camera == 1);
    options_left(m);
    assert(!m->save_ask && !m->profile->unsaved);
    fem_destroy(m);
    free(catalog);
    free(config_root);
    free(data_root);
    free(absolute_root);
    puts("fe_menu_session_test: PASS");
    return 0;
}
