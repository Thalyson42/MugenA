#ifndef MUGEN_VK_CORE_H
#define MUGEN_VK_CORE_H

/*
 * The Vulkan side of the Android GPU renderer (P8, D-054): loader, instance, surface, device, swapchain, render pass and the
 * per-frame synchronisation. Plain C types only (the engine-facing half is renderer_vulkan.c); the Vulkan headers are the
 * NDK's, with VK_NO_PROTOTYPES: every function is taken from libvulkan.so with dlopen/dlsym (never from the SDL shims, D-053).
 *
 * The window is the SDL2 window that sdl12-compat creates with SDL_WINDOW_VULKAN when Mugen_CompatVulkan is set (the MUGEN-ANDROID
 * patch of D-054); the surface and the instance extension list come from the Mugen_CompatVulkan* exports of that library.
 */

#if defined(MUGEN_PLATFORM_ANDROID)

/* Before the window exists: can this device run the renderer (libvulkan.so, an instance with the Android surface extensions, a
 * physical device with a graphics queue and VK_KHR_swapchain)? 1 = yes; 0 = no, VkCore_Error() says why. Creates nothing that stays. */
int VkCore_Probe(void);

/* After SDL_SetVideoMode: instance, surface, device, swapchain, render pass, sync objects. 1 on success; 0 otherwise (everything is
 * released again, VkCore_Error() says why). */
int VkCore_Init(void);
void VkCore_Deinit(void);

/* The window size or orientation changed: the swapchain is rebuilt at the next frame. */
void VkCore_Resized(void);

/* One frame: the w x h RGB565 screen buffer (pitch in bytes; NULL: only clear) is copied through a staging buffer into a texture and drawn
 * as a quad, letterboxed in the window (nearest filtering, black bars), then presented. 1 = ok (or nothing to do: window hidden,
 * swapchain being rebuilt); 0 = a Vulkan error (VkCore_Error()). */
int VkCore_FrameScreen(const void *pixels, int pitch, int w, int h);

const char *VkCore_Error(void);
const char *VkCore_Info(void);                  /* instance, device, validation: one line, after VkCore_Init */
unsigned int VkCore_ValidationErrors(void);     /* validation-layer messages of severity error seen so far */

#endif

#endif
