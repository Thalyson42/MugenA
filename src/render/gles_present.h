#ifndef MUGEN_GLES_PRESENT_H
#define MUGEN_GLES_PRESENT_H

/*
 * GLES presentation of the software screen buffer (Android, P7 milestone M7.1, D-052). Plain C types only: the file
 * that implements this (gles_present.c) includes the GLES headers, which must not share a translation unit with the
 * engine's desktop-GL stub header (src/platform/stubs/GL/gl.h).
 */

/* Compiles the shader, makes the texture and the quad in the current GL context. 1 on success, 0 on failure (GlesPresent_Error). */
int GlesPresent_Init(void);

/* Releases the GL objects (the context belongs to SDL). */
void GlesPresent_Deinit(void);

/*
 * Draws a w x h RGB565 image (pitch in bytes) to the window, centred with black bars so that the aspect ratio is kept,
 * and does NOT swap buffers. 1 on success, 0 on failure.
 */
int GlesPresent_Frame(const void *pixels, int pitch, int w, int h);

/* "GL_VERSION | GL_RENDERER | GLSL | window WxH" of the current context, for the log. Valid after GlesPresent_Init. */
const char *GlesPresent_Info(void);

/* The last error text (shader log, missing entry point...). */
const char *GlesPresent_Error(void);

#endif
