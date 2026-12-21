# Vulkan and GL parity

## Showroom depth and clear investigation

The 256×256 `tools/vk_gl_scene_capture.c` showroom fixture, using the installed
350Z and showroom assets, differs at 1,377 of 65,536 RGB pixels between GL and
Vulkan. Measured per pixel as the largest absolute 8-bit channel difference,
1,264 differ by one level and 113 by more than one; the maximum is 31. The
greater-than-one pixels span x=0–197, y=33–178 in the saved PNG.

On Mesa llvmpipe, the default Vulkan D24S8 capture and the forced D32S8
capture (`RHI_VK_DEPTH_FORMAT=d32s8`) are byte-identical across all 65,536
pixels, including all 113 larger differences. GL requests 24-bit window depth;
Vulkan prefers D24S8 when supported. The showroom issues the same main clear
to both backends: RGBA `(0.005, 0.005, 0.006, 1)` and depth `1`, with stencil
zero. The GL and Vulkan clear implementations pass those values through.
These observations do not identify a depth-format or clear-value fix for the
remaining pixels; their cause remains unisolated. The D32 comparison tests this
fixture and driver only, not every depth-sensitive scene or device.

Reproduce after `source ../env.sh` with `make build/vk_gl_scene_gl
build/vk_gl_scene_vk`, then run each binary as `OUTPUT.png showroom
"$OPENUG2_DATA"`; repeat the Vulkan capture with the depth override above.
Compare RGB pixels using the maximum absolute channel difference per pixel.
