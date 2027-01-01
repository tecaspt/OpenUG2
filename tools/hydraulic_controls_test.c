#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "hydraulic_controls.h"

static void virtual_pad(void) {
    CxInput *c=calloc(1,sizeof *c); assert(c);
    assert(SDL_Init(SDL_INIT_JOYSTICK)==0);
    int slot=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_WHEEL,2,8,0);
    assert(slot>=0);
    SDL_Joystick *j=SDL_JoystickOpen(slot); assert(j);
    c->joy[0]=j;
    CbPad *p=&c->b.pad[0]; p->present=1;
    p->dev.binding[3]=CB_ACT_HYD_PRESSURE;
    p->dev.assigned[CB_ROLE_STEER]=p->dev.assigned[CB_ROLE_COMBINED]=1;
    p->dev.dir[CB_ROLE_STEER]=1;
    p->dev.dir[CB_ROLE_COMBINED]=-1;
    p->dev.axis[CB_ROLE_COMBINED]=4;
    p->dev.combined_mode=1;
    assert(!SDL_JoystickSetVirtualAxis(j,0,-32768));
    assert(!SDL_JoystickSetVirtualAxis(j,1,-32768));
    assert(!SDL_JoystickSetVirtualButton(j,3,1));
    SDL_JoystickUpdate();
    HydraulicBindings b=hydraulic_bindings(c,NULL,CX_SRC_PAD(0));
    assert(b.pressure && b.steering==2 && b.combined==253);
    b=hydraulic_bindings(c,NULL,CX_SRC_ALL & ~CX_SRC_PAD(0));
    assert(!b.pressure && b.steering==128 && b.combined==128);
    p->dev.combined_mode=0;
    assert(!SDL_JoystickSetVirtualAxis(j,0,32767));
    assert(!SDL_JoystickSetVirtualButton(j,3,0));
    SDL_JoystickUpdate();
    b=hydraulic_bindings(c,NULL,CX_SRC_PAD(0));
    assert(!b.pressure && b.steering==254 && b.combined==128);
    SDL_JoystickClose(j);
    c->joy[0]=NULL; p->present=0;
    assert(!SDL_JoystickDetachVirtual(slot));
    b=hydraulic_bindings(c,NULL,CX_SRC_PAD(0));
    assert(!b.pressure && b.steering==128 && b.combined==128);
    SDL_Quit(); free(c);
}

int main(void) {
    virtual_pad();
    CxInput *c=calloc(1,sizeof *c); assert(c);
    cb_bindings_defaults(&c->b);
    Uint8 keys[SDL_NUM_SCANCODES]={0}; int key[2];
    const int mode[]={SDL_SCANCODE_H,SDL_SCANCODE_Y,SDL_SCANCODE_J,SDL_SCANCODE_U};
    for (int i=0;i<4;i++) {
        keys[mode[i]]=1;
        HydraulicBindings k=hydraulic_bindings(c,keys,CX_SRC_KEYBOARD);
        assert(k.pressure==(i<2) && k.bounce==(i>=2));
        keys[mode[i]]=0;
    }
    keys[SDL_SCANCODE_W]=keys[SDL_SCANCODE_A]=1;
    HydraulicBindings direction=hydraulic_bindings(c,keys,CX_SRC_KEYBOARD);
    assert(direction.throttle && direction.left && !direction.brake && !direction.right);
    keys[SDL_SCANCODE_DOWN]=keys[SDL_SCANCODE_RIGHT]=1;
    direction=hydraulic_bindings(c,keys,CX_SRC_KEYBOARD);
    assert(direction.throttle && direction.left && direction.brake && direction.right);
    memset(keys,0,sizeof keys);
    int n=cb_kb_keys(&c->b.kb,CB_ACT_THROTTLE,key);
    assert(n>0); keys[key[0]]=1;
    HydraulicBindings b=hydraulic_bindings(c,keys,CX_SRC_KEYBOARD);
    assert(b.throttle && b.steering==128 && b.combined==128);
    assert(!hydraulic_bindings(c,keys,CX_SRC_PAD(0)).throttle);
    keys[key[0]]=0;
    cb_kb_capture(&c->b.kb,CB_ACT_THROTTLE,0,SDL_SCANCODE_F8);
    keys[SDL_SCANCODE_F8]=1;
    assert(hydraulic_bindings(c,keys,CX_SRC_KEYBOARD).throttle);
    keys[SDL_SCANCODE_F8]=0;
    assert(cx_fake_pads(c,2)==2);
    cx_synth_set(c,1,CB_ACT_HYD_BOUNCE,1);
    cx_synth_set(c,2,CB_ACT_BRAKE,1);
    b=hydraulic_bindings(c,keys,CX_SRC_PAD(0));
    assert(b.bounce && !b.brake && b.steering==128 && b.combined==128);
    b=hydraulic_bindings(c,keys,CX_SRC_PAD(1)); assert(!b.bounce && b.brake);
    CbPad *p=&c->b.pad[0]; p->info.std=1; p->info.std_ctl[CB_STD_R3]=7;
    p->dev.binding[7]=CB_ACT_HYD_PRESSURE;
    assert(hydraulic_r3_bound(c,CX_SRC_PAD(0)));
    assert(!hydraulic_r3_bound(c,CX_SRC_PAD(1)));
    p->dev.binding[7]=CB_ACT_HYD_BOUNCE; assert(hydraulic_r3_bound(c,CX_SRC_PAD(0)));
    p->dev.binding[7]=CB_ACT_THROTTLE; assert(!hydraulic_r3_bound(c,CX_SRC_PAD(0)));
    p->info.std_ctl[CB_STD_R3]=-1; assert(!hydraulic_r3_bound(c,CX_SRC_PAD(0)));
    p->info.std_ctl[CB_STD_R3]=32; assert(!hydraulic_r3_bound(c,CX_SRC_PAD(0)));
    p->info.std_ctl[CB_STD_R3]=7; p->dev.binding[7]=CB_ACT_HYD_BOUNCE;
    p->present=0; assert(!hydraulic_r3_bound(c,CX_SRC_PAD(0)));
    free(c); puts("hydraulic controls passed"); return 0;
}
