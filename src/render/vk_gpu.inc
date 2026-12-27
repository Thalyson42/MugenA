/*
 * P8 V8.3 (D-056): the Vulkan GPU layer, the counterpart of gles_gl.c. It has the API of gles_gl.h (g_vkGpuApi) with the same
 * semantics: sprites with PalFX through the indexed/RGBA pipelines, solid primitives, textures, render targets, scissor, the
 * letterboxed window. Included at the end of vk_core.c (one translation unit): it needs the state V and the Vulkan entry points
 * that are static there. Not compiled on its own.
 *
 * Frame model: the first GPU call after a present opens a frame (waits the frame slot's fence, empties its upload arena and
 * vertex ring, begins its render command buffer). Everything is recorded; gles_gl.h's Swap ends the frame: one vkQueueSubmit
 * of [upload command buffer, render command buffer] and the present. Texture data goes through a staging arena of the frame
 * slot into the upload command buffer, which runs before every render command of the frame (so a texture that was already drawn
 * in the frame is never overwritten: it gets a new image). Render targets are passes of their own (LOAD, or CLEAR when the
 * target is cleared first); the window is the swapchain pass, opened the first time the window is drawn to in a frame.
 *
 * The y axis: the engine's target space is y down. A Vulkan framebuffer is y down as well, so the view transform is the same for the
 * window and for texture targets (unlike gles_gl.c, where GL's y up makes the window the odd one out).
 */

#define GPU_SAMPLERS 4                  /* nearest/linear x clamp/repeat S */
#define GPU_ARENA_SIZE (16u << 20)      /* staging bytes per frame slot */
#define GPU_VERTEX_SIZE (2u << 20)      /* vertex ring bytes per frame slot */
#define GPU_DPOOL_SETS 16384
#define GPU_VERTEX_STRIDE 20            /* x, y, s, t, q */
#define GPU_PIPES 25                    /* 16 sprite + 9 solid */
#define GPU_PC_SIZE 80
#define GPU_MS_LEVELS 3
#define GM_BLOCK_SIZE (32u << 20)
#define GM_MAX_BLOCKS 40
#define GM_FREE_MAX 256

typedef struct GpuAllocation {
    VkDeviceMemory mem;
    VkDeviceSize off;
    int block;                          /* -1: a memory object of its own */
} GpuAllocation;

typedef struct GpuMemBlock {
    VkDeviceMemory mem;
    uint32_t type;
    uint32_t n;                         /* free ranges, sorted by offset */
    VkDeviceSize off[GM_FREE_MAX];
    VkDeviceSize len[GM_FREE_MAX];
} GpuMemBlock;

typedef struct GTex {
    int used;
    int w, h, kind, target;
    VkImage image;
    VkImageView view;
    GpuAllocation mem;
    VkFramebuffer fb;
    VkDescriptorSet set[GPU_SAMPLERS];
    unsigned long lastUse;
} GTex;

typedef struct GpuDead {
    unsigned long seq;
    VkImage image;
    VkImageView view;
    VkFramebuffer fb;
    GpuAllocation mem;
    VkDescriptorSet set[GPU_SAMPLERS];
} GpuDead;

enum { GT_NONE = 0, GT_WINDOW = 1, GT_TEX = 2 };

static struct GpuState {
    int ready;
    int maxTex;
    GpuMemBlock *blocks;                /* GM_MAX_BLOCKS */
    int nblocks;

    GTex *tex;
    unsigned int ntex;
    unsigned int freeHint;
    GpuDead *dead;
    unsigned int ndead, capdead;
    unsigned int dummy;                 /* 1x1 texture bound as the palette of RGBA draws */

    VkSampler samp[GPU_SAMPLERS];
    VkDescriptorPool dpool;
    VkPipelineLayout layout;
    VkShaderModule vs, fsSprite, fsSolid;
    VkPipelineCache cache;
    VkRenderPass rpLoad, rpClear;       /* RGBA8 targets */
    VkPipeline pipe[2 + GPU_MS_LEVELS][GPU_PIPES]; /* single-sample target, window, multisample targets */
    VkRenderPass msLoad[GPU_MS_LEVELS], msClear[GPU_MS_LEVELS];
    GTex msColor;
    VkImageView msResolveView;
    int msWanted, msLevel, passMs;

    VkCommandBuffer ucb[VKC_FRAMES];
    VkFence uploadFence;
    VkBuffer abuf[VKC_FRAMES];
    VkDeviceMemory amem[VKC_FRAMES];
    unsigned char *amap[VKC_FRAMES];
    VkBuffer vbuf[VKC_FRAMES];
    VkDeviceMemory vmem[VKC_FRAMES];
    unsigned char *vmap[VKC_FRAMES];
    VkDeviceSize aoff, voff;

    /* the frame being recorded */
    int frameOpen;
    unsigned long seq;
    uint32_t slot;
    VkCommandBuffer rcb;
    int ucbOpen;
    int haveImage;                      /* swapchain image acquired for this frame */
    int acquireFailed;
    uint32_t image;
    int windowPass;                     /* the window pass ran this frame */

    /* target and pass */
    int tgtKind;                        /* GT_* */
    unsigned int tgtTex;
    int tgtW, tgtH;                     /* logical size */
    int passKind;                       /* GT_NONE: no pass open */
    unsigned int passTex;
    int passSkip;                       /* the pass could not be begun: draws are dropped */
    int vpX, vpY, vpW, vpH, fbW, fbH;   /* pixels of the open pass */
    VkPipeline bound;
    int scX1, scY1, scX2, scY2, scWhole;
    int scDirty;

    /* counters for the stats line (about once a minute, when something changed) */
    unsigned long stUploads, stUploadBytes, stOrphans, stPipes, stLogged, stDraws;

    int vertexFullLogged;
    int noTargetLogged;
    int noSetLogged;
    char info[160];
} G;

/* ---- memory ---- */

static VkDeviceSize GpuAlignUp(VkDeviceSize v, VkDeviceSize a)
{
    return a > 1 ? (v + a - 1) / a * a : v;
}

static int GpuAlloc(const VkMemoryRequirements *req, GpuAllocation *out)
{
    VkMemoryAllocateInfo ai;
    uint32_t type = FindMemoryType(req->memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    int b;
    VkResult r;

    if (type == 0xFFFFFFFFu) {
        type = FindMemoryType(req->memoryTypeBits, 0);
    }
    if (type == 0xFFFFFFFFu) {
        SetError("no memory type for an image", NULL);
        return 0;
    }
    memset(out, 0, sizeof(*out));
    out->block = -1;
    memset(&ai, 0, sizeof(ai));
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.memoryTypeIndex = type;
    if (req->size > GM_BLOCK_SIZE / 2) {
        ai.allocationSize = req->size;
        r = vkAllocateMemory(V.device, &ai, NULL, &out->mem);
        if (r != VK_SUCCESS) {
            return FailVk("vkAllocateMemory (image)", r);
        }
        return 1;
    }
    for (;;) {
        for (b = 0; b < G.nblocks; b++) {
            GpuMemBlock *blk = &G.blocks[b];
            uint32_t i;

            if (blk->type != type) {
                continue;
            }
            for (i = 0; i < blk->n; i++) {
                VkDeviceSize a = GpuAlignUp(blk->off[i], req->alignment);
                VkDeviceSize end = blk->off[i] + blk->len[i];

                if (a + req->size <= end) {
                    VkDeviceSize preLen = a - blk->off[i];
                    VkDeviceSize postOff = a + req->size;
                    VkDeviceSize postLen = end - postOff;

                    if (preLen > 0 && postLen > 0) {
                        if (blk->n < GM_FREE_MAX) {
                            uint32_t j;

                            for (j = blk->n; j > i + 1; j--) {
                                blk->off[j] = blk->off[j - 1];
                                blk->len[j] = blk->len[j - 1];
                            }
                            blk->off[i + 1] = postOff;
                            blk->len[i + 1] = postLen;
                            blk->len[i] = preLen;
                            blk->n++;
                        } else {
                            blk->len[i] = preLen;       /* table full: the tail is lost */
                        }
                    } else if (preLen > 0) {
                        blk->len[i] = preLen;
                    } else if (postLen > 0) {
                        blk->off[i] = postOff;
                        blk->len[i] = postLen;
                    } else {
                        uint32_t j;

                        for (j = i; j + 1 < blk->n; j++) {
                            blk->off[j] = blk->off[j + 1];
                            blk->len[j] = blk->len[j + 1];
                        }
                        blk->n--;
                    }
                    out->mem = blk->mem;
                    out->off = a;
                    out->block = b;
                    return 1;
                }
            }
        }
        if (G.nblocks >= GM_MAX_BLOCKS) {
            ai.allocationSize = req->size;      /* out of blocks: a memory object of its own */
            r = vkAllocateMemory(V.device, &ai, NULL, &out->mem);
            if (r != VK_SUCCESS) {
                return FailVk("vkAllocateMemory (image)", r);
            }
            return 1;
        }
        ai.allocationSize = GM_BLOCK_SIZE;
        {
            GpuMemBlock *blk = &G.blocks[G.nblocks];

            r = vkAllocateMemory(V.device, &ai, NULL, &blk->mem);
            if (r != VK_SUCCESS) {
                return FailVk("vkAllocateMemory (block)", r);
            }
            blk->type = type;
            blk->n = 1;
            blk->off[0] = 0;
            blk->len[0] = GM_BLOCK_SIZE;
            G.nblocks++;
        }
    }
}

static void GpuFreeMem(GpuAllocation *a, VkDeviceSize size)
{
    GpuMemBlock *blk;
    uint32_t i, at;

    if (a->mem == VK_NULL_HANDLE) {
        return;
    }
    if (a->block < 0) {
        vkFreeMemory(V.device, a->mem, NULL);
        memset(a, 0, sizeof(*a));
        return;
    }
    blk = &G.blocks[a->block];
    at = blk->n;
    for (i = 0; i < blk->n; i++) {
        if (blk->off[i] > a->off) {
            at = i;
            break;
        }
    }
    /* merge with the neighbours when they touch */
    if (at > 0 && blk->off[at - 1] + blk->len[at - 1] == a->off) {
        blk->len[at - 1] += size;
        if (at < blk->n && blk->off[at - 1] + blk->len[at - 1] == blk->off[at]) {
            uint32_t j;

            blk->len[at - 1] += blk->len[at];
            for (j = at; j + 1 < blk->n; j++) {
                blk->off[j] = blk->off[j + 1];
                blk->len[j] = blk->len[j + 1];
            }
            blk->n--;
        }
    } else if (at < blk->n && a->off + size == blk->off[at]) {
        blk->off[at] = a->off;
        blk->len[at] += size;
    } else if (blk->n < GM_FREE_MAX) {
        uint32_t j;

        for (j = blk->n; j > at; j--) {
            blk->off[j] = blk->off[j - 1];
            blk->len[j] = blk->len[j - 1];
        }
        blk->off[at] = a->off;
        blk->len[at] = size;
        blk->n++;
    }
    memset(a, 0, sizeof(*a));
}

/* A buffer in host-visible, coherent memory, persistently mapped. */
static int GpuMakeBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer *buf, VkDeviceMemory *mem, unsigned char **map)
{
    VkBufferCreateInfo bi;
    VkMemoryRequirements req;
    VkMemoryAllocateInfo ai;
    uint32_t type;
    void *p = NULL;
    VkResult r;

    memset(&bi, 0, sizeof(bi));
    bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.size = size;
    bi.usage = usage;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    r = vkCreateBuffer(V.device, &bi, NULL, buf);
    if (r != VK_SUCCESS) {
        *buf = VK_NULL_HANDLE;
        return FailVk("vkCreateBuffer", r);
    }
    vkGetBufferMemoryRequirements(V.device, *buf, &req);
    type = FindMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (type == 0xFFFFFFFFu) {
        SetError("no host-visible coherent memory", NULL);
        return 0;
    }
    memset(&ai, 0, sizeof(ai));
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = type;
    r = vkAllocateMemory(V.device, &ai, NULL, mem);
    if (r != VK_SUCCESS) {
        *mem = VK_NULL_HANDLE;
        return FailVk("vkAllocateMemory (buffer)", r);
    }
    r = vkBindBufferMemory(V.device, *buf, *mem, 0);
    if (r == VK_SUCCESS) {
        r = vkMapMemory(V.device, *mem, 0, VK_WHOLE_SIZE, 0, &p);
    }
    if (r != VK_SUCCESS) {
        return FailVk("bind/map buffer", r);
    }
    *map = (unsigned char *)p;
    return 1;
}

