/*
 * Vulkan core of the Android GPU renderer (P8, D-054): see vk_core.h. V8.1: instance, surface, device, swapchain, render pass,
 * command buffers and the per-frame sync, enough to clear the window every frame. The later milestones add pipelines, textures
 * and the draw operations on top of this state.
 *
 * Rules kept from the GLES layer (D-053): the Vulkan entry points come from libvulkan.so by dlsym, held in pointers of this
 * file (VK_NO_PROTOTYPES), so nothing resolves to a shim; no engine header besides the platform one (the Vulkan and the
 * engine's desktop-GL headers must not share a translation unit).
 *
 * Android specifics handled here:
 *  - vkQueuePresentKHR / vkAcquireNextImageKHR answer VK_SUBOPTIMAL_KHR on every frame while the display is rotated against the
 *    swapchain's pre-transform; that is NOT a reason to rebuild (it would rebuild every frame), only OUT_OF_DATE and SURFACE_LOST are.
 *  - when the app comes back from the background the native window is a new one: SURFACE_LOST rebuilds the VkSurfaceKHR too.
 */
#if defined(MUGEN_PLATFORM_ANDROID)

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/platform.h"
#include "render/vk_core.h"

void MUGEN_CDECL Log_Printf(const char *fmt, ...);

/* libSDL.so (sdl12-compat, MUGEN-ANDROID patch of D-054) */
void *Mugen_CompatVulkanGetProcAddr(void);
int Mugen_CompatVulkanExtensions(unsigned int *count, const char **names);
int Mugen_CompatVulkanCreateSurface(void *instance, uint64_t *surface);
void Mugen_CompatVulkanDrawableSize(int *w, int *h);

#define VKC_FRAMES 2            /* frames in flight */
#define VKC_MAX_IMAGES 8
#define VKC_MAX_EXT 12
#define VKC_VALIDATION_LAYER "VK_LAYER_KHRONOS_validation"

/* ---- entry points ---- */

#define VKC_GLOBAL_FUNCS(X) \
    X(vkCreateInstance) \
    X(vkEnumerateInstanceExtensionProperties) \
    X(vkEnumerateInstanceLayerProperties)

#define VKC_INSTANCE_FUNCS(X) \
    X(vkDestroyInstance) \
    X(vkEnumeratePhysicalDevices) \
    X(vkGetPhysicalDeviceProperties) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) \
    X(vkEnumerateDeviceExtensionProperties) \
    X(vkCreateDevice) \
    X(vkGetDeviceProcAddr) \
    X(vkDestroySurfaceKHR) \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR) \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR)

#define VKC_DEVICE_FUNCS(X) \
    X(vkDestroyDevice) \
    X(vkGetDeviceQueue) \
    X(vkDeviceWaitIdle) \
    X(vkCreateSwapchainKHR) \
    X(vkDestroySwapchainKHR) \
    X(vkGetSwapchainImagesKHR) \
    X(vkAcquireNextImageKHR) \
    X(vkQueuePresentKHR) \
    X(vkQueueSubmit) \
    X(vkCreateImageView) \
    X(vkDestroyImageView) \
    X(vkCreateRenderPass) \
    X(vkDestroyRenderPass) \
    X(vkCreateFramebuffer) \
    X(vkDestroyFramebuffer) \
    X(vkCreateCommandPool) \
    X(vkDestroyCommandPool) \
    X(vkAllocateCommandBuffers) \
    X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) \
    X(vkResetCommandBuffer) \
    X(vkCmdBeginRenderPass) \
    X(vkCmdEndRenderPass) \
    X(vkCreateSemaphore) \
    X(vkDestroySemaphore) \
    X(vkCreateFence) \
    X(vkDestroyFence) \
    X(vkWaitForFences) \
    X(vkResetFences)

#define VKC_DECLARE(name) static PFN_##name name;
VKC_GLOBAL_FUNCS(VKC_DECLARE)
VKC_INSTANCE_FUNCS(VKC_DECLARE)
VKC_DEVICE_FUNCS(VKC_DECLARE)
static PFN_vkGetInstanceProcAddr s_getInstanceProcAddr;
static PFN_vkCreateDebugUtilsMessengerEXT s_createMessenger;       /* optional */
static PFN_vkDestroyDebugUtilsMessengerEXT s_destroyMessenger;     /* optional */

/* ---- state ---- */

static struct VkCoreState {
    void *lib;
    VkInstance instance;
    VkDebugUtilsMessengerEXT messenger;
    VkSurfaceKHR surface;
    VkPhysicalDevice phys;
    VkPhysicalDeviceProperties props;
    uint32_t family;
    VkDevice device;
    VkQueue queue;

    VkSwapchainKHR swapchain;
    VkSurfaceFormatKHR sfmt;
    VkExtent2D extent;
    uint32_t imageCount;
    VkImage images[VKC_MAX_IMAGES];
    VkImageView views[VKC_MAX_IMAGES];
    VkFramebuffer fbs[VKC_MAX_IMAGES];
    VkSemaphore renderDone[VKC_MAX_IMAGES];     /* one per swapchain image (signalled by the submit, waited by the present) */
    VkRenderPass renderPass;
    VkFormat renderPassFormat;

    VkCommandPool pool;
    VkCommandBuffer cmd[VKC_FRAMES];
    VkSemaphore imageAvailable[VKC_FRAMES];
    VkFence inFlight[VKC_FRAMES];
    uint32_t frame;

