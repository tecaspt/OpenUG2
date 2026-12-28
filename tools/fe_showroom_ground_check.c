/* Measure stock wheel submissions against each front-end platform plane. */
#define main ground_check_unused_main
#include "../src/main.c"
#undef main

static float showroom_plane(const char *root, const char *file) {
    char path[1024]; long len = 0;
    snprintf(path,sizeof path,"%s/FRONTEND/PLATFORMS/%s",root,file);
    unsigned char *data=n2_read_file(path,&len);
    if (!data) return NAN;
    N2Tpk tpk=n2_tpk_open(data,len); uint32_t keys[2048];
    int nk=n2_tpk_keys(data,tpk,keys,2048); N2Scene scene={0};
    n2_load_scene(data,len,&scene,keys,nk);
    float plane=NAN;
    for(int pass=0;pass<2 && !isfinite(plane);pass++)for(int i=0;i<scene.count;i++) {
        N2Mesh *m=scene.meshes+i;
        if(strcmp(m->sname,"DISC01") || m->nidx<=0 || (pass==0 && m->texkey!=0xeb977660u))continue;
        float lo=1e30f,hi=-1e30f;
        for(int j=0;j<m->nidx;j++)if(m->idx[j]<m->nverts) {
            float z=m->verts[(size_t)m->idx[j]*5+2]; lo=fminf(lo,z);hi=fmaxf(hi,z);
        }
        if(hi>=lo && hi-lo<.01f) {plane=hi;break;}
        if(pass==0)break;
    }
    n2_free_scene(&scene);free(tpk.blk);free(data);return plane;
}