static void GpuDestroyBuffer(VkBuffer *buf, VkDeviceMemory *mem, unsigned char **map)
{
    if (*mem != VK_NULL_HANDLE) {
        if (*map != NULL) {
            vkUnmapMemory(V.device, *mem);
        }
        vkFreeMemory(V.device, *mem, NULL);
    }
    if (*buf != VK_NULL_HANDLE) {
        vkDestroyBuffer(V.device, *buf, NULL);
    }
    *buf = VK_NULL_HANDLE;
    *mem = VK_NULL_HANDLE;
    *map = NULL;
}

/* ---- textures ---- */

static GTex *GpuTexAt(unsigned int id)
{
    return (id > 0 && id <= G.ntex && G.tex[id - 1].used) ? &G.tex[id - 1] : NULL;
}

static unsigned int GpuTexNew(void)
{
    unsigned int i;

    for (i = 0; i < G.ntex; i++) {
        unsigned int at = (G.freeHint + i) % G.ntex;

        if (!G.tex[at].used) {
            memset(&G.tex[at], 0, sizeof(GTex));
            G.tex[at].used = 1;
            G.freeHint = at + 1;
            return at + 1;
        }
    }
    {
        unsigned int cap = G.ntex ? G.ntex * 2 : 256;
        GTex *n = realloc(G.tex, cap * sizeof(GTex));

        if (n == NULL) {
            return 0;
        }
        memset(n + G.ntex, 0, (cap - G.ntex) * sizeof(GTex));
        i = G.ntex;
        G.tex = n;
        G.ntex = cap;
        G.tex[i].used = 1;
        G.freeHint = i + 1;
        return i + 1;
    }
}

static VkDeviceSize GpuImageBytes(VkImage image, VkMemoryRequirements *reqOut);

/* The image (and what hangs on it) goes to the dead list: the GPU can still use it until two frames from now. */
static void GpuRetireImage(GTex *t)
{
    GpuDead *d;

    if (t->view && t->view == G.msResolveView) {
        GpuRetireImage(&G.msColor); /* its framebuffer also references the resolve view */
        G.msResolveView = VK_NULL_HANDLE;
    }
    if (t->image == VK_NULL_HANDLE) {
        return;
    }
    if (G.ndead == G.capdead) {
        unsigned int cap = G.capdead ? G.capdead * 2 : 256;
        GpuDead *n = realloc(G.dead, cap * sizeof(GpuDead));

        if (n == NULL) {
            /* no room to defer: wait for the GPU and destroy it now */
            int i;
            VkDeviceSize bytes = GpuImageBytes(t->image, NULL);

            vkDeviceWaitIdle(V.device);
            for (i = 0; i < GPU_SAMPLERS; i++) {
                if (t->set[i] != VK_NULL_HANDLE) {
                    vkFreeDescriptorSets(V.device, G.dpool, 1, &t->set[i]);
                }
            }
            if (t->fb != VK_NULL_HANDLE) {
                vkDestroyFramebuffer(V.device, t->fb, NULL);
            }
            vkDestroyImageView(V.device, t->view, NULL);
            vkDestroyImage(V.device, t->image, NULL);
            GpuFreeMem(&t->mem, bytes);
            memset(t->set, 0, sizeof(t->set));
            t->fb = VK_NULL_HANDLE;
            t->image = VK_NULL_HANDLE;
            t->view = VK_NULL_HANDLE;
            return;
        }
        G.dead = n;
        G.capdead = cap;
    }
    d = &G.dead[G.ndead++];
    d->seq = G.seq;
    d->image = t->image;
    d->view = t->view;
    d->fb = t->fb;
    d->mem = t->mem;
    memcpy(d->set, t->set, sizeof(d->set));
    t->image = VK_NULL_HANDLE;
    t->view = VK_NULL_HANDLE;
    t->fb = VK_NULL_HANDLE;
    memset(&t->mem, 0, sizeof(t->mem));
    memset(t->set, 0, sizeof(t->set));
}

/* The memory size of an image, needed to put its range back into the free list. */
static VkDeviceSize GpuImageBytes(VkImage image, VkMemoryRequirements *reqOut)
{
    VkMemoryRequirements req;

    vkGetImageMemoryRequirements(V.device, image, &req);
    if (reqOut != NULL) {
        *reqOut = req;
    }
    return req.size;
}

static void GpuDestroyDead(GpuDead *d)
{
    int i;
    VkDeviceSize size = d->image != VK_NULL_HANDLE ? GpuImageBytes(d->image, NULL) : 0;

    for (i = 0; i < GPU_SAMPLERS; i++) {
        if (d->set[i] != VK_NULL_HANDLE) {
            vkFreeDescriptorSets(V.device, G.dpool, 1, &d->set[i]);
        }
    }
    if (d->fb != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(V.device, d->fb, NULL);
    }
    if (d->view != VK_NULL_HANDLE) {
        vkDestroyImageView(V.device, d->view, NULL);
    }
    if (d->image != VK_NULL_HANDLE) {
        vkDestroyImage(V.device, d->image, NULL);
    }
    GpuFreeMem(&d->mem, size);
}

static void GpuReapDead(int all)
{
    unsigned int i = 0, keep = 0;

    for (i = 0; i < G.ndead; i++) {
        if (all || G.dead[i].seq + 2 <= G.seq) {
            GpuDestroyDead(&G.dead[i]);
        } else {
            G.dead[keep++] = G.dead[i];
        }
    }
    G.ndead = keep;
}

/* ---- frame ---- */

static int GpuFrameOpen(void)
{
    VkCommandBufferBeginInfo bi;
    VkResult res;

    if (G.frameOpen) {
        return 1;
    }
    if (!G.ready || V.device == VK_NULL_HANDLE) {
        return 0;
    }
    if (V.needRecreate || V.swapchain == VK_NULL_HANDLE) {
        if (V.frames >= V.retryAt) {
            int rc = Recreate();

            if (rc == 1) {
                V.needRecreate = 0;
            } else {
                V.retryAt = V.frames + (rc == 2 ? 10 : 30);
            }
        }
    }
    G.slot = V.frame;
    res = vkWaitForFences(V.device, 1, &V.inFlight[G.slot], VK_TRUE, 5000000000ull);
    if (res != VK_SUCCESS) {
        return res == VK_TIMEOUT ? 0 : FailVk("vkWaitForFences", res);
    }
    G.seq++;
    GpuReapDead(0);
    G.aoff = 0;
    G.voff = 0;
    G.rcb = V.cmd[G.slot];
    vkResetCommandBuffer(G.rcb, 0);
    memset(&bi, 0, sizeof(bi));
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    res = vkBeginCommandBuffer(G.rcb, &bi);
    if (res != VK_SUCCESS) {
        G.seq--;
        return FailVk("vkBeginCommandBuffer", res);
    }
    {
        static const float zero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

        vkCmdSetBlendConstants(G.rcb, zero);    /* a dynamic state must have a value before the first draw */
    }
    G.ucbOpen = 0;
    G.haveImage = 0;
    G.acquireFailed = 0;
    G.windowPass = 0;
    G.passKind = GT_NONE;
    G.passSkip = 0;
    G.bound = VK_NULL_HANDLE;
    G.scDirty = 1;
    G.frameOpen = 1;
    return 1;
}

