/* platform_ios.h - hooks for the iOS/iPadOS build (N2_IOS). On every other
 * build the macros below compile to nothing. Implementation: ios/platform_ios.c. */
#ifndef PLATFORM_IOS_H
#define PLATFORM_IOS_H

#if defined(N2_IOS) && !defined(N2_GLES)
#error "N2_IOS requires N2_GLES"
#endif

#ifdef N2_IOS
#include <SDL.h>
#ifdef __cplusplus
extern "C" {
#endif
int  n2_ios_startup(int *pargc, char ***pargv);   /* nonzero: exit with failure */
void n2_ios_frame_gate(void);                     /* blocks while backgrounded */
int  n2_ios_take_resume(void);                    /* first frame back, once per suspension */
/* Attach the SDL window to its scene after the GL context exists. */
void n2_ios_window_ready(SDL_Window *win);
#ifdef __cplusplus
}
#endif
#define N2_IOS_STARTUP_OR_FAIL(pa, pv) { if (n2_ios_startup((pa), (pv))) return 1; }   /* nothing elsewhere */
#define N2_IOS_FRAME_GATE()     n2_ios_frame_gate()
#define N2_IOS_TAKE_RESUME()    n2_ios_take_resume()
#define N2_IOS_WINDOW_FLAGS     (SDL_WINDOW_BORDERLESS | SDL_WINDOW_ALLOW_HIGHDPI)   /* pixel resolution */
#define N2_IOS_AFTER_GL(win)    n2_ios_window_ready(win)
#else
#define N2_IOS_STARTUP_OR_FAIL(pa, pv)
#define N2_IOS_FRAME_GATE()     ((void)0)
#define N2_IOS_TAKE_RESUME()    0
#define N2_IOS_WINDOW_FLAGS     0
#define N2_IOS_AFTER_GL(win)    ((void)(win))
#endif

#endif