    int validation;                 /* the validation layer is on */
    int needRecreate;               /* OUT_OF_DATE / resized: rebuild the swapchain at the next frame */
    int surfaceLost;                /* SURFACE_LOST: the VkSurfaceKHR is gone with the native window */
    int suboptimalLogged;
    unsigned long frames;
    unsigned long retryAt;          /* frame count before which a failed rebuild is not tried again */
    unsigned int errorsLogged;
} V;

static unsigned int s_validationErrors;
static unsigned int s_validationLogged;
static char s_error[320];
static char s_info[480];

/* ---- helpers ---- */

static const char *ResultName(VkResult r)
{
    switch (r) {
    case VK_SUCCESS: return "VK_SUCCESS";
    case VK_NOT_READY: return "VK_NOT_READY";
    case VK_TIMEOUT: return "VK_TIMEOUT";
    case VK_INCOMPLETE: return "VK_INCOMPLETE";
    case VK_SUBOPTIMAL_KHR: return "VK_SUBOPTIMAL_KHR";
    case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
    case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
    case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
    case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
    case VK_ERROR_MEMORY_MAP_FAILED: return "VK_ERROR_MEMORY_MAP_FAILED";
    case VK_ERROR_LAYER_NOT_PRESENT: return "VK_ERROR_LAYER_NOT_PRESENT";
    case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
    case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
    case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
    case VK_ERROR_TOO_MANY_OBJECTS: return "VK_ERROR_TOO_MANY_OBJECTS";
    case VK_ERROR_FORMAT_NOT_SUPPORTED: return "VK_ERROR_FORMAT_NOT_SUPPORTED";
    case VK_ERROR_SURFACE_LOST_KHR: return "VK_ERROR_SURFACE_LOST_KHR";
    case VK_ERROR_NATIVE_WINDOW_IN_USE_KHR: return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
    case VK_ERROR_OUT_OF_DATE_KHR: return "VK_ERROR_OUT_OF_DATE_KHR";
    default: return "VK_ERROR_?";
    }
}

static const char *FormatName(VkFormat f)
{
    switch (f) {
    case VK_FORMAT_B8G8R8A8_UNORM: return "B8G8R8A8_UNORM";
    case VK_FORMAT_R8G8B8A8_UNORM: return "R8G8B8A8_UNORM";
    case VK_FORMAT_B8G8R8A8_SRGB: return "B8G8R8A8_SRGB";
    case VK_FORMAT_R8G8B8A8_SRGB: return "R8G8B8A8_SRGB";
    case VK_FORMAT_R5G6B5_UNORM_PACK16: return "R5G6B5_UNORM";
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32: return "A2B10G10R10_UNORM";
    default: return "other";
    }
}

static const char *PresentModeName(VkPresentModeKHR m)
{
    switch (m) {
    case VK_PRESENT_MODE_IMMEDIATE_KHR: return "IMMEDIATE";
    case VK_PRESENT_MODE_MAILBOX_KHR: return "MAILBOX";
    case VK_PRESENT_MODE_FIFO_KHR: return "FIFO";
    case VK_PRESENT_MODE_FIFO_RELAXED_KHR: return "FIFO_RELAXED";
    default: return "other";
    }
}

static const char *DeviceTypeName(VkPhysicalDeviceType t)
{
    switch (t) {
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return "integrated";
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return "discrete";
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return "virtual";
    case VK_PHYSICAL_DEVICE_TYPE_CPU: return "cpu";
    default: return "other";
    }
}

static void SetError(const char *what, const char *detail)
{
    snprintf(s_error, sizeof(s_error), "%s%s%s", what, detail != NULL ? ": " : "", detail != NULL ? detail : "");
}

static int FailVk(const char *what, VkResult r)
{
    snprintf(s_error, sizeof(s_error), "%s: %s (%d)", what, ResultName(r), (int)r);
    return 0;
}

/* ---- loader ---- */