static VkCommandBuffer GpuUploadCb(void)
{
    VkCommandBuffer cb = G.ucb[G.slot];

    if (!G.ucbOpen) {
        VkCommandBufferBeginInfo bi;

        vkResetCommandBuffer(cb, 0);
        memset(&bi, 0, sizeof(bi));
        bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (vkBeginCommandBuffer(cb, &bi) != VK_SUCCESS) {
            return VK_NULL_HANDLE;
        }
        G.ucbOpen = 1;
    }
    return cb;
}

/* Submits the uploads recorded so far and waits for them: the staging arena can then be reused (it is full) or a temporary
 * buffer freed. The render commands of the frame are not affected: they run after every upload. */
static int GpuFlushUploads(void)
{
    VkSubmitInfo si;
    VkResult r;

    if (!G.ucbOpen) {
        G.aoff = 0;
        return 1;
    }
    r = vkEndCommandBuffer(G.ucb[G.slot]);
    G.ucbOpen = 0;
    if (r != VK_SUCCESS) {
        return FailVk("vkEndCommandBuffer (uploads)", r);
    }
    vkResetFences(V.device, 1, &G.uploadFence);
    memset(&si, 0, sizeof(si));
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &G.ucb[G.slot];
    r = vkQueueSubmit(V.queue, 1, &si, G.uploadFence);
    if (r != VK_SUCCESS) {
        return FailVk("vkQueueSubmit (uploads)", r);
    }
    r = vkWaitForFences(V.device, 1, &G.uploadFence, VK_TRUE, 5000000000ull);
    if (r != VK_SUCCESS) {
        return FailVk("vkWaitForFences (uploads)", r);
    }
    G.aoff = 0;
    return 1;
}

static void GpuImageBarrier(VkCommandBuffer cb, VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags srcA,
                            VkAccessFlags dstA, VkPipelineStageFlags srcS, VkPipelineStageFlags dstS)
{
    VkImageMemoryBarrier b;

    memset(&b, 0, sizeof(b));
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.layerCount = 1;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcAccessMask = srcA;
    b.dstAccessMask = dstA;
    vkCmdPipelineBarrier(cb, srcS, dstS, 0, 0, NULL, 0, NULL, 1, &b);
}

#define GPU_USE_STAGES (VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT)

static int GpuCreateImage(GTex *t, VkFormat fmt, int w, int h, int target, VkSampleCountFlagBits samples)
{
    VkImageCreateInfo ci;
    VkImageViewCreateInfo vi;
    VkMemoryRequirements req;
    VkResult r;

    memset(&ci, 0, sizeof(ci));
    ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = fmt;
    ci.extent.width = (uint32_t)w;
    ci.extent.height = (uint32_t)h;
    ci.extent.depth = 1;
    ci.mipLevels = 1;
    ci.arrayLayers = 1;
    ci.samples = samples;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (samples != VK_SAMPLE_COUNT_1_BIT) {
        ci.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    } else if (target) {
        ci.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    }
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    r = vkCreateImage(V.device, &ci, NULL, &t->image);
    if (r != VK_SUCCESS) {
        t->image = VK_NULL_HANDLE;
        return FailVk("vkCreateImage", r);
    }
    vkGetImageMemoryRequirements(V.device, t->image, &req);
    if (!GpuAlloc(&req, &t->mem)) {
        vkDestroyImage(V.device, t->image, NULL);
        t->image = VK_NULL_HANDLE;
        return 0;
    }
    r = vkBindImageMemory(V.device, t->image, t->mem.mem, t->mem.off);
    if (r != VK_SUCCESS) {
        GpuFreeMem(&t->mem, req.size);
        vkDestroyImage(V.device, t->image, NULL);
        t->image = VK_NULL_HANDLE;
        return FailVk("vkBindImageMemory", r);
    }
    memset(&vi, 0, sizeof(vi));
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = t->image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = fmt;
    vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vi.subresourceRange.levelCount = 1;
    vi.subresourceRange.layerCount = 1;
    r = vkCreateImageView(V.device, &vi, NULL, &t->view);
    if (r != VK_SUCCESS) {
        t->view = VK_NULL_HANDLE;
        GpuRetireImage(t);
        return FailVk("vkCreateImageView", r);
    }
    return 1;
}

static void GpuFillPixels(unsigned char *dst, const unsigned char *src, int w, int h, int kind)
{
    size_t n = (size_t)w * (size_t)h;
    size_t i;

    if (kind == GLES_TEX_RGB24) {
        for (i = 0; i < n; i++) {
            dst[i * 4 + 0] = src[i * 3 + 0];
            dst[i * 4 + 1] = src[i * 3 + 1];
            dst[i * 4 + 2] = src[i * 3 + 2];
            dst[i * 4 + 3] = 255;
        }
    } else {
        memcpy(dst, src, n * (kind == GLES_TEX_INDEX8 ? 1 : 4));
    }
}

