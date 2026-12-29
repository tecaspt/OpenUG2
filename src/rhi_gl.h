/* rhi_gl.h - GL backend internals shared with code that still issues GL calls
 * directly during the migration to rhi.h. Not part of the backend-neutral
 * interface: only GL-specific code may include it. */
#ifndef RHI_GL_H
#define RHI_GL_H

#include "rhi.h"
#include "rhi_gl_state.h"   /* GL headers */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef N2_GLES
/* Arm the selected target before its first clear. The sampled handle is owned
 * by that target and readable only while it remains selected. */
int rhi_gl_scene_depth_samples(int samples);   /* the sample count, up to samples, whose depth can be read; samples when none can */
int rhi_gl_scene_depth_prepare(RhiSceneTarget target);
RhiTexture rhi_gl_scene_depth_read(int width, int height);
#ifdef RHI_GL_DEPTH_TEST
void rhi_gl_scene_depth_test_fault(int fault);
#endif
#endif

/* GL buffer object name behind a handle; 0 for {0} or a destroyed handle. */
GLuint rhi_gl_buffer_name(RhiBuffer buf);

/* GL texture object name behind a handle; 0 for {0} or a destroyed handle.
 * GL 2.1 / ES 2.0 have no sampler objects, so a texture's sampler is applied
 * as texture parameters (only the ones that change). Texture work binds on
 * unit RHI_TEXTURE_SLOTS, which rhi_cmd_bind_texture does not use, and leaves
 * the caller's active unit and its bindings alone. */
GLuint rhi_gl_texture_name(RhiTexture tex);

/* GL program object behind a shader; 0 for {0} or a destroyed handle. Until
 * parameter blocks and pipelines are part of rhi.h, draw code looks up uniform
 * locations and calls glUseProgram on it. */
GLuint rhi_gl_shader_program(RhiShader shader);

/* Uploads the parameter fields of the current program's shader that changed
 * since its last upload (glUniform* only for those). Draw code calls it right
 * before each glDraw* until draws go through rhi.h. */
void rhi_gl_flush_params(void);

/* Pipelines are applied through the state tracker, field by field, every time
 * they are bound, so code that still changes GL state directly stays correct
 * around them. With blending (or the depth test) off, the blend factors (or
 * the depth function) are left as they are: they change no pixels, and code
 * that still enables blending directly may rely on the factors set before. */

#ifdef __cplusplus
}
#endif
#endif /* RHI_GL_H */
