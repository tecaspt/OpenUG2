/* Exercise a profile-free garage Keep through the real menu save callback. */
#include "../src/fe_menu.c"
#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void) {
    char session_root[] = "/tmp/menu-session-XXXXXX";
    assert(mkdtemp(session_root));
    char config_root[256], data_root[256];
    snprintf(config_root, sizeof config_root, "%s/config", session_root);
    snprintf(data_root, sizeof data_root, "%s/data", session_root);
    assert(!mkdir(config_root, 0700) && !mkdir(data_root, 0700));
    assert(!setenv("XDG_CONFIG_HOME", config_root, 1));
    assert(!setenv("XDG_DATA_HOME", data_root, 1));
    FeMenu *m = fem_create("/missing", NULL, 0);
    assert(m && m->profile);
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
    fem_destroy(m);
    free(catalog);
    puts("fe_menu_session_test: PASS");
    return 0;
}