static int VkGpu_TexImage(unsigned int id, int kind, int w, int h, const void *pixels)
{
    GTex *t;
    VkFormat fmt;
    unsigned int bpp;
    int wantTarget;
    VkCommandBuffer cb;

    if (!GpuFrameOpen()) {
        return 0;
    }
    t = GpuTexAt(id);
    if (t == NULL || w <= 0 || h <= 0 || w > G.maxTex || h > G.maxTex) {
        return 0;
    }
    wantTarget = (kind == GLES_TEX_RGBA32 && pixels == NULL);
    if (kind == GLES_TEX_INDEX8) {
        fmt = VK_FORMAT_R8_UNORM;
        bpp = 1;
    } else {
        fmt = VK_FORMAT_R8G8B8A8_UNORM;
        bpp = 4;
    }
    if (t->image != VK_NULL_HANDLE &&
        (t->w != w || t->h != h || t->kind != kind || t->target != wantTarget || t->lastUse == G.seq)) {
        if (t->lastUse == G.seq) {
            G.stOrphans++;      /* a texture re-uploaded after being drawn in the same frame (the s_sysTex fallback) */
        }
        GpuRetireImage(t);      /* a new image: the old one may still be read by this frame's commands or by earlier ones */
    }
    if (t->image == VK_NULL_HANDLE) {
        if (!GpuCreateImage(t, fmt, w, h, wantTarget, VK_SAMPLE_COUNT_1_BIT)) {
            return 0;
        }
        t->w = w;
        t->h = h;
        t->kind = kind;
        t->target = wantTarget;
        t->lastUse = 0;
    }
    cb = GpuUploadCb();
    if (cb == VK_NULL_HANDLE) {
        return 0;
    }
    if (pixels == NULL) {
        GpuImageBarrier(cb, t->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                        VK_ACCESS_COLOR_ATTACHMENT_READ_BIT, GPU_USE_STAGES | VK_PIPELINE_STAGE_TRANSFER_BIT, GPU_USE_STAGES);
        return 1;
    } else {
        VkDeviceSize size = (VkDeviceSize)w * (VkDeviceSize)h * bpp;
        VkBufferImageCopy cp;
        VkBuffer buf = VK_NULL_HANDLE;
        VkDeviceMemory tmpMem = VK_NULL_HANDLE;
        unsigned char *tmpMap = NULL;
        VkDeviceSize off = 0;
        unsigned char *dst;
        int big = size > GPU_ARENA_SIZE;

        if (big) {
            if (!GpuFlushUploads() || !GpuMakeBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &buf, &tmpMem, &tmpMap)) {
                if (tmpMem != VK_NULL_HANDLE || buf != VK_NULL_HANDLE) {
                    GpuDestroyBuffer(&buf, &tmpMem, &tmpMap);
                }
                return 0;
            }
            dst = tmpMap;
            cb = GpuUploadCb();
        } else {
            if (GpuAlignUp(G.aoff, 16) + size > GPU_ARENA_SIZE) {
                if (!GpuFlushUploads()) {
                    return 0;
                }
                cb = GpuUploadCb();
            }
            off = GpuAlignUp(G.aoff, 16);
            G.aoff = off + size;
            buf = G.abuf[G.slot];
            dst = G.amap[G.slot] + off;
        }
        if (cb == VK_NULL_HANDLE) {
            return 0;
        }
        GpuFillPixels(dst, (const unsigned char *)pixels, w, h, kind);
        G.stUploads++;
        G.stUploadBytes += (unsigned long)size;
        GpuImageBarrier(cb, t->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, GPU_USE_STAGES,
                        VK_PIPELINE_STAGE_TRANSFER_BIT);
        memset(&cp, 0, sizeof(cp));
        cp.bufferOffset = off;
        cp.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        cp.imageSubresource.layerCount = 1;
        cp.imageExtent.width = (uint32_t)w;
        cp.imageExtent.height = (uint32_t)h;
        cp.imageExtent.depth = 1;
        vkCmdCopyBufferToImage(cb, buf, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
        GpuImageBarrier(cb, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        if (big) {
            int ok = GpuFlushUploads();

            GpuDestroyBuffer(&buf, &tmpMem, &tmpMap);
            return ok;
        }
    }
    return 1;
}

static int VkGpu_PaletteImage(unsigned int id, const void *rgba256)
{
    return VkGpu_TexImage(id, GLES_TEX_RGBA32, 256, 1, rgba256);
}

static unsigned int VkGpu_TexNew(void)
{
    return GpuTexNew();
}

static void VkGpu_TexDelete(unsigned int id)
{
    GTex *t = GpuTexAt(id);

    if (t == NULL) {
        return;
    }
    if (G.ready && V.device != VK_NULL_HANDLE) {
        GpuRetireImage(t);
    }
    t->used = 0;
}

/* The descriptor set of a texture for a sampler variant (0..3), made on first use. */
static VkDescriptorSet GpuSet(GTex *t, int variant)
{
    VkDescriptorSetAllocateInfo ai;
    VkDescriptorImageInfo ii;
    VkWriteDescriptorSet w;
    VkResult r;

    if (t->set[variant] != VK_NULL_HANDLE) {
        return t->set[variant];
    }
    memset(&ai, 0, sizeof(ai));
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = G.dpool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &V.dsl;
    r = vkAllocateDescriptorSets(V.device, &ai, &t->set[variant]);
    if (r != VK_SUCCESS) {
        t->set[variant] = VK_NULL_HANDLE;
        if (!G.noSetLogged) {
            G.noSetLogged = 1;
            FailVk("vkAllocateDescriptorSets (texture)", r);
        }
        return VK_NULL_HANDLE;
    }
    memset(&ii, 0, sizeof(ii));
    ii.sampler = G.samp[variant];
    ii.imageView = t->view;
    ii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    memset(&w, 0, sizeof(w));
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = t->set[variant];
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &ii;
    vkUpdateDescriptorSets(V.device, 1, &w, 0, NULL);
    return t->set[variant];
}

/* ---- pipelines ---- */

static void GpuBlendState(VkPipelineColorBlendAttachmentState *a, int solid, int mode)
{
    VkBlendFactor sf = VK_BLEND_FACTOR_ONE, df = VK_BLEND_FACTOR_ZERO;
    VkBlendOp op = VK_BLEND_OP_ADD;
    int on = 1;

    if (!solid) {
        switch (mode) {
        case 0:
            on = 0;
            break;
        case 1:                 /* premultiplied alpha */
            df = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            break;
        case 2:                 /* dst * dstA + src */
            df = VK_BLEND_FACTOR_CONSTANT_ALPHA;
            break;
        default:                /* dst * dstA - src */
            df = VK_BLEND_FACTOR_CONSTANT_ALPHA;
            op = VK_BLEND_OP_REVERSE_SUBTRACT;
            break;
        }
    } else if (mode == GLES_SOLID_INVERT) {
        sf = VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
        df = VK_BLEND_FACTOR_ZERO;
    } else {
        sf = VK_BLEND_FACTOR_CONSTANT_COLOR;
        df = VK_BLEND_FACTOR_CONSTANT_ALPHA;
        op = mode == GLES_SOLID_CONST_SUB ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD;
    }
    a->blendEnable = on ? VK_TRUE : VK_FALSE;
    a->srcColorBlendFactor = sf;
    a->dstColorBlendFactor = df;
    a->colorBlendOp = op;
    a->srcAlphaBlendFactor = sf;
    a->dstAlphaBlendFactor = df;
    a->alphaBlendOp = op;
}

/*
 * Pipeline index: 0..15 sprite = (indexed * 4 + blend) * 2 + noAlpha (blend: 0 none, 1 premultiplied, 2 const add, 3 const sub;
 * noAlpha: the alpha channel is not written, the window keeps alpha 1); 16..24 solid = 16 + topology * 3 + kind
 * (topology: 0 triangle strip, 1 line list, 2 line strip).
 */
static VkSampleCountFlagBits GpuMsCount(int level)
{
    return (VkSampleCountFlagBits)(2u << level);
}

static int GpuMsLevel(int requested)
{
    for (int level = GPU_MS_LEVELS - 1; level >= 0; --level)
        if ((int)GpuMsCount(level) <= requested &&
            (V.props.limits.framebufferColorSampleCounts & GpuMsCount(level))) return level;
    return -1;
}

static VkPipeline GpuPipeline(int window, int idx)
{
    VkPipelineShaderStageCreateInfo stages[2];
    VkPipelineVertexInputStateCreateInfo vin;
    VkVertexInputBindingDescription bind;
    VkVertexInputAttributeDescription attr[2];
    VkPipelineInputAssemblyStateCreateInfo ia;
    VkPipelineViewportStateCreateInfo vps;
    VkPipelineRasterizationStateCreateInfo rs;
    VkPipelineMultisampleStateCreateInfo ms;
    VkPipelineColorBlendAttachmentState cba;
    VkPipelineColorBlendStateCreateInfo cb;
    VkDynamicState dyn[3] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_BLEND_CONSTANTS };
    VkPipelineDynamicStateCreateInfo ds;
    VkSpecializationMapEntry me;
    VkSpecializationInfo spec;
    VkBool32 indexed = VK_FALSE;
    VkGraphicsPipelineCreateInfo gi;
    VkPipeline p = VK_NULL_HANDLE;
    VkResult r;

    int level = window ? -1 : G.passMs;
    int variant = level >= 0 ? 2 + level : window;
    if (G.pipe[variant][idx] != VK_NULL_HANDLE) {
        return G.pipe[variant][idx];
    }
    memset(stages, 0, sizeof(stages));
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = G.vs;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].pName = "main";
    memset(&ia, 0, sizeof(ia));
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    memset(&cba, 0, sizeof(cba));
    cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    if (idx < 16) {
        indexed = (idx >> 3) ? VK_TRUE : VK_FALSE;
        stages[1].module = G.fsSprite;
        GpuBlendState(&cba, 0, (idx >> 1) & 3);
        if (idx & 1) {
            cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
        }
        me.constantID = 0;
        me.offset = 0;
        me.size = sizeof(VkBool32);
        spec.mapEntryCount = 1;
        spec.pMapEntries = &me;
        spec.dataSize = sizeof(VkBool32);
        spec.pData = &indexed;
        stages[1].pSpecializationInfo = &spec;
    } else {
        int topo = (idx - 16) / 3;

        stages[1].module = G.fsSolid;
        GpuBlendState(&cba, 1, (idx - 16) % 3);
        ia.topology = topo == 1 ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST
                                : topo == 2 ? VK_PRIMITIVE_TOPOLOGY_LINE_STRIP : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    }
    bind.binding = 0;
    bind.stride = GPU_VERTEX_STRIDE;
    bind.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    attr[0].location = 0;
    attr[0].binding = 0;
    attr[0].format = VK_FORMAT_R32G32_SFLOAT;
    attr[0].offset = 0;
    attr[1].location = 1;
    attr[1].binding = 0;
    attr[1].format = VK_FORMAT_R32G32B32_SFLOAT;
    attr[1].offset = 8;
    memset(&vin, 0, sizeof(vin));
    vin.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vin.vertexBindingDescriptionCount = 1;
    vin.pVertexBindingDescriptions = &bind;
    vin.vertexAttributeDescriptionCount = 2;
    vin.pVertexAttributeDescriptions = attr;
    memset(&vps, 0, sizeof(vps));
    vps.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vps.viewportCount = 1;
    vps.scissorCount = 1;
    memset(&rs, 0, sizeof(rs));
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;
    memset(&ms, 0, sizeof(ms));
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = level >= 0 ? GpuMsCount(level) : VK_SAMPLE_COUNT_1_BIT;
    memset(&cb, 0, sizeof(cb));
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments = &cba;
    memset(&ds, 0, sizeof(ds));
    ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    ds.dynamicStateCount = 3;
    ds.pDynamicStates = dyn;
    memset(&gi, 0, sizeof(gi));
    gi.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gi.stageCount = 2;
    gi.pStages = stages;
    gi.pVertexInputState = &vin;
    gi.pInputAssemblyState = &ia;
    gi.pViewportState = &vps;
    gi.pRasterizationState = &rs;
    gi.pMultisampleState = &ms;
    gi.pColorBlendState = &cb;
    gi.pDynamicState = &ds;
    gi.layout = G.layout;
    gi.renderPass = window ? V.renderPass : level >= 0 ? G.msLoad[level] : G.rpLoad;
    r = vkCreateGraphicsPipelines(V.device, G.cache, 1, &gi, NULL, &p);
    if (r != VK_SUCCESS) {
        FailVk("vkCreateGraphicsPipelines (gpu)", r);
        return VK_NULL_HANDLE;
    }
    G.pipe[variant][idx] = p;
    G.stPipes++;
    return p;
}

static void GpuWindowPassChanged(void)
{
    int i;

    if (!G.ready) {
        return;
    }
    for (i = 0; i < GPU_PIPES; i++) {
        if (G.pipe[1][i] != VK_NULL_HANDLE) {
            vkDestroyPipeline(V.device, G.pipe[1][i], NULL);
            G.pipe[1][i] = VK_NULL_HANDLE;
        }
    }
    G.bound = VK_NULL_HANDLE;
}

/* ---- targets and passes ---- */

static void GpuEndPass(void)
{
    if (G.passKind != GT_NONE) {
        vkCmdEndRenderPass(G.rcb);
        G.passKind = GT_NONE;
    }
    G.passSkip = 0;
    G.bound = VK_NULL_HANDLE;
}

static int GpuAcquire(void)
{
    VkResult res;

    if (G.haveImage) {
        return 1;
    }
    if (G.acquireFailed || V.swapchain == VK_NULL_HANDLE || V.extent.width == 0 || V.extent.height == 0) {
        G.acquireFailed = 1;
        return 0;
    }
    res = vkAcquireNextImageKHR(V.device, V.swapchain, 250000000ull, V.imageAvailable[G.slot], VK_NULL_HANDLE, &G.image);
    if (res == VK_ERROR_OUT_OF_DATE_KHR) {
        V.needRecreate = 1;
    } else if (res == VK_ERROR_SURFACE_LOST_KHR) {
        V.needRecreate = 1;
        V.surfaceLost = 1;
    } else if (res == VK_SUCCESS || res == VK_SUBOPTIMAL_KHR) {
        if (res == VK_SUBOPTIMAL_KHR && !V.suboptimalLogged) {
            V.suboptimalLogged = 1;
            Log_Printf("vulkan: swapchain reported SUBOPTIMAL (display rotated against the pre-transform); not rebuilding, the compositor rotates. ");
        }
        G.haveImage = 1;
        return 1;
    } else if (res != VK_TIMEOUT && res != VK_NOT_READY) {
        FailVk("vkAcquireNextImageKHR", res);
    }
    G.acquireFailed = 1;
    return 0;
}

static void GpuSetViewport(void)
{
    VkViewport vp;

    vp.x = (float)G.vpX;
    vp.y = (float)G.vpY;
    vp.width = (float)G.vpW;
    vp.height = (float)G.vpH;
    vp.minDepth = 0.0f;
    vp.maxDepth = 1.0f;
    vkCmdSetViewport(G.rcb, 0, 1, &vp);
}