int main(int argc, char **argv) {
    if (argc != 3 || (strcmp(argv[2],"before") && strcmp(argv[2],"after"))) return 2;
    int after=!strcmp(argv[2],"after");
    char names[64][64]; int selected = 0;
    int count = res_list_cars(argv[1], names, 64, "", &selected);
    long glen = 0; unsigned char *global = load_global_car_data(argv[1], &glen);
    const char *modes[]={"lot","garage","select","audio","megalo","paint","parts","perf","career-garage"};
    const char *rooms[]={"CarLot01.BIN","Showroom.BIN","Showroom.BIN","AudioShop01.BIN",
        "MegaloShop01.BIN","PaintShop01.BIN","PartsShop01.BIN","PerfShop01.BIN","Crib01.BIN"};
    float planes[9];
    for(int k=0;k<9;k++) {
        planes[k]=showroom_plane(argv[1],rooms[k]);
        if(!isfinite(planes[k])) {fprintf(stderr,"missing platform plane: %s\n",rooms[k]);return 2;}
    }
    if (!count || !global) return 2;
    puts("car,scene,stock,empty_slices,captured,front_left,front_right,rear_left,rear_right");
    int failures = 0;
    for (int i = 0; i < count; i++) {
        char path[1024]; long len = 0, texlen = 0;
        snprintf(path, sizeof path, "%s/CARS/%s/GEOMETRY.BIN", argv[1], names[i]);
        unsigned char *data = n2_read_file(path, &len);
        snprintf(path, sizeof path, "%s/CARS/%s/TEXTURES.BIN", argv[1], names[i]);
        unsigned char *tex = n2_read_file(path, &texlen);
        if (!data || !tex) { fprintf(stderr, "missing geometry or textures: %s\n", names[i]); return 1; }
        uint32_t keys[512]; int nkeys = n2_car_tex_keys(tex, texlen, keys, 512);
        N2Scene scene = {0}; N2CarConfig cfg = {0};
        if (n2_load_car(data, len, &scene, keys, nkeys, &cfg) <= 0) return 1;
        int stock = n2_car_prepare_wheels(&scene), empty = 0;
        if (stock < 0) { fprintf(stderr, "no stock wheel: %s\n", names[i]); return 1; }
        for (int j = 0; j < scene.count; j++) {
            N2Mesh *m = &scene.meshes[j];
            if (m->car_mount == N2_MOUNT_WHEEL && m->tierid == scene.meshes[stock].tierid &&
                (!m->verts || !m->idx || m->nverts <= 0 || m->nidx <= 0)) empty++;
        }
        N2CarProfile profile;
        n2_car_profile(&scene, names[i], WHEEL_SEED_FRONTF, WHEEL_SEED_REARF,
                       WHEEL_SEED_TRACKF, n2_car_brake_radius(data, 0, len), &profile);
        VehicleWheelConfig wc = wheel_config_for(names[i], &profile, global, glen, NULL);
        /* Fixed installed-data vectors also check that the render fit keeps
           physical radius data without using it to resize the mesh. */
        static const struct { const char *name; float front, rear, mount; } cases[]={
            {"COROLLA",.265f,.334f,.275f}, {"350Z",.3284f,.3334f,.17072f},
            {"HUMMER",.4154f,.4364f,.02438f}, {"G35",.32985f,.33885f,.14632f}
        };
        for(unsigned t=0;t<sizeof cases/sizeof cases[0];t++)if(!strcmp(names[i],cases[t].name)) {
            if(!wc.fitted_valid)failures++;
            for(int k=0;k<4;k++) {
                float radius=k<2?cases[t].front:cases[t].rear;
                if(fabsf(wc.fitted_radius[k]-radius)>1e-5f ||
                   fabsf(wc.fitted_mount_z[k]-cases[t].mount)>1e-5f ||
                   wc.visual_radius_scale[k]!=1.f || wc.visual_width_scale[k]!=1.f)failures++;
            }
        }
        float original[4][16], brakes[4][16];
        ai_wheel_matrices(&wc, 1, 0, 0, NULL, original, brakes);
        float low=fe_showroom_tyre_lowest(&scene,stock,(const float (*)[16])original);
        FeShowroomStance stance=fe_showroom_stance(0,profile.ride,0,low);
        for(int mode=0;mode<9;mode++) {
            int eclipse=!strcmp(names[i],"ECLIPSE"), rsx=!strcmp(names[i],"RSX");
            int captured=mode!=0 && (eclipse || (rsx && mode==2));
            float wheels[4][16],rot[16],tmp[16];memcpy(wheels,original,sizeof wheels);
            float ride=stance.wheels,origin=0;
            if(mode!=2 || captured) {
                mat_rotz(captured && mode==2?.523567f:30.f*3.14159265358979323846f/180.f,rot);
                for(int k=0;k<2;k++) {
                    mat_mul(rot,original[k],tmp); memcpy(tmp+12,original[k]+12,4*sizeof(float));
                    memcpy(wheels[k],tmp,sizeof tmp);
                }
            }
            if(captured && eclipse) {origin=-planes[mode];ride=.4784f;wheels[0][14]=wheels[1][14]=.01f;wheels[2][14]=wheels[3][14]=0;}
            if(after && wc.fitted_valid) {
                origin=0;
                ride=fe_showroom_fitted_body_z(wc.fitted_radius,wc.fitted_mount_z)-planes[mode];
                for(int k=0;k<4;k++)wheels[k][14]=wc.fitted_mount_z[k];
            }
            float corner[4]={1e30f,1e30f,1e30f,1e30f};
            for(int j=0;j<scene.count;j++) {
                N2Mesh *m=&scene.meshes[j];
                if(m->car_mount!=N2_MOUNT_WHEEL || m->tierid!=scene.meshes[stock].tierid || !m->verts || !m->idx)continue;
                for(int v=0;v<m->nidx;v++) {
                    if(m->idx[v]>=m->nverts)return 1;
                    const float *p=m->verts+(size_t)m->idx[v]*5;
                    for(int k=0;k<4;k++) {
                        float z=wheels[k][2]*p[0]+wheels[k][6]*p[1]+wheels[k][10]*p[2]+wheels[k][14];
                        if(z<corner[k])corner[k]=z;
                    }
                }
            }
            printf("%s,%s,%d,%d,%d,%.6f,%.6f,%.6f,%.6f\n",names[i],modes[mode],stock,empty,captured,
                   corner[0]+ride+origin,corner[1]+ride+origin,corner[2]+ride+origin,corner[3]+ride+origin);
            if(after && wc.fitted_valid)for(int k=0;k<4;k++) {
                if(wc.visual_radius_scale[k]!=1.f || wc.visual_width_scale[k]!=1.f ||
                   wheels[k][14]!=wc.fitted_mount_z[k])failures++;
            }
        }
        n2_free_scene(&scene); free(data); free(tex);
    }
    free(global);
    return failures ? 1 : 0;
}
