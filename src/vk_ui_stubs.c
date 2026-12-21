/* Legacy no-op GL UI entry points. The Vulkan game now uses ugui_rhi.c and
 * the debug overlay's RHI renderer, so this file is not part of that build. */
#include "ugui/ugui_gl.h"

UgGL *ug_gl_create(void) { return NULL; }

void ug_gl_destroy(UgGL *g) { (void)g; }

void ug_gl_render(UgGL *g, const UgCanvas *cv, int win_w, int win_h) {
    (void)g; (void)cv; (void)win_w; (void)win_h;
}

void ug_gl_render_overlay(UgGL *g, const UgCanvas *cv, int win_w, int win_h) {
    (void)g; (void)cv; (void)win_w; (void)win_h;
}

void ug_gl_set_texlib(UgGL *g, UgTexLib *lib) { (void)g; (void)lib; }

void ug_gl_forget_texture(UgGL *g, int index) { (void)g; (void)index; }

int ug_gl_errors(const char *tag) { (void)tag; return 0; }