static int GpuMakeRenderPass(int clear, VkSampleCountFlagBits samples, VkRenderPass *out);

/* The multisampled attachment survives temporary target switches. Start a new sample count
 * at a clear, where the previous single-sample contents need not be reconstructed. */
static int GpuPrepareMsTarget(GTex *t, int clear)
{
    int same = t->view == G.msResolveView;
    if (!clear) return same ? G.msLevel : -1;
    int level = GpuMsLevel(G.msWanted);
    if (same && level == G.msLevel) return level;
    if (level < 0 && !same) return -1;
    GpuRetireImage(&G.msColor);
    G.msResolveView = VK_NULL_HANDLE;
    if (level < 0) return -1;
    VkSampleCountFlagBits count = GpuMsCount(level);
    if ((!G.msLoad[level] && !GpuMakeRenderPass(0, count, &G.msLoad[level])) ||
        (!G.msClear[level] && !GpuMakeRenderPass(1, count, &G.msClear[level])) ||
        !GpuCreateImage(&G.msColor, VK_FORMAT_R8G8B8A8_UNORM, t->w, t->h, 1, count)) return -1;

    VkImageView views[] = {G.msColor.view, t->view};
    VkFramebufferCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = G.msLoad[level],
        .attachmentCount = 2, .pAttachments = views, .width = (uint32_t)t->w,
        .height = (uint32_t)t->h, .layers = 1
    };
    VkResult r = vkCreateFramebuffer(V.device, &info, NULL, &G.msColor.fb);
    if (r != VK_SUCCESS) {
        G.msColor.fb = VK_NULL_HANDLE;
        GpuRetireImage(&G.msColor);
        FailVk("vkCreateFramebuffer (MSAA)", r);
        return -1;
    }
    G.msResolveView = t->view;
    G.msLevel = level;
    Log_Printf("vulkan: render target MSAA %dx. ", (int)count);
    return level;
}

/* Begins the pass of the current target (CLEAR with the colour when clear is not NULL). Window: the swapchain pass, which
 * always clears black. Sets G.passSkip when it cannot be begun (no swapchain, a texture without image). */
static void GpuBeginPass(const float *clear)
{
    VkRenderPassBeginInfo rpi;
    VkClearValue cv;
    GTex *t = NULL;

    if (G.passKind != GT_NONE || !GpuFrameOpen()) {
        return;
    }
    memset(&rpi, 0, sizeof(rpi));
    memset(&cv, 0, sizeof(cv));
    rpi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    G.passMs = -1;
    if (G.tgtKind == GT_WINDOW) {
        long long fit;

        if (!GpuAcquire()) {
            G.passSkip = 1;
            return;
        }
        G.fbW = (int)V.extent.width;
        G.fbH = (int)V.extent.height;
        /* the largest target-aspect rectangle that fits the window, centred (as gles_gl.c) */
        fit = (long long)G.fbW * G.tgtH / G.tgtW;
        if (fit > G.fbH) {
            G.vpW = (int)((long long)G.fbH * G.tgtW / G.tgtH);
            G.vpH = G.fbH;
        } else {
            G.vpW = G.fbW;
            G.vpH = (int)fit;
        }
        G.vpX = (G.fbW - G.vpW) / 2;
        G.vpY = (G.fbH - G.vpH) / 2;
        cv.color.float32[3] = 1.0f;
        rpi.renderPass = V.renderPass;
        rpi.framebuffer = V.fbs[G.image];
        rpi.renderArea.extent = V.extent;
        G.windowPass = 1;
    } else {
        VkFramebufferCreateInfo fi;
        VkResult r;

        t = GpuTexAt(G.tgtTex);
        if (t == NULL || t->image == VK_NULL_HANDLE || !t->target) {
            if (!G.noTargetLogged) {
                G.noTargetLogged = 1;
                Log_Printf("vulkan: draw to a texture that is not a render target (id %u); dropped. ", G.tgtTex);
            }
            G.passSkip = 1;
            return;
        }
        G.passMs = GpuPrepareMsTarget(t, clear != NULL);
        if (G.passMs < 0 && t->fb == VK_NULL_HANDLE) {
            memset(&fi, 0, sizeof(fi));
            fi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            fi.renderPass = G.rpLoad;
            fi.attachmentCount = 1;
            fi.pAttachments = &t->view;
            fi.width = (uint32_t)t->w;
            fi.height = (uint32_t)t->h;
            fi.layers = 1;
            r = vkCreateFramebuffer(V.device, &fi, NULL, &t->fb);
            if (r != VK_SUCCESS) {
                t->fb = VK_NULL_HANDLE;
                FailVk("vkCreateFramebuffer (target)", r);
                G.passSkip = 1;
                return;
            }
        }
        G.fbW = G.vpW = t->w;
        G.fbH = G.vpH = t->h;
        G.vpX = G.vpY = 0;
        t->lastUse = G.seq;
        if (G.passMs >= 0) {
            rpi.renderPass = clear ? G.msClear[G.passMs] : G.msLoad[G.passMs];
            rpi.framebuffer = G.msColor.fb;
        } else {
            rpi.renderPass = clear ? G.rpClear : G.rpLoad;
            rpi.framebuffer = t->fb;
        }
        rpi.renderArea.extent.width = (uint32_t)t->w;
        rpi.renderArea.extent.height = (uint32_t)t->h;
        if (clear != NULL) {
            cv.color.float32[0] = clear[0];
            cv.color.float32[1] = clear[1];
            cv.color.float32[2] = clear[2];
            cv.color.float32[3] = 0.0f;        /* alpha 0 as the desktop renderer (gles_gl.c) */
        }
    }
    rpi.clearValueCount = 1;
    rpi.pClearValues = &cv;
    vkCmdBeginRenderPass(G.rcb, &rpi, VK_SUBPASS_CONTENTS_INLINE);
    G.passKind = G.tgtKind;
    G.passTex = G.tgtTex;
    G.passSkip = 0;
    G.bound = VK_NULL_HANDLE;
    G.scDirty = 1;
    GpuSetViewport();
}

/* Makes the pass of the current target the open one. 0 when draws must be dropped. */
static int GpuEnsurePass(void)
{
    if (G.passKind != GT_NONE && (G.passKind != G.tgtKind || G.passTex != G.tgtTex)) {
        GpuEndPass();
    }
    if (G.passKind == GT_NONE) {
        GpuBeginPass(NULL);
    }
    return G.passKind != GT_NONE && !G.passSkip;
}

static void GpuEmitScissor(void)
{
    VkRect2D sc;

    if (!G.scDirty) {
        return;
    }
    G.scDirty = 0;
    if (G.scWhole) {
        sc.offset.x = 0;
        sc.offset.y = 0;
        sc.extent.width = (uint32_t)G.fbW;
        sc.extent.height = (uint32_t)G.fbH;
    } else {
        float sx = (float)G.vpW / (float)G.tgtW;
        float sy = (float)G.vpH / (float)G.tgtH;
        int px = G.vpX + (int)(G.scX1 * sx);
        int py = G.vpY + (int)(G.scY1 * sy);
        int pw = (int)((G.scX2 - G.scX1) * sx + 0.5f);
        int ph = (int)((G.scY2 - G.scY1) * sy + 0.5f);

        if (px < 0) {
            pw += px;
            px = 0;
        }
        if (py < 0) {
            ph += py;
            py = 0;
        }
        if (px > G.fbW) {
            px = G.fbW;
        }
        if (py > G.fbH) {
            py = G.fbH;
        }
        if (pw < 0) {
            pw = 0;
        }
        if (ph < 0) {
            ph = 0;
        }
        if (px + pw > G.fbW) {
            pw = G.fbW - px;
        }
        if (py + ph > G.fbH) {
            ph = G.fbH - py;
        }
        sc.offset.x = px;
        sc.offset.y = py;
        sc.extent.width = (uint32_t)pw;
        sc.extent.height = (uint32_t)ph;
    }
    vkCmdSetScissor(G.rcb, 0, 1, &sc);
}

static void VkGpu_SetSamples(int samples) { G.msWanted = samples; }

static void VkGpu_SetTarget(unsigned int tex, int w, int h)
{
    G.tgtKind = tex == 0 ? GT_WINDOW : GT_TEX;
    G.tgtTex = tex;
    G.tgtW = w > 0 ? w : 1;
    G.tgtH = h > 0 ? h : 1;
    G.scWhole = 1;
    G.scDirty = 1;
    if (G.passKind != GT_NONE && (G.passKind != G.tgtKind || G.passTex != G.tgtTex)) {
        GpuEndPass();
    } else if (G.passKind != GT_NONE) {
        /* the same target: the view of the pass is still right when the logical size did not change */
        GpuSetViewport();
    }
}

static void VkGpu_Scissor(int x1, int y1, int x2, int y2, int whole_target)
{
    G.scWhole = whole_target ? 1 : 0;
    G.scX1 = x1;
    G.scY1 = y1;
    G.scX2 = x2;
    G.scY2 = y2;
    G.scDirty = 1;
}

static void VkGpu_Clear(float r, float g, float b)
{
    float c[3];

    if (!GpuFrameOpen()) {
        return;
    }
    c[0] = r;
    c[1] = g;
    c[2] = b;
    if (G.passKind != GT_NONE && (G.passKind != G.tgtKind || G.passTex != G.tgtTex)) {
        GpuEndPass();
    }
    if (G.passKind == GT_TEX && GpuMsLevel(G.msWanted) != G.passMs)
        GpuEndPass();
    if (G.passKind == GT_NONE) {
        GpuBeginPass(c);        /* the pass itself clears */
    } else if (!G.passSkip) {
        VkClearAttachment ca;
        VkClearRect cr;

        memset(&ca, 0, sizeof(ca));
        ca.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        ca.clearValue.color.float32[0] = r;
        ca.clearValue.color.float32[1] = g;
        ca.clearValue.color.float32[2] = b;
        ca.clearValue.color.float32[3] = G.passKind == GT_WINDOW ? 1.0f : 0.0f;
        memset(&cr, 0, sizeof(cr));
        cr.rect.extent.width = (uint32_t)G.fbW;
        cr.rect.extent.height = (uint32_t)G.fbH;
        cr.layerCount = 1;
        vkCmdClearAttachments(G.rcb, 1, &ca, 1, &cr);
    }
}