static int LoadLoader(void)
{
    if (s_getInstanceProcAddr != NULL) {
        return 1;
    }
    V.lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (V.lib == NULL) {
        SetError("libvulkan.so", dlerror());
        return 0;
    }
    s_getInstanceProcAddr = (PFN_vkGetInstanceProcAddr)dlsym(V.lib, "vkGetInstanceProcAddr");
    if (s_getInstanceProcAddr == NULL) {
        SetError("libvulkan.so", "no vkGetInstanceProcAddr");
        return 0;
    }
#define VKC_LOAD_GLOBAL(name) \
    name = (PFN_##name)s_getInstanceProcAddr(VK_NULL_HANDLE, #name); \
    if (name == NULL) { SetError("libvulkan.so: missing", #name); s_getInstanceProcAddr = NULL; return 0; }
    VKC_GLOBAL_FUNCS(VKC_LOAD_GLOBAL)
#undef VKC_LOAD_GLOBAL
    return 1;
}

static int LoadInstanceFunctions(VkInstance instance)
{
#define VKC_LOAD_INSTANCE(name) \
    name = (PFN_##name)s_getInstanceProcAddr(instance, #name); \
    if (name == NULL) { SetError("missing instance function", #name); return 0; }
    VKC_INSTANCE_FUNCS(VKC_LOAD_INSTANCE)
#undef VKC_LOAD_INSTANCE
    s_createMessenger = (PFN_vkCreateDebugUtilsMessengerEXT)s_getInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT");
    s_destroyMessenger = (PFN_vkDestroyDebugUtilsMessengerEXT)s_getInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT");
    return 1;
}

static int LoadDeviceFunctions(VkDevice device)
{
#define VKC_LOAD_DEVICE(name) \
    name = (PFN_##name)vkGetDeviceProcAddr(device, #name); \
    if (name == NULL) { SetError("missing device function", #name); return 0; }
    VKC_DEVICE_FUNCS(VKC_LOAD_DEVICE)
#undef VKC_LOAD_DEVICE
    return 1;
}

/* ---- validation ---- */

static VKAPI_ATTR VkBool32 VKAPI_CALL DebugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                    VkDebugUtilsMessageTypeFlagsEXT types,
                                                    const VkDebugUtilsMessengerCallbackDataEXT *data, void *user)
{
    const char *kind = (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ? "ERROR"
                       : (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) ? "warning" : "info";

    (void)types;
    (void)user;
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        s_validationErrors++;
    }
    if (severity < VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        return VK_FALSE;            /* verbose and info: too much */
    }
    if (s_validationLogged++ < 60) {
        Log_Printf("vulkan: validation %s: %s\n", kind, data != NULL && data->pMessage != NULL ? data->pMessage : "(no message)");
    }
    return VK_FALSE;
}

static int HasInstanceLayer(const char *name)
{
    uint32_t n = 0;
    VkLayerProperties *p;
    int found = 0;
    uint32_t i;

    if (vkEnumerateInstanceLayerProperties(&n, NULL) != VK_SUCCESS || n == 0) {
        return 0;
    }
    p = (VkLayerProperties *)calloc(n, sizeof(*p));
    if (p == NULL) {
        return 0;
    }
    if (vkEnumerateInstanceLayerProperties(&n, p) == VK_SUCCESS) {
        for (i = 0; i < n; i++) {
            if (strcmp(p[i].layerName, name) == 0) {
                found = 1;
            }
        }
    }
    free(p);
    return found;
}

static int HasInstanceExtension(const char *name)
{
    uint32_t n = 0;
    VkExtensionProperties *p;
    int found = 0;
    uint32_t i;

    if (vkEnumerateInstanceExtensionProperties(NULL, &n, NULL) != VK_SUCCESS || n == 0) {
        return 0;
    }
    p = (VkExtensionProperties *)calloc(n, sizeof(*p));
    if (p == NULL) {
        return 0;
    }
    if (vkEnumerateInstanceExtensionProperties(NULL, &n, p) == VK_SUCCESS) {
        for (i = 0; i < n; i++) {
            if (strcmp(p[i].extensionName, name) == 0) {
                found = 1;
            }
        }
    }
    free(p);
    return found;
}

static int HasDeviceExtension(VkPhysicalDevice d, const char *name)
{
    uint32_t n = 0;
    VkExtensionProperties *p;
    int found = 0;
    uint32_t i;

    if (vkEnumerateDeviceExtensionProperties(d, NULL, &n, NULL) != VK_SUCCESS || n == 0) {
        return 0;
    }
    p = (VkExtensionProperties *)calloc(n, sizeof(*p));
    if (p == NULL) {
        return 0;
    }
    if (vkEnumerateDeviceExtensionProperties(d, NULL, &n, p) == VK_SUCCESS) {
        for (i = 0; i < n; i++) {
            if (strcmp(p[i].extensionName, name) == 0) {
                found = 1;
            }
        }
    }
    free(p);
    return found;
}

/* ---- instance and device ---- */

static VkResult CreateInstance(const char *const *exts, uint32_t extCount, int validation, VkInstance *out)
{
    VkApplicationInfo app;
    VkInstanceCreateInfo ci;
    const char *layers[1];

    memset(&app, 0, sizeof(app));
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "M.U.G.E.N (Android port)";
    app.applicationVersion = 1;
    app.pEngineName = "mugen-unleashed";
    app.engineVersion = 1;
    app.apiVersion = VK_API_VERSION_1_0;        /* only core 1.0 is used */
    memset(&ci, 0, sizeof(ci));
    ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ci.pApplicationInfo = &app;
    ci.enabledExtensionCount = extCount;
    ci.ppEnabledExtensionNames = exts;
    if (validation) {
        layers[0] = VKC_VALIDATION_LAYER;
        ci.enabledLayerCount = 1;
        ci.ppEnabledLayerNames = layers;
    }
    return vkCreateInstance(&ci, NULL, out);
}

/* The first graphics queue family of d that can present to the surface (any surface when `surface` is null). */
static int FindQueueFamily(VkPhysicalDevice d, VkSurfaceKHR surface, uint32_t *out)
{
    VkQueueFamilyProperties q[16];
    uint32_t n = 16;
    uint32_t i;

    vkGetPhysicalDeviceQueueFamilyProperties(d, &n, q);
    for (i = 0; i < n; i++) {
        VkBool32 present = VK_TRUE;

        if (q[i].queueCount == 0 || !(q[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
            continue;
        }
        if (surface != VK_NULL_HANDLE) {
            present = VK_FALSE;
            if (vkGetPhysicalDeviceSurfaceSupportKHR(d, i, surface, &present) != VK_SUCCESS) {
                present = VK_FALSE;
            }
        }
        if (present) {
            *out = i;
            return 1;
        }
    }
    return 0;
}

static int DeviceScore(const VkPhysicalDeviceProperties *p)
{
    switch (p->deviceType) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return 4;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return 3;
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return 2;
    default: return 1;
    }
}

/* The best usable physical device (graphics + present on `surface` when given, and VK_KHR_swapchain). 0 when none. */
static int PickDevice(VkInstance instance, VkSurfaceKHR surface, VkPhysicalDevice *outDev, uint32_t *outFamily,
                      VkPhysicalDeviceProperties *outProps)
{
    VkPhysicalDevice devs[8];
    uint32_t n = 8;
    uint32_t i;
    int best = 0;
    VkResult r = vkEnumeratePhysicalDevices(instance, &n, devs);

    if (r != VK_SUCCESS && r != VK_INCOMPLETE) {
        return FailVk("vkEnumeratePhysicalDevices", r);
    }
    if (n == 0) {
        SetError("no Vulkan physical device", NULL);
        return 0;
    }
    for (i = 0; i < n; i++) {
        VkPhysicalDeviceProperties props;
        uint32_t family;

        vkGetPhysicalDeviceProperties(devs[i], &props);
        if (!HasDeviceExtension(devs[i], VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
            continue;
        }
        if (!FindQueueFamily(devs[i], surface, &family)) {
            continue;
        }
        if (DeviceScore(&props) > best) {
            best = DeviceScore(&props);
            *outDev = devs[i];
            *outFamily = family;
            *outProps = props;
        }
    }
    if (best == 0) {
        SetError("no Vulkan device with a graphics queue and VK_KHR_swapchain", surface != VK_NULL_HANDLE ? "(for this surface)" : NULL);
        return 0;
    }
    return 1;
}

int VkCore_Probe(void)
{
    static const char *const exts[2] = { "VK_KHR_surface", "VK_KHR_android_surface" };
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice dev;
    VkPhysicalDeviceProperties props;
    uint32_t family;
    VkResult r;
    int ok;

    s_error[0] = 0;
    if (!LoadLoader()) {
        return 0;
    }
    if (!HasInstanceExtension(exts[0]) || !HasInstanceExtension(exts[1])) {
        SetError("the Vulkan loader lacks VK_KHR_surface / VK_KHR_android_surface", NULL);
        return 0;
    }
    r = CreateInstance(exts, 2, 0, &instance);
    if (r != VK_SUCCESS) {
        return FailVk("vkCreateInstance", r);
    }
    ok = LoadInstanceFunctions(instance) && PickDevice(instance, VK_NULL_HANDLE, &dev, &family, &props);
    if (ok) {
        Log_Printf("vulkan: probe ok (device '%s', %s, api %u.%u.%u). ", props.deviceName, DeviceTypeName(props.deviceType),
                   (unsigned)(props.apiVersion >> 22), (unsigned)((props.apiVersion >> 12) & 0x3ff), (unsigned)(props.apiVersion & 0xfff));
    }
    vkDestroyInstance(instance, NULL);
    return ok;
}

/* ---- swapchain ---- */

static void DestroySwapchainObjects(int destroySwapchain)
{
    uint32_t i;

    for (i = 0; i < VKC_MAX_IMAGES; i++) {
        if (V.fbs[i] != VK_NULL_HANDLE) {
            vkDestroyFramebuffer(V.device, V.fbs[i], NULL);
            V.fbs[i] = VK_NULL_HANDLE;
        }
        if (V.views[i] != VK_NULL_HANDLE) {
            vkDestroyImageView(V.device, V.views[i], NULL);
            V.views[i] = VK_NULL_HANDLE;
        }
        if (V.renderDone[i] != VK_NULL_HANDLE) {
            vkDestroySemaphore(V.device, V.renderDone[i], NULL);
            V.renderDone[i] = VK_NULL_HANDLE;
        }
        V.images[i] = VK_NULL_HANDLE;
    }
    V.imageCount = 0;
    if (destroySwapchain && V.swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(V.device, V.swapchain, NULL);
        V.swapchain = VK_NULL_HANDLE;
    }
}

static int CreateRenderPass(VkFormat format)
{
    VkAttachmentDescription att;
    VkAttachmentReference ref;
    VkSubpassDescription sub;
    VkSubpassDependency dep;
    VkRenderPassCreateInfo ci;
    VkResult r;

    if (V.renderPass != VK_NULL_HANDLE && V.renderPassFormat == format) {
        return 1;
    }
    if (V.renderPass != VK_NULL_HANDLE) {
        vkDestroyRenderPass(V.device, V.renderPass, NULL);
        V.renderPass = VK_NULL_HANDLE;
    }
    memset(&att, 0, sizeof(att));
    att.format = format;
    att.samples = VK_SAMPLE_COUNT_1_BIT;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    att.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    ref.attachment = 0;
    ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    memset(&sub, 0, sizeof(sub));
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &ref;
    memset(&dep, 0, sizeof(dep));
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;      /* the acquire semaphore waits at this stage */
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    memset(&ci, 0, sizeof(ci));
    ci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    ci.attachmentCount = 1;
    ci.pAttachments = &att;
    ci.subpassCount = 1;
    ci.pSubpasses = &sub;
    ci.dependencyCount = 1;
    ci.pDependencies = &dep;
    r = vkCreateRenderPass(V.device, &ci, NULL, &V.renderPass);
    if (r != VK_SUCCESS) {
        V.renderPass = VK_NULL_HANDLE;
        return FailVk("vkCreateRenderPass", r);
    }
    V.renderPassFormat = format;
    return 1;
}

/*
 * (Re)creates the swapchain and what hangs on it (views, framebuffers, per-image semaphores) for the current surface.
 * 1 = done; 2 = the window has no size right now (hidden): try again later; 0 = error.
 */
static int CreateSwapchain(void)
{
    VkSurfaceCapabilitiesKHR caps;
    VkSurfaceFormatKHR formats[32];
    VkPresentModeKHR modes[8];
    uint32_t nFormats = 32, nModes = 8;
    VkSwapchainCreateInfoKHR ci;
    VkSwapchainKHR old = V.swapchain;
    VkSwapchainKHR sc = VK_NULL_HANDLE;
    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
    VkSemaphoreCreateInfo sci;
    VkResult r;
    uint32_t i;
    char modeList[96] = "";
    int w = 0, h = 0;

    r = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(V.phys, V.surface, &caps);
    if (r == VK_ERROR_SURFACE_LOST_KHR) {
        V.surfaceLost = 1;
        return FailVk("surface capabilities", r);
    }
    if (r != VK_SUCCESS) {
        return FailVk("vkGetPhysicalDeviceSurfaceCapabilitiesKHR", r);
    }
    if (caps.currentExtent.width != 0xFFFFFFFFu) {
        V.extent = caps.currentExtent;
    } else {
        Mugen_CompatVulkanDrawableSize(&w, &h);
        V.extent.width = (uint32_t)w < caps.minImageExtent.width ? caps.minImageExtent.width
                         : (uint32_t)w > caps.maxImageExtent.width ? caps.maxImageExtent.width : (uint32_t)w;
        V.extent.height = (uint32_t)h < caps.minImageExtent.height ? caps.minImageExtent.height
                          : (uint32_t)h > caps.maxImageExtent.height ? caps.maxImageExtent.height : (uint32_t)h;
    }
    if (V.extent.width == 0 || V.extent.height == 0) {
        return 2;
    }

    r = vkGetPhysicalDeviceSurfaceFormatsKHR(V.phys, V.surface, &nFormats, formats);
    if ((r != VK_SUCCESS && r != VK_INCOMPLETE) || nFormats == 0) {
        return FailVk("vkGetPhysicalDeviceSurfaceFormatsKHR", r);
    }
    V.sfmt = formats[0];
    for (i = 0; i < nFormats; i++) {
        /* UNORM, not sRGB: the colours of the software buffer and of the GLES renderer are written as they are */
        if (formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR &&
            (formats[i].format == VK_FORMAT_B8G8R8A8_UNORM || formats[i].format == VK_FORMAT_R8G8B8A8_UNORM)) {
            V.sfmt = formats[i];
            break;
        }
    }
    r = vkGetPhysicalDeviceSurfacePresentModesKHR(V.phys, V.surface, &nModes, modes);
    if (r != VK_SUCCESS && r != VK_INCOMPLETE) {
        return FailVk("vkGetPhysicalDeviceSurfacePresentModesKHR", r);
    }
    for (i = 0; i < nModes; i++) {
        size_t len = strlen(modeList);
        snprintf(modeList + len, sizeof(modeList) - len, "%s%s", len ? "," : "", PresentModeName(modes[i]));
    }
    /* FIFO (vsync) is the only mode every implementation has; the engine paces itself at 60 Hz on top of it */

    if (!(caps.supportedCompositeAlpha & alpha)) {
        alpha = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR) ? VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR
                : (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR) ? VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR
                : VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
    }
    if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) {
        SetError("swapchain images cannot be colour attachments", NULL);
        return 0;
    }

    memset(&ci, 0, sizeof(ci));
    ci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    ci.surface = V.surface;
    ci.minImageCount = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && ci.minImageCount > caps.maxImageCount) {
        ci.minImageCount = caps.maxImageCount;
    }
    if (ci.minImageCount > VKC_MAX_IMAGES) {
        ci.minImageCount = VKC_MAX_IMAGES;
    }
    ci.imageFormat = V.sfmt.format;
    ci.imageColorSpace = V.sfmt.colorSpace;
    ci.imageExtent = V.extent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    /* IDENTITY: the compositor rotates for us (pre-rotation is a later optimisation, see D-054). Android always lists it. */
    ci.preTransform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                                                                                         : caps.currentTransform;
    ci.compositeAlpha = alpha;
    ci.presentMode = mode;
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = old;

    /* The views, framebuffers and semaphores of the old images go first (the device is idle: the caller waited). */
    DestroySwapchainObjects(0);
    r = vkCreateSwapchainKHR(V.device, &ci, NULL, &sc);
    if (old != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(V.device, old, NULL);
        V.swapchain = VK_NULL_HANDLE;
    }
    if (r != VK_SUCCESS) {
        if (r == VK_ERROR_SURFACE_LOST_KHR) {
            V.surfaceLost = 1;
        }
        return FailVk("vkCreateSwapchainKHR", r);
    }
    V.swapchain = sc;

    V.imageCount = VKC_MAX_IMAGES;
    r = vkGetSwapchainImagesKHR(V.device, V.swapchain, &V.imageCount, V.images);
    if ((r != VK_SUCCESS && r != VK_INCOMPLETE) || V.imageCount == 0) {
        V.imageCount = 0;
        return FailVk("vkGetSwapchainImagesKHR", r);
    }
    if (!CreateRenderPass(V.sfmt.format)) {
        return 0;
    }
    memset(&sci, 0, sizeof(sci));
    sci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    for (i = 0; i < V.imageCount; i++) {
        VkImageViewCreateInfo vi;
        VkFramebufferCreateInfo fi;

        memset(&vi, 0, sizeof(vi));
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = V.images[i];
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = V.sfmt.format;
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        vi.subresourceRange.levelCount = 1;
        vi.subresourceRange.layerCount = 1;
        r = vkCreateImageView(V.device, &vi, NULL, &V.views[i]);
        if (r != VK_SUCCESS) {
            V.views[i] = VK_NULL_HANDLE;
            return FailVk("vkCreateImageView", r);
        }
        memset(&fi, 0, sizeof(fi));
        fi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fi.renderPass = V.renderPass;
        fi.attachmentCount = 1;
        fi.pAttachments = &V.views[i];
        fi.width = V.extent.width;
        fi.height = V.extent.height;
        fi.layers = 1;
        r = vkCreateFramebuffer(V.device, &fi, NULL, &V.fbs[i]);
        if (r != VK_SUCCESS) {
            V.fbs[i] = VK_NULL_HANDLE;
            return FailVk("vkCreateFramebuffer", r);
        }
        r = vkCreateSemaphore(V.device, &sci, NULL, &V.renderDone[i]);
        if (r != VK_SUCCESS) {
            V.renderDone[i] = VK_NULL_HANDLE;
            return FailVk("vkCreateSemaphore", r);
        }
    }
    Log_Printf("vulkan: swapchain %ux%u %s %u images, present %s of [%s], transform current 0x%x pre 0x%x, alpha 0x%x. ",
               (unsigned)V.extent.width, (unsigned)V.extent.height, FormatName(V.sfmt.format), (unsigned)V.imageCount,
               PresentModeName(mode), modeList, (unsigned)caps.currentTransform, (unsigned)ci.preTransform, (unsigned)alpha);
    return 1;
}

/* Surface lost (the native window went away and came back): a new VkSurfaceKHR for the window SDL has now. */
static int RecreateSurface(void)
{
    uint64_t handle = 0;
    VkBool32 present = VK_FALSE;

    DestroySwapchainObjects(1);
    if (V.surface != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(V.instance, V.surface, NULL);
        V.surface = VK_NULL_HANDLE;
    }
    if (!Mugen_CompatVulkanCreateSurface(V.instance, &handle)) {
        SetError("SDL_Vulkan_CreateSurface failed (again)", NULL);
        return 0;
    }
    V.surface = (VkSurfaceKHR)(uintptr_t)handle;
    if (vkGetPhysicalDeviceSurfaceSupportKHR(V.phys, V.family, V.surface, &present) != VK_SUCCESS || !present) {
        SetError("the queue family cannot present to the new surface", NULL);
        return 0;
    }
    V.surfaceLost = 0;
    return 1;
}

/* Rebuilds what the window change broke. 1 = done, 2 = window without size (try later), 0 = error. */
static int Recreate(void)
{
    int rc;

    vkDeviceWaitIdle(V.device);
    if (V.surfaceLost && !RecreateSurface()) {
        return 0;
    }
    rc = CreateSwapchain();
    if (rc == 0 && V.surfaceLost) {
        /* the surface died under us while creating: one more round with a fresh surface */
        if (RecreateSurface()) {
            rc = CreateSwapchain();
        }
    }
    return rc;
}

/* ---- init / teardown ---- */

static void Teardown(void)
{
    uint32_t i;

    if (V.device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(V.device);
        DestroySwapchainObjects(1);
        if (V.renderPass != VK_NULL_HANDLE) {
            vkDestroyRenderPass(V.device, V.renderPass, NULL);
        }
        for (i = 0; i < VKC_FRAMES; i++) {
            if (V.inFlight[i] != VK_NULL_HANDLE) {
                vkDestroyFence(V.device, V.inFlight[i], NULL);
            }
            if (V.imageAvailable[i] != VK_NULL_HANDLE) {
                vkDestroySemaphore(V.device, V.imageAvailable[i], NULL);
            }
        }
        if (V.pool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(V.device, V.pool, NULL);
        }
        vkDestroyDevice(V.device, NULL);
    }
    if (V.instance != VK_NULL_HANDLE) {
        if (V.surface != VK_NULL_HANDLE) {
            vkDestroySurfaceKHR(V.instance, V.surface, NULL);
        }
        if (V.messenger != VK_NULL_HANDLE && s_destroyMessenger != NULL) {
            s_destroyMessenger(V.instance, V.messenger, NULL);
        }
        vkDestroyInstance(V.instance, NULL);
    }
    {
        void *lib = V.lib;

        memset(&V, 0, sizeof(V));
        V.lib = lib;
    }
}

int VkCore_Init(void)
{
    const char *exts[VKC_MAX_EXT];
    unsigned int nExts = 0;
    unsigned int i;
    VkResult r;
    VkDeviceQueueCreateInfo qi;
    VkDeviceCreateInfo di;
    VkCommandPoolCreateInfo pi;
    VkCommandBufferAllocateInfo ai;
    VkSemaphoreCreateInfo si;
    VkFenceCreateInfo fi;
    const char *devExts[1];
    float priority = 1.0f;
    uint64_t handle = 0;
    int rc;
    int haveDebugUtils;

    s_error[0] = 0;
    s_info[0] = 0;
    s_validationErrors = 0;
    s_validationLogged = 0;
    if (!LoadLoader()) {
        return 0;
    }

    /* the instance extensions the SDL window needs (VK_KHR_surface + VK_KHR_android_surface) */
    if (!Mugen_CompatVulkanExtensions(&nExts, NULL) || nExts == 0 || nExts > VKC_MAX_EXT - 1) {
        SetError("SDL_Vulkan_GetInstanceExtensions failed (is the window a Vulkan window?)", NULL);
        return 0;
    }
    if (!Mugen_CompatVulkanExtensions(&nExts, exts)) {
        SetError("SDL_Vulkan_GetInstanceExtensions failed", NULL);
        return 0;
    }
    /* validation: only when the layer is in the APK (debug builds; packaging is a later P8 milestone) */
    V.validation = HasInstanceLayer(VKC_VALIDATION_LAYER);
    haveDebugUtils = V.validation && HasInstanceExtension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    if (haveDebugUtils) {
        exts[nExts++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
    }
    r = CreateInstance(exts, nExts, V.validation, &V.instance);
    if (r != VK_SUCCESS) {
        FailVk("vkCreateInstance", r);
        V.instance = VK_NULL_HANDLE;
        return 0;
    }
    if (!LoadInstanceFunctions(V.instance)) {
        Teardown();
        return 0;
    }
    if (haveDebugUtils && s_createMessenger != NULL) {
        VkDebugUtilsMessengerCreateInfoEXT mi;

        memset(&mi, 0, sizeof(mi));
        mi.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
        mi.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        mi.pfnUserCallback = DebugCallback;
        if (s_createMessenger(V.instance, &mi, NULL, &V.messenger) != VK_SUCCESS) {
            V.messenger = VK_NULL_HANDLE;
        }
    }

    if (!Mugen_CompatVulkanCreateSurface(V.instance, &handle)) {
        SetError("SDL_Vulkan_CreateSurface failed", NULL);
        Teardown();
        return 0;
    }
    V.surface = (VkSurfaceKHR)(uintptr_t)handle;

    if (!PickDevice(V.instance, V.surface, &V.phys, &V.family, &V.props)) {
        Teardown();
        return 0;
    }

    memset(&qi, 0, sizeof(qi));
    qi.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qi.queueFamilyIndex = V.family;
    qi.queueCount = 1;
    qi.pQueuePriorities = &priority;
    devExts[0] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    memset(&di, 0, sizeof(di));
    di.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    di.queueCreateInfoCount = 1;
    di.pQueueCreateInfos = &qi;
    di.enabledExtensionCount = 1;
    di.ppEnabledExtensionNames = devExts;
    r = vkCreateDevice(V.phys, &di, NULL, &V.device);
    if (r != VK_SUCCESS) {
        FailVk("vkCreateDevice", r);
        V.device = VK_NULL_HANDLE;
        Teardown();
        return 0;
    }
    if (!LoadDeviceFunctions(V.device)) {
        Teardown();
        return 0;
    }
    vkGetDeviceQueue(V.device, V.family, 0, &V.queue);

    memset(&pi, 0, sizeof(pi));
    pi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pi.queueFamilyIndex = V.family;
    r = vkCreateCommandPool(V.device, &pi, NULL, &V.pool);
    if (r != VK_SUCCESS) {
        FailVk("vkCreateCommandPool", r);
        V.pool = VK_NULL_HANDLE;
        Teardown();
        return 0;
    }
    memset(&ai, 0, sizeof(ai));
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = V.pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = VKC_FRAMES;
    r = vkAllocateCommandBuffers(V.device, &ai, V.cmd);
    if (r != VK_SUCCESS) {
        FailVk("vkAllocateCommandBuffers", r);
        Teardown();
        return 0;
    }
    memset(&si, 0, sizeof(si));
    si.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    memset(&fi, 0, sizeof(fi));
    fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (i = 0; i < VKC_FRAMES; i++) {
        r = vkCreateSemaphore(V.device, &si, NULL, &V.imageAvailable[i]);
        if (r == VK_SUCCESS) {
            r = vkCreateFence(V.device, &fi, NULL, &V.inFlight[i]);
        }
        if (r != VK_SUCCESS) {
            V.imageAvailable[i] = (r == VK_SUCCESS) ? V.imageAvailable[i] : VK_NULL_HANDLE;
            FailVk("sync objects", r);
            Teardown();
            return 0;
        }
    }

    rc = CreateSwapchain();
    if (rc == 0) {
        Teardown();
        return 0;
    }
    if (rc == 2) {
        V.needRecreate = 1;     /* the window has no size yet: the first frames try again */
    }

    snprintf(s_info, sizeof(s_info), "device '%s' (%s, vendor 0x%x, driver 0x%x), device api %u.%u.%u, queue family %u, validation layer %s",
             V.props.deviceName, DeviceTypeName(V.props.deviceType), (unsigned)V.props.vendorID, (unsigned)V.props.driverVersion,
             (unsigned)(V.props.apiVersion >> 22), (unsigned)((V.props.apiVersion >> 12) & 0x3ff), (unsigned)(V.props.apiVersion & 0xfff),
             (unsigned)V.family, V.validation ? "ON" : "absent");
    return 1;
}

void VkCore_Deinit(void)
{
    if (V.validation) {
        Log_Printf("vulkan: validation errors in this run: %u. ", s_validationErrors);
    }
    Teardown();
}

void VkCore_Resized(void)
{
    V.needRecreate = 1;
}

/* ---- frame ---- */

int VkCore_Frame(float r, float g, float b)
{
    VkResult res;
    uint32_t image = 0;
    VkCommandBuffer cb;
    VkCommandBufferBeginInfo bi;
    VkRenderPassBeginInfo rpi;
    VkClearValue clear;
    VkSubmitInfo si;
    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkPresentInfoKHR pi;

    V.frames++;
    if (V.device == VK_NULL_HANDLE) {
        return 0;
    }

    if (V.needRecreate || V.swapchain == VK_NULL_HANDLE) {
        int rc;

        if (V.frames < V.retryAt) {
            return 1;
        }
        rc = Recreate();
        if (rc == 1) {
            V.needRecreate = 0;
        } else {
            V.retryAt = V.frames + (rc == 2 ? 10 : 30);
            return rc == 2 ? 1 : 0;
        }
    }

    res = vkWaitForFences(V.device, 1, &V.inFlight[V.frame], VK_TRUE, 1000000000ull);
    if (res == VK_TIMEOUT) {
        return 1;
    }
    if (res != VK_SUCCESS) {
        return FailVk("vkWaitForFences", res);
    }

    res = vkAcquireNextImageKHR(V.device, V.swapchain, 250000000ull, V.imageAvailable[V.frame], VK_NULL_HANDLE, &image);
    if (res == VK_ERROR_OUT_OF_DATE_KHR) {
        V.needRecreate = 1;
        return 1;
    }
    if (res == VK_ERROR_SURFACE_LOST_KHR) {
        V.needRecreate = 1;
        V.surfaceLost = 1;
        return 1;
    }
    if (res == VK_TIMEOUT || res == VK_NOT_READY) {
        return 1;
    }
    if (res != VK_SUCCESS && res != VK_SUBOPTIMAL_KHR) {
        return FailVk("vkAcquireNextImageKHR", res);
    }
    if (res == VK_SUBOPTIMAL_KHR && !V.suboptimalLogged) {
        V.suboptimalLogged = 1;
        Log_Printf("vulkan: swapchain reported SUBOPTIMAL (display rotated against the pre-transform); not rebuilding, the compositor rotates. ");
    }

    vkResetFences(V.device, 1, &V.inFlight[V.frame]);
    cb = V.cmd[V.frame];
    vkResetCommandBuffer(cb, 0);
    memset(&bi, 0, sizeof(bi));
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    res = vkBeginCommandBuffer(cb, &bi);
    if (res != VK_SUCCESS) {
        return FailVk("vkBeginCommandBuffer", res);
    }
    memset(&clear, 0, sizeof(clear));
    clear.color.float32[0] = r;
    clear.color.float32[1] = g;
    clear.color.float32[2] = b;
    clear.color.float32[3] = 1.0f;
    memset(&rpi, 0, sizeof(rpi));
    rpi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpi.renderPass = V.renderPass;
    rpi.framebuffer = V.fbs[image];
    rpi.renderArea.extent = V.extent;
    rpi.clearValueCount = 1;
    rpi.pClearValues = &clear;
    vkCmdBeginRenderPass(cb, &rpi, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdEndRenderPass(cb);
    res = vkEndCommandBuffer(cb);
    if (res != VK_SUCCESS) {
        return FailVk("vkEndCommandBuffer", res);
    }

    memset(&si, 0, sizeof(si));
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &V.imageAvailable[V.frame];
    si.pWaitDstStageMask = &waitStage;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cb;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &V.renderDone[image];
    res = vkQueueSubmit(V.queue, 1, &si, V.inFlight[V.frame]);
    if (res != VK_SUCCESS) {
        return FailVk("vkQueueSubmit", res);
    }

    memset(&pi, 0, sizeof(pi));
    pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &V.renderDone[image];
    pi.swapchainCount = 1;
    pi.pSwapchains = &V.swapchain;
    pi.pImageIndices = &image;
    res = vkQueuePresentKHR(V.queue, &pi);
    V.frame = (V.frame + 1) % VKC_FRAMES;
    if (res == VK_ERROR_OUT_OF_DATE_KHR) {
        V.needRecreate = 1;
        return 1;
    }
    if (res == VK_ERROR_SURFACE_LOST_KHR) {
        V.needRecreate = 1;
        V.surfaceLost = 1;
        return 1;
    }
    if (res == VK_SUBOPTIMAL_KHR) {
        if (!V.suboptimalLogged) {
            V.suboptimalLogged = 1;
            Log_Printf("vulkan: present reported SUBOPTIMAL (display rotated against the pre-transform); not rebuilding. ");
        }
        return 1;
    }
    if (res != VK_SUCCESS) {
        return FailVk("vkQueuePresentKHR", res);
    }
    return 1;
}

const char *VkCore_Error(void)
{
    return s_error;
}

const char *VkCore_Info(void)
{
    return s_info;
}

unsigned int VkCore_ValidationErrors(void)
{
    return s_validationErrors;
}

#else
typedef int mugen_vk_core_empty_unit;
#endif