static void VkGpu_ClearWindow(void)
{
    VkClearAttachment ca;
    VkClearRect cr;

    G.tgtKind = GT_WINDOW;
    G.tgtTex = 0;
    if (!GpuEnsurePass()) {
        return;
    }
    if (G.passKind == GT_WINDOW) {
        /* a pass begun by this call is already black; one drawn into before is cleared */
        memset(&ca, 0, sizeof(ca));
        ca.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        ca.clearValue.color.float32[3] = 1.0f;
        memset(&cr, 0, sizeof(cr));
        cr.rect.extent.width = (uint32_t)G.fbW;
        cr.rect.extent.height = (uint32_t)G.fbH;
        cr.layerCount = 1;
        vkCmdClearAttachments(G.rcb, 1, &ca, 1, &cr);
    }
}

static void VkGpu_RefreshWindowSize(void)
{
    VkCore_Resized();
}

/* ---- drawing ---- */

typedef struct GpuPC {
    float view[4];
    float addMask[4];
    float mulInv[4];
    float misc[4];
    float color[4];
} GpuPC;

static void GpuView(float *v)
{
    v[0] = 2.0f / (float)G.tgtW;
    v[1] = -1.0f;
    v[2] = 2.0f / (float)G.tgtH;
    v[3] = -1.0f;
}

/* Copies n vertices into the frame's ring; the byte offset, or ~0 when it is full. */
static VkDeviceSize GpuVertices(const float *data, int n)
{
    VkDeviceSize size = (VkDeviceSize)n * GPU_VERTEX_STRIDE;
    VkDeviceSize off = GpuAlignUp(G.voff, 4);

    if (off + size > GPU_VERTEX_SIZE) {
        if (!G.vertexFullLogged) {
            G.vertexFullLogged = 1;
            Log_Printf("vulkan: the vertex ring of a frame is full; draws are dropped. ");
        }
        return ~(VkDeviceSize)0;
    }
    memcpy(G.vmap[G.slot] + off, data, (size_t)size);
    G.voff = off + size;
    return off;
}

static void GpuBindPipeline(VkPipeline p)
{
    if (p != G.bound) {
        vkCmdBindPipeline(G.rcb, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
        G.bound = p;
    }
}

static void GpuDrawSpriteEx(const GlesSprite *s, int noAlpha)
{
    GTex *t, *p;
    VkDescriptorSet sets[2];
    VkPipeline pipe;
    GpuPC pc;
    float data[4 * 5];
    VkDeviceSize off;
    VkBuffer vb;
    int blend, idx, variant, i;

    if (!GpuFrameOpen() || !GpuEnsurePass()) {
        return;
    }
    t = GpuTexAt(s->tex);
    p = GpuTexAt(s->pal != 0 ? s->pal : G.dummy);
    if (t == NULL || t->image == VK_NULL_HANDLE || p == NULL || p->image == VK_NULL_HANDLE) {
        return;
    }
    switch (s->blend) {
    case GLES_BLEND_MASK:
    case GLES_BLEND_ALPHA:
        blend = 1;
        break;
    case GLES_BLEND_CONST:
        blend = 2;
        break;
    case GLES_BLEND_CONST_SUB:
        blend = 3;
        break;
    default:
        blend = 0;
        break;
    }
    idx = ((s->pal != 0 ? 1 : 0) * 4 + blend) * 2 + (noAlpha ? 1 : 0);
    pipe = GpuPipeline(G.passKind == GT_WINDOW, idx);
    variant = (s->linear ? 1 : 0) | (s->repeat_s ? 2 : 0);
    sets[0] = GpuSet(t, variant);
    sets[1] = GpuSet(p, 0);
    if (pipe == VK_NULL_HANDLE || sets[0] == VK_NULL_HANDLE || sets[1] == VK_NULL_HANDLE) {
        return;
    }
    for (i = 0; i < 4; i++) {
        data[i * 5 + 0] = s->v[i * 2];
        data[i * 5 + 1] = s->v[i * 2 + 1];
        data[i * 5 + 2] = s->tc[i * 3];
        data[i * 5 + 3] = s->tc[i * 3 + 1];
        data[i * 5 + 4] = s->tc[i * 3 + 2];
    }
    off = GpuVertices(data, 4);
    if (off == ~(VkDeviceSize)0) {
        return;
    }
    memset(&pc, 0, sizeof(pc));
    GpuView(pc.view);
    pc.addMask[0] = s->add[0];
    pc.addMask[1] = s->add[1];
    pc.addMask[2] = s->add[2];
    pc.addMask[3] = s->mask ? 1.0f : 0.0f;
    pc.mulInv[0] = s->mul[0];
    pc.mulInv[1] = s->mul[1];
    pc.mulInv[2] = s->mul[2];
    pc.mulInv[3] = s->invert ? 1.0f : 0.0f;
    pc.misc[0] = s->colorbal;
    pc.misc[1] = s->srcmul;
    pc.color[0] = s->source_w;
    pc.color[1] = s->source_h;
    pc.color[2] = s->pixel_filter;

    GpuEmitScissor();
    GpuBindPipeline(pipe);
    if (blend >= 2) {
        float bc[4];

        bc[0] = bc[1] = bc[2] = 1.0f;
        bc[3] = s->blend_dst;
        vkCmdSetBlendConstants(G.rcb, bc);
    }
    vkCmdBindDescriptorSets(G.rcb, VK_PIPELINE_BIND_POINT_GRAPHICS, G.layout, 0, 2, sets, 0, NULL);
    vkCmdPushConstants(G.rcb, G.layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, GPU_PC_SIZE, &pc);
    vb = G.vbuf[G.slot];
    vkCmdBindVertexBuffers(G.rcb, 0, 1, &vb, &off);
    vkCmdDraw(G.rcb, 4, 1, 0, 0);
    G.stDraws++;
    t->lastUse = G.seq;
    p->lastUse = G.seq;
}

static void VkGpu_DrawSprite(const GlesSprite *s)
{
    GpuDrawSpriteEx(s, 0);
}

static void VkGpu_Blit(unsigned int tex, float x, float y, float w, float h, int source_w, int source_h, int filter)
{
    GlesSprite s;

    memset(&s, 0, sizeof(s));
    s.tex = tex;
    s.pixel_filter = filter;
    s.source_w = source_w;
    s.source_h = source_h;
    s.v[0] = x;     s.v[1] = y;
    s.v[2] = x + w; s.v[3] = y;
    s.v[4] = x;     s.v[5] = y + h;
    s.v[6] = x + w; s.v[7] = y + h;
    s.tc[0] = 0.0f; s.tc[1] = 0.0f; s.tc[2] = 1.0f;
    s.tc[3] = 1.0f; s.tc[4] = 0.0f; s.tc[5] = 1.0f;
    s.tc[6] = 0.0f; s.tc[7] = 1.0f; s.tc[8] = 1.0f;
    s.tc[9] = 1.0f; s.tc[10] = 1.0f; s.tc[11] = 1.0f;
    s.mul[0] = s.mul[1] = s.mul[2] = 1.0f;
    s.colorbal = 1.0f;
    s.srcmul = 1.0f;
    s.blend = GLES_BLEND_NONE;
    G.scWhole = 1;              /* gles_gl.c: scissor off; the window keeps alpha 1 */
    G.scDirty = 1;
    GpuDrawSpriteEx(&s, 1);
}

static void VkGpu_DrawSolid(int prim, const float *xy, int n, float r, float g, float b, int kind, float src, float dst)
{
    float data[9 * 5];
    VkDeviceSize off;
    VkBuffer vb;
    VkPipeline pipe;
    GpuPC pc;
    int topo, count, i;

    if (n > 8) {
        n = 8;
    }
    if (n < 1 || !GpuFrameOpen() || !GpuEnsurePass()) {
        return;
    }
    for (i = 0; i < n; i++) {
        data[i * 5 + 0] = xy[i * 2];
        data[i * 5 + 1] = xy[i * 2 + 1];
        data[i * 5 + 2] = 0.0f;
        data[i * 5 + 3] = 0.0f;
        data[i * 5 + 4] = 1.0f;
    }
    count = n;
    switch (prim) {
    case GLES_PRIM_LINES:
        topo = 1;
        break;
    case GLES_PRIM_LINE_LOOP:
        topo = 2;               /* a line strip closed by repeating the first vertex */
        data[n * 5 + 0] = data[0];
        data[n * 5 + 1] = data[1];
        data[n * 5 + 2] = 0.0f;
        data[n * 5 + 3] = 0.0f;
        data[n * 5 + 4] = 1.0f;
        count = n + 1;
        break;
    default:
        topo = 0;
        break;
    }
    pipe = GpuPipeline(G.passKind == GT_WINDOW, 16 + topo * 3 + (kind == GLES_SOLID_INVERT ? 2 : kind == GLES_SOLID_CONST_SUB ? 1 : 0));
    if (pipe == VK_NULL_HANDLE) {
        return;
    }
    off = GpuVertices(data, count);
    if (off == ~(VkDeviceSize)0) {
        return;
    }
    memset(&pc, 0, sizeof(pc));
    GpuView(pc.view);
    pc.color[0] = r;
    pc.color[1] = g;
    pc.color[2] = b;
    pc.color[3] = 1.0f;
    GpuEmitScissor();
    GpuBindPipeline(pipe);
    if (kind != GLES_SOLID_INVERT) {
        float bc[4];

        bc[0] = bc[1] = bc[2] = src;
        bc[3] = dst;
        vkCmdSetBlendConstants(G.rcb, bc);
    }
    vkCmdPushConstants(G.rcb, G.layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, GPU_PC_SIZE, &pc);
    vb = G.vbuf[G.slot];
    vkCmdBindVertexBuffers(G.rcb, 0, 1, &vb, &off);
    vkCmdDraw(G.rcb, (uint32_t)count, 1, 0, 0);
}

/*
 * The readback of the bound render target (screenshot, V8.4): the pass on it is ended, its image is copied to a host buffer, and the
 * commands recorded so far are submitted and waited for (a stall, only on a screenshot); the frame then goes on in the same command
 * buffer. Not possible once the window pass is in the frame (the swapchain image is acquired and must be presented by the final
 * submit): 0 then.
 */
static int VkGpu_ReadTarget(int w, int h, unsigned char *out)
{
    GTex *t;
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    unsigned char *map = NULL;
    VkBufferImageCopy cp;
    VkCommandBuffer cbs[2];
    VkCommandBufferBeginInfo bi;
    VkSubmitInfo si;
    VkResult r;
    int n = 0, ok = 0;

    if (G.tgtKind != GT_TEX || out == NULL || !GpuFrameOpen()) {
        return 0;
    }
    t = GpuTexAt(G.tgtTex);
    if (t == NULL || t->image == VK_NULL_HANDLE || !t->target || w <= 0 || h <= 0 || w > t->w || h > t->h || G.haveImage) {
        return 0;
    }
    GpuEndPass();
    if (!GpuMakeBuffer((VkDeviceSize)w * (VkDeviceSize)h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &buf, &mem, &map)) {
        GpuDestroyBuffer(&buf, &mem, &map);
        return 0;
    }
    GpuImageBarrier(G.rcb, t->image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0,
                    VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                    VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    memset(&cp, 0, sizeof(cp));
    cp.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    cp.imageSubresource.layerCount = 1;
    cp.imageExtent.width = (uint32_t)w;
    cp.imageExtent.height = (uint32_t)h;
    cp.imageExtent.depth = 1;
    vkCmdCopyImageToBuffer(G.rcb, t->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &cp);
    GpuImageBarrier(G.rcb, t->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0,
                    VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, GPU_USE_STAGES);
    if (G.ucbOpen) {
        if (vkEndCommandBuffer(G.ucb[G.slot]) == VK_SUCCESS) {
            cbs[n++] = G.ucb[G.slot];
        }
        G.ucbOpen = 0;
    }
    if (vkEndCommandBuffer(G.rcb) != VK_SUCCESS) {
        GpuDestroyBuffer(&buf, &mem, &map);
        G.frameOpen = 0;        /* the frame is lost; the next call opens a new one */
        return 0;
    }
    cbs[n++] = G.rcb;
    vkResetFences(V.device, 1, &V.inFlight[G.slot]);
    memset(&si, 0, sizeof(si));
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = (uint32_t)n;
    si.pCommandBuffers = cbs;
    r = vkQueueSubmit(V.queue, 1, &si, V.inFlight[G.slot]);
    if (r == VK_SUCCESS) {
        r = vkWaitForFences(V.device, 1, &V.inFlight[G.slot], VK_TRUE, 5000000000ull);
    } else {
        vkQueueSubmit(V.queue, 0, NULL, V.inFlight[G.slot]);
    }
    if (r == VK_SUCCESS) {
        memcpy(out, map, (size_t)w * (size_t)h * 4);
        ok = 1;
    } else {
        FailVk("screenshot readback", r);
    }
    GpuDestroyBuffer(&buf, &mem, &map);
    /* the frame goes on: begin the command buffer again (its commands have run) */
    vkResetCommandBuffer(G.rcb, 0);
    memset(&bi, 0, sizeof(bi));
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(G.rcb, &bi) != VK_SUCCESS) {
        G.frameOpen = 0;
        return ok;
    }
    {
        static const float zero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

        vkCmdSetBlendConstants(G.rcb, zero);
    }
    G.bound = VK_NULL_HANDLE;
    G.scDirty = 1;
    return ok;
}

/* ---- end of frame ---- */

static void GpuAfterPresent(VkResult res)
{
    if (res == VK_ERROR_OUT_OF_DATE_KHR) {
        V.needRecreate = 1;
    } else if (res == VK_ERROR_SURFACE_LOST_KHR) {
        V.needRecreate = 1;
        V.surfaceLost = 1;
    } else if (res == VK_SUBOPTIMAL_KHR) {
        if (!V.suboptimalLogged) {
            V.suboptimalLogged = 1;
            Log_Printf("vulkan: present reported SUBOPTIMAL (display rotated against the pre-transform); not rebuilding. ");
        }
    } else if (res != VK_SUCCESS) {
        FailVk("vkQueuePresentKHR", res);
    }
}

/* Ends the frame: closes the pass, submits [uploads, render] and presents the swapchain image when the window was drawn to. */
static void VkGpu_Swap(void)
{
    VkCommandBuffer cbs[2];
    VkSubmitInfo si;
    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkResult res;
    int n = 0;

    if (!GpuFrameOpen()) {
        return;
    }
    GpuEndPass();
    if (G.ucbOpen) {
        res = vkEndCommandBuffer(G.ucb[G.slot]);
        G.ucbOpen = 0;
        if (res != VK_SUCCESS) {
            FailVk("vkEndCommandBuffer (uploads)", res);
        } else {
            cbs[n++] = G.ucb[G.slot];
        }
    }
    res = vkEndCommandBuffer(G.rcb);
    if (res != VK_SUCCESS) {
        FailVk("vkEndCommandBuffer", res);
        G.frameOpen = 0;
        return;
    }
    cbs[n++] = G.rcb;
    vkResetFences(V.device, 1, &V.inFlight[G.slot]);
    memset(&si, 0, sizeof(si));
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    if (G.haveImage) {
        si.waitSemaphoreCount = 1;
        si.pWaitSemaphores = &V.imageAvailable[G.slot];
        si.pWaitDstStageMask = &waitStage;
        si.signalSemaphoreCount = 1;
        si.pSignalSemaphores = &V.renderDone[G.image];
    }
    si.commandBufferCount = (uint32_t)n;
    si.pCommandBuffers = cbs;
    res = vkQueueSubmit(V.queue, 1, &si, V.inFlight[G.slot]);
    if (res != VK_SUCCESS) {
        FailVk("vkQueueSubmit", res);
        /* the fence stays unsignalled: wait it out would hang; make a signalled one by a empty submit */
        vkQueueSubmit(V.queue, 0, NULL, V.inFlight[G.slot]);
    } else if (G.haveImage) {
        VkPresentInfoKHR pi;

        memset(&pi, 0, sizeof(pi));
        pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &V.renderDone[G.image];
        pi.swapchainCount = 1;
        pi.pSwapchains = &V.swapchain;
        pi.pImageIndices = &G.image;
        GpuAfterPresent(vkQueuePresentKHR(V.queue, &pi));
    }
    V.frame = (V.frame + 1) % VKC_FRAMES;
    V.frames++;
    G.frameOpen = 0;
    G.haveImage = 0;
    if (V.frames % 3600 == 0) {
        unsigned long sig = G.stUploads + G.stOrphans + G.stPipes;

        if (sig != G.stLogged) {
            G.stLogged = sig;
            Log_Printf("vulkan: stats at frame %lu: %lu sprite draws, %lu texture uploads (%lu MiB), %lu textures re-uploaded in the frame they were drawn, %lu pipelines, %d memory blocks, %u dead images waiting, validation errors %u. ",
                       V.frames, G.stDraws, G.stUploads, G.stUploadBytes >> 20, G.stOrphans, G.stPipes, G.nblocks, G.ndead,
                       s_validationErrors);
        }
    }
}

/* ---- init / teardown ---- */

static int GpuMakeRenderPass(int clear, VkSampleCountFlagBits samples, VkRenderPass *out)
{
    VkAttachmentDescription att[2];
    VkAttachmentReference ref, resolve;
    VkSubpassDescription sub;
    VkSubpassDependency dep[2];
    VkRenderPassCreateInfo ci;
    VkResult r;

    memset(att, 0, sizeof(att));
    int multisample = samples != VK_SAMPLE_COUNT_1_BIT;
    att[0].format = VK_FORMAT_R8G8B8A8_UNORM;
    att[0].samples = samples;
    att[0].loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    att[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    att[0].initialLayout = clear ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    att[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    if (multisample) {
        att[1] = att[0];
        att[1].samples = VK_SAMPLE_COUNT_1_BIT;
        att[1].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att[0].initialLayout = clear ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        att[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    resolve.attachment = 1;
    resolve.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ref.attachment = 0;
    ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    memset(&sub, 0, sizeof(sub));
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &ref;
    sub.pResolveAttachments = multisample ? &resolve : NULL;
    memset(dep, 0, sizeof(dep));
    /* earlier reads of the target (fragment shader) and writes finish before this pass writes */
    dep[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dep[0].dstSubpass = 0;
    dep[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                          VK_PIPELINE_STAGE_TRANSFER_BIT;
    dep[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    dep[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
    /* what the pass wrote is read by the fragment shader (or copied) afterwards */
    dep[1].srcSubpass = 0;
    dep[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dep[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    dep[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
    memset(&ci, 0, sizeof(ci));
    ci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    ci.attachmentCount = multisample ? 2 : 1;
    ci.pAttachments = att;
    ci.subpassCount = 1;
    ci.pSubpasses = &sub;
    ci.dependencyCount = 2;
    ci.pDependencies = dep;
    r = vkCreateRenderPass(V.device, &ci, NULL, out);
    if (r != VK_SUCCESS) {
        *out = VK_NULL_HANDLE;
        return FailVk("vkCreateRenderPass (targets)", r);
    }
    return 1;
}

static int GpuInitObjects(void)
{
    VkSamplerCreateInfo sci;
    VkDescriptorPoolSize ps;
    VkDescriptorPoolCreateInfo dpi;
    VkPushConstantRange pcr;
    VkDescriptorSetLayout sl[2];
    VkPipelineLayoutCreateInfo pli;
    VkPipelineCacheCreateInfo pci;
    VkCommandBufferAllocateInfo cai;
    VkFenceCreateInfo fi;
    VkResult r;
    unsigned int i;
    static const unsigned char white[4] = { 255, 255, 255, 255 };

    memset(&G, 0, sizeof(G));
    G.blocks = calloc(GM_MAX_BLOCKS, sizeof(GpuMemBlock));
    if (G.blocks == NULL) {
        SetError("out of memory", NULL);
        return 0;
    }
    G.maxTex = (int)V.props.limits.maxImageDimension2D;
    if (G.maxTex > 16384) {
        G.maxTex = 16384;
    }
    if (G.maxTex < 1024) {
        G.maxTex = 1024;
    }
    for (i = 0; i < GPU_SAMPLERS; i++) {
        memset(&sci, 0, sizeof(sci));
        sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sci.magFilter = (i & 1) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        sci.minFilter = sci.magFilter;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sci.addressModeU = (i & 2) ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        r = vkCreateSampler(V.device, &sci, NULL, &G.samp[i]);
        if (r != VK_SUCCESS) {
            G.samp[i] = VK_NULL_HANDLE;
            return FailVk("vkCreateSampler (gpu)", r);
        }
    }
    ps.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    ps.descriptorCount = GPU_DPOOL_SETS;
    memset(&dpi, 0, sizeof(dpi));
    dpi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpi.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    dpi.maxSets = GPU_DPOOL_SETS;
    dpi.poolSizeCount = 1;
    dpi.pPoolSizes = &ps;
    r = vkCreateDescriptorPool(V.device, &dpi, NULL, &G.dpool);
    if (r != VK_SUCCESS) {
        G.dpool = VK_NULL_HANDLE;
        return FailVk("vkCreateDescriptorPool (gpu)", r);
    }
    pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pcr.offset = 0;
    pcr.size = GPU_PC_SIZE;
    sl[0] = V.dsl;
    sl[1] = V.dsl;
    memset(&pli, 0, sizeof(pli));
    pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pli.setLayoutCount = 2;
    pli.pSetLayouts = sl;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pcr;
    r = vkCreatePipelineLayout(V.device, &pli, NULL, &G.layout);
    if (r != VK_SUCCESS) {
        G.layout = VK_NULL_HANDLE;
        return FailVk("vkCreatePipelineLayout (gpu)", r);
    }
    G.vs = MakeShader(spv_sprite_vert, sizeof(spv_sprite_vert), "sprite.vert");
    G.fsSprite = MakeShader(spv_sprite_frag, sizeof(spv_sprite_frag), "sprite.frag");
    G.fsSolid = MakeShader(spv_solid_frag, sizeof(spv_solid_frag), "solid.frag");
    if (G.vs == VK_NULL_HANDLE || G.fsSprite == VK_NULL_HANDLE || G.fsSolid == VK_NULL_HANDLE) {
        return 0;
    }
    memset(&pci, 0, sizeof(pci));
    pci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    r = vkCreatePipelineCache(V.device, &pci, NULL, &G.cache);
    if (r != VK_SUCCESS) {
        G.cache = VK_NULL_HANDLE;        /* optional */
    }
    if (!GpuMakeRenderPass(0, VK_SAMPLE_COUNT_1_BIT, &G.rpLoad) || !GpuMakeRenderPass(1, VK_SAMPLE_COUNT_1_BIT, &G.rpClear)) {
        return 0;
    }
    memset(&cai, 0, sizeof(cai));
    cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cai.commandPool = V.pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = VKC_FRAMES;
    r = vkAllocateCommandBuffers(V.device, &cai, G.ucb);
    if (r != VK_SUCCESS) {
        return FailVk("vkAllocateCommandBuffers (uploads)", r);
    }
    memset(&fi, 0, sizeof(fi));
    fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    r = vkCreateFence(V.device, &fi, NULL, &G.uploadFence);
    if (r != VK_SUCCESS) {
        G.uploadFence = VK_NULL_HANDLE;
        return FailVk("vkCreateFence (uploads)", r);
    }
    for (i = 0; i < VKC_FRAMES; i++) {
        if (!GpuMakeBuffer(GPU_ARENA_SIZE, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &G.abuf[i], &G.amem[i], &G.amap[i]) ||
            !GpuMakeBuffer(GPU_VERTEX_SIZE, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, &G.vbuf[i], &G.vmem[i], &G.vmap[i])) {
            return 0;
        }
    }
    G.ready = 1;
    G.dummy = GpuTexNew();
    if (G.dummy == 0 || !VkGpu_TexImage(G.dummy, GLES_TEX_RGBA32, 1, 1, white)) {
        SetError("could not create the dummy texture", NULL);
        return 0;
    }
    G.tgtKind = GT_WINDOW;
    G.tgtW = 1;
    G.tgtH = 1;
    return 1;
}

static void GpuTeardown(void)
{
    unsigned int i;
    int k;

    if (G.blocks == NULL && !G.ready) {
        memset(&G, 0, sizeof(G));
        return;
    }
    /* the caller has waited for the device to be idle */
    GpuRetireImage(&G.msColor);
    for (i = 0; i < G.ndead; i++) {
        GpuDestroyDead(&G.dead[i]);
    }
    G.ndead = 0;
    for (i = 0; i < G.ntex; i++) {
        if (G.tex[i].image != VK_NULL_HANDLE) {
            GpuDead d;

            memset(&d, 0, sizeof(d));
            d.image = G.tex[i].image;
            d.view = G.tex[i].view;
            d.fb = G.tex[i].fb;
            d.mem = G.tex[i].mem;
            memcpy(d.set, G.tex[i].set, sizeof(d.set));
            GpuDestroyDead(&d);
        }
    }
    for (k = 0; k < 2 + GPU_MS_LEVELS; k++) {
        for (i = 0; i < GPU_PIPES; i++) {
            if (G.pipe[k][i] != VK_NULL_HANDLE) {
                vkDestroyPipeline(V.device, G.pipe[k][i], NULL);
            }
        }
    }
    for (k = 0; k < G.nblocks; k++) {
        if (G.blocks[k].mem != VK_NULL_HANDLE) {
            vkFreeMemory(V.device, G.blocks[k].mem, NULL);
        }
    }
    for (i = 0; i < VKC_FRAMES; i++) {
        GpuDestroyBuffer(&G.abuf[i], &G.amem[i], &G.amap[i]);
        GpuDestroyBuffer(&G.vbuf[i], &G.vmem[i], &G.vmap[i]);
    }
    if (G.uploadFence != VK_NULL_HANDLE) {
        vkDestroyFence(V.device, G.uploadFence, NULL);
    }
    for (k = 0; k < GPU_MS_LEVELS; ++k) {
        if (G.msLoad[k]) vkDestroyRenderPass(V.device, G.msLoad[k], NULL);
        if (G.msClear[k]) vkDestroyRenderPass(V.device, G.msClear[k], NULL);
    }
    if (G.rpLoad != VK_NULL_HANDLE) {
        vkDestroyRenderPass(V.device, G.rpLoad, NULL);
    }
    if (G.rpClear != VK_NULL_HANDLE) {
        vkDestroyRenderPass(V.device, G.rpClear, NULL);
    }
    if (G.cache != VK_NULL_HANDLE) {
        vkDestroyPipelineCache(V.device, G.cache, NULL);
    }
    if (G.vs != VK_NULL_HANDLE) {
        vkDestroyShaderModule(V.device, G.vs, NULL);
    }
    if (G.fsSprite != VK_NULL_HANDLE) {
        vkDestroyShaderModule(V.device, G.fsSprite, NULL);
    }
    if (G.fsSolid != VK_NULL_HANDLE) {
        vkDestroyShaderModule(V.device, G.fsSolid, NULL);
    }
    if (G.layout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(V.device, G.layout, NULL);
    }
    if (G.dpool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(V.device, G.dpool, NULL);
    }
    for (i = 0; i < GPU_SAMPLERS; i++) {
        if (G.samp[i] != VK_NULL_HANDLE) {
            vkDestroySampler(V.device, G.samp[i], NULL);
        }
    }
    free(G.blocks);
    free(G.tex);
    free(G.dead);
    memset(&G, 0, sizeof(G));
}

static int VkGpu_Init(void)
{
    if (!VkCore_Init()) {
        return 0;
    }
    if (!GpuInitObjects() || g_vulkanDebugFail == 2) {      /* REMOVER-NO-RELEASE (item 10): the second test fails here, window and device exist */
        if (g_vulkanDebugFail == 2) {
            SetError("init failure forced by VulkanDebugFail = 2", NULL);
        }
        Teardown();
        return 0;
    }
    snprintf(G.info, sizeof(G.info), "Vulkan GPU layer: max texture %d, %d frames in flight", G.maxTex, VKC_FRAMES);
    return 1;
}

static void VkGpu_Deinit(void)
{
    VkCore_Deinit();
}

static const char *VkGpu_Info(void)
{
    static char both[700];

    snprintf(both, sizeof(both), "%s | %s", VkCore_Info(), G.info);
    return both;
}

static const char *VkGpu_Error(void)
{
    return VkCore_Error();
}

static int VkGpu_MaxTextureSize(void)
{
    return G.maxTex > 0 ? G.maxTex : 4096;
}

const GlesGpuApi g_vkGpuApi = {
    VkGpu_Init, VkGpu_Deinit, VkGpu_Info, VkGpu_Error, VkGpu_MaxTextureSize, VkGpu_TexNew, VkGpu_TexDelete,
    VkGpu_TexImage, VkGpu_PaletteImage, VkGpu_SetTarget, VkGpu_Scissor, VkGpu_Clear, VkGpu_ClearWindow,
    VkGpu_RefreshWindowSize, VkGpu_DrawSprite, VkGpu_DrawSolid, VkGpu_Blit, VkGpu_ReadTarget, VkGpu_Swap, VkGpu_SetSamples
};
