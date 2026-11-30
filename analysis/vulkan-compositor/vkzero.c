/* vkomp — Vulkan-direct X compositor for fleur.
 * Windows are captured with XGetImage, uploaded to Vulkan textures, and
 * composited by PanVK into an offscreen image which is blitted to the X root
 * with XPutImage. No GLX, GBM, glamor, or Mesa GL involved.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <errno.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <vulkan/vulkan.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xcomposite.h>
#include "shaders.h"

#define MAX_WIN 16
#define CHECK(x) do { VkResult r = (x); if (r != VK_SUCCESS) { \
    fprintf(stderr, "FAIL %s:%d %s -> %d\n", __FILE__, __LINE__, #x, r); \
    exit(1); } } while (0)

static uint32_t mem_type(VkPhysicalDevice pd, uint32_t mask, VkMemoryPropertyFlags want)
{
    VkPhysicalDeviceMemoryProperties p;
    vkGetPhysicalDeviceMemoryProperties(pd, &p);
    for (uint32_t i = 0; i < p.memoryTypeCount; i++)
        if ((mask & (1u << i)) && (p.memoryTypes[i].propertyFlags & want) == want)
            return i;
    fprintf(stderr, "no memory type mask=%x want=%x\n", mask, want); exit(1);
}

static VkShaderModule shader(VkDevice d, const unsigned char *c, size_t n)
{
    VkShaderModuleCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
                                    .codeSize = n, .pCode = (const uint32_t *)c };
    VkShaderModule m; CHECK(vkCreateShaderModule(d, &ci, NULL, &m)); return m;
}

typedef struct {
    VkImage image; VkDeviceMemory mem; VkImageView view;
    VkBuffer stage; VkDeviceMemory smem;
    VkDescriptorSet ds;
    int w, h;
} WinTex;

static void win_destroy(VkDevice d, WinTex *t)
{
    if (t->image) { vkDestroyImageView(d, t->view, NULL); vkDestroyImage(d, t->image, NULL); vkFreeMemory(d, t->mem, NULL); t->image = 0; }
    if (t->stage) { vkDestroyBuffer(d, t->stage, NULL); vkFreeMemory(d, t->smem, NULL); t->stage = 0; }
    t->w = t->h = 0;
}

static void win_create(VkDevice d, VkPhysicalDevice pd, WinTex *t, int w, int h)
{
    VkImageCreateInfo ii = { .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = { (uint32_t)w, (uint32_t)h, 1 }, .mipLevels = 1, .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED };
    CHECK(vkCreateImage(d, &ii, NULL, &t->image));
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(d, t->image, &mr);
    VkMemoryAllocateInfo ma = { .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = mr.size,
        .memoryTypeIndex = mem_type(pd, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) };
    CHECK(vkAllocateMemory(d, &ma, NULL, &t->mem));
    CHECK(vkBindImageMemory(d, t->image, t->mem, 0));
    fprintf(stderr,"Z img ok\n");
    VkImageViewCreateInfo vi = { .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = t->image, .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 } };
    CHECK(vkCreateImageView(d, &vi, NULL, &t->view));

    VkBufferCreateInfo bi = { .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = (VkDeviceSize)w * h * 4, .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT };
    CHECK(vkCreateBuffer(d, &bi, NULL, &t->stage));
    vkGetBufferMemoryRequirements(d, t->stage, &mr);
    ma.allocationSize = mr.size;
    ma.memoryTypeIndex = mem_type(pd, mr.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    CHECK(vkAllocateMemory(d, &ma, NULL, &t->smem));
    CHECK(vkBindBufferMemory(d, t->stage, t->smem, 0));
    t->w = w; t->h = h;
}

int main(int argc, char **argv)
{
    const char *dname = argc > 1 ? argv[1] : ":0";
    int frames = argc > 2 ? atoi(argv[2]) : 100;
    Display *xd = XOpenDisplay(dname);
    if (!xd) { fprintf(stderr, "cannot open %s\n", dname); return 1; }
    Window root = DefaultRootWindow(xd);
    int W = DisplayWidth(xd, 0), H = DisplayHeight(xd, 0);
    int ev, err;
    if (!XCompositeQueryVersion(xd, &ev, &err))
        fprintf(stderr, "warning: no XComposite\n");
    else
        XCompositeRedirectSubwindows(xd, root, CompositeRedirectAutomatic);

    /* ---- Vulkan ---- */
    VkApplicationInfo ai = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "fleur-vkomp", .apiVersion = VK_API_VERSION_1_2 };
    VkInstanceCreateInfo ic = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai };
    VkInstance inst; CHECK(vkCreateInstance(&ic, NULL, &inst));
    uint32_t npd = 0; vkEnumeratePhysicalDevices(inst, &npd, NULL);
    if (!npd) { fprintf(stderr, "no Vulkan device\n"); return 1; }
    VkPhysicalDevice pd; vkEnumeratePhysicalDevices(inst, &npd, &pd);
    uint32_t nq = 0; vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, NULL);
    VkQueueFamilyProperties *qf = calloc(nq, sizeof *qf);
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, qf);
    uint32_t qi = 0; for (; qi < nq; qi++) if (qf[qi].queueFlags & VK_QUEUE_GRAPHICS_BIT) break;
    float prio = 1.0f;
    VkDeviceQueueCreateInfo dqi = { .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = qi, .queueCount = 1, .pQueuePriorities = &prio };
    const char *dext[] = { "VK_KHR_external_memory", "VK_KHR_external_memory_fd",
        "VK_EXT_external_memory_dma_buf", "VK_KHR_get_memory_requirements2",
        "VK_EXT_image_drm_format_modifier" };
    VkDeviceCreateInfo dci = { .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1, .pQueueCreateInfos = &dqi,
        .enabledExtensionCount = 5, .ppEnabledExtensionNames = dext };
    VkDevice dev; CHECK(vkCreateDevice(pd, &dci, NULL, &dev));
    VkQueue queue; vkGetDeviceQueue(dev, qi, 0, &queue);
    fprintf(stderr,"Z cmd ok\n");
    /* DRM dumb framebuffer for direct panel scanout */
    int drm_fd = -1; int dmafd = -1; unsigned char *dst = NULL; size_t pitch = 0;
    int use_drm = argc > 3 && !strcmp(argv[3], "drm");
    if (use_drm) {
        drm_fd = open("/dev/dri/card0", O_RDWR);
        if (drm_fd < 0) { perror("open drm"); return 2; }
        if (!drmIsMaster(drm_fd)) drmSetMaster(drm_fd);
        drmModeResPtr res = drmModeGetResources(drm_fd);
        int conn = -1;
        for (int i = 0; i < res->count_connectors; i++) {
            drmModeConnectorPtr cc = drmModeGetConnector(drm_fd, res->connectors[i]);
            if (cc && cc->connection == DRM_MODE_CONNECTED &&
                cc->connector_type == DRM_MODE_CONNECTOR_DSI) conn = cc->connector_id;
            if (cc) drmModeFreeConnector(cc);
        }
        drmModeModeInfo mode; memset(&mode, 0, sizeof mode);
        strcpy(mode.name, "native"); mode.clock = 322629;
        mode.hdisplay = 1080; mode.hsync_start = 1100; mode.hsync_end = 1110; mode.htotal = 1120;
        mode.vdisplay = 2400; mode.vsync_start = 2410; mode.vsync_end = 2415; mode.vtotal = 2420;
        struct drm_mode_create_dumb cr; memset(&cr, 0, sizeof cr);
        cr.width = 1080; cr.height = 2400; cr.bpp = 32;
        if (drmIoctl(drm_fd, DRM_IOCTL_MODE_CREATE_DUMB, &cr)) { perror("CREATE_DUMB"); return 4; }
        uint32_t fb = 0;
        if (drmModeAddFB(drm_fd, 1080, 2400, 24, 32, cr.pitch, cr.handle, &fb)) { perror("AddFB"); return 5; }
        if (drmModeSetCrtc(drm_fd, 0x3f, fb, 0, 0, &conn, 1, &mode)) { perror("SetCrtc"); return 6; }
        struct drm_mode_map_dumb m; memset(&m, 0, sizeof m); m.handle = cr.handle;
        if (drmIoctl(drm_fd, DRM_IOCTL_MODE_MAP_DUMB, &m)) { perror("MAP_DUMB"); return 7; }
        dst = mmap(NULL, cr.size, PROT_READ | PROT_WRITE, MAP_SHARED, drm_fd, m.offset);
        if (dst == MAP_FAILED) { perror("mmap"); return 8; }
        pitch = cr.pitch;
        if (drmPrimeHandleToFD(drm_fd, cr.handle, DRM_CLOEXEC | DRM_RDWR, &dmafd))
            { perror("primeHandleToFD"); return 9; }
        fprintf(stderr, "DRM ready master=%d pitch=%zu dmafd=%d\n",
                drmIsMaster(drm_fd), pitch, dmafd);
    }
    /* target image */
    VkImageCreateInfo ii = { .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = { (uint32_t)W, (uint32_t)H, 1 }, .mipLevels = 1, .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = use_drm ? VK_IMAGE_TILING_LINEAR : VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                 (use_drm ? 0 : VK_IMAGE_USAGE_TRANSFER_SRC_BIT),
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED };
    VkExternalMemoryImageCreateInfo exi = {
        .sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO,
        .handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT };
    if (use_drm) ii.pNext = &exi;
    VkImage image; CHECK(vkCreateImage(dev, &ii, NULL, &image));
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev, image, &mr);
    VkImportMemoryFdInfoKHR imf = { .sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR,
        .handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, .fd = dmafd };
    VkMemoryAllocateInfo ma = { .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = mr.size,
        .memoryTypeIndex = mem_type(pd, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) };
    if (use_drm) {
        typedef VkResult (VKAPI_PTR *PFN_getfd)(VkDevice, VkExternalMemoryHandleTypeFlagBits, int, VkMemoryFdPropertiesKHR*);
        PFN_getfd getfd = (PFN_getfd)vkGetDeviceProcAddr(dev, "vkGetMemoryFdPropertiesKHR");
        if (!getfd) { fprintf(stderr, "getfd missing\n"); return 1; }
        VkMemoryFdPropertiesKHR fdp = { .sType = VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR };
        CHECK(getfd(dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, dmafd, &fdp));
        fprintf(stderr, "fdp bits=0x%x imgBits=0x%x size=%llu\n",
                fdp.memoryTypeBits, mr.memoryTypeBits, (unsigned long long)mr.size);
        VkMemoryDedicatedAllocateInfo ded = { .sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO,
                                              .image = image };
        imf.pNext = &ded;
        ma.pNext = &imf;
        ma.allocationSize = mr.size;
        ma.memoryTypeIndex = 0;
    }
    VkDeviceMemory mem; CHECK(vkAllocateMemory(dev, &ma, NULL, &mem));
    fprintf(stderr, "Z mem ok\n");
    CHECK(vkBindImageMemory(dev, image, mem, 0));
    fprintf(stderr, "Z bind ok\n");
    VkImageViewCreateInfo vi = { .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = image, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 } };
    VkImageView view; CHECK(vkCreateImageView(dev, &vi, NULL, &view));

    VkAttachmentDescription ad = { .format = VK_FORMAT_R8G8B8A8_UNORM,
        .samples = VK_SAMPLE_COUNT_1_BIT, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL };
    VkAttachmentReference ar = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sp = { .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount = 1, .pColorAttachments = &ar };
    fprintf(stderr,"Z view ok\n");
    VkRenderPassCreateInfo rpi = { .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount = 1, .pAttachments = &ad, .subpassCount = 1, .pSubpasses = &sp };
    VkRenderPass rp; CHECK(vkCreateRenderPass(dev, &rpi, NULL, &rp));
    VkFramebufferCreateInfo fbi = { .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
        .renderPass = rp, .attachmentCount = 1, .pAttachments = &view,
        .width = (uint32_t)W, .height = (uint32_t)H, .layers = 1 };
    VkFramebuffer fb; CHECK(vkCreateFramebuffer(dev, &fbi, NULL, &fb));

    VkViewport vp = { 0, 0, W, H, 0, 1 };
    VkRect2D sc = { { 0, 0 }, { (uint32_t)W, (uint32_t)H } };
    VkPipelineVertexInputStateCreateInfo vis = { .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    VkPipelineInputAssemblyStateCreateInfo ias = { .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST };
    fprintf(stderr,"Z rp ok\n");
    VkPipelineViewportStateCreateInfo vps = { .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sc };
    VkPipelineRasterizationStateCreateInfo rs = { .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1 };
    VkPipelineMultisampleStateCreateInfo ms = { .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT };
    VkPipelineColorBlendAttachmentState cba = { .colorWriteMask = 0xf };
    VkPipelineColorBlendStateCreateInfo cbs = { .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1, .pAttachments = &cba };
    /* background pipeline */
    VkShaderModule bvs = shader(dev, fullscreen_vert_spv, fullscreen_vert_spv_len);
    VkShaderModule bfs = shader(dev, color_frag_spv, color_frag_spv_len);
    VkPipelineShaderStageCreateInfo bst[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = bvs, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = bfs, .pName = "main" } };
    VkPushConstantRange bpc = { .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT, .offset = 0, .size = 16 };
    VkPipelineLayoutCreateInfo bpli = { .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .pushConstantRangeCount = 1, .pPushConstantRanges = &bpc };
    VkPipelineLayout bpl; CHECK(vkCreatePipelineLayout(dev, &bpli, NULL, &bpl));
    VkGraphicsPipelineCreateInfo bgpi = { .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2, .pStages = bst, .pVertexInputState = &vis, .pInputAssemblyState = &ias,
        .pViewportState = &vps, .pRasterizationState = &rs, .pMultisampleState = &ms,
        .pColorBlendState = &cbs, .layout = bpl, .renderPass = rp, .subpass = 0 };
    VkPipeline bgpipe; CHECK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &bgpi, NULL, &bgpipe));

    /* window pipeline */
    VkShaderModule wvs = shader(dev, quad_vert_spv, quad_vert_spv_len);
    VkShaderModule wfs = shader(dev, tex_frag_spv, tex_frag_spv_len);
    VkPipelineShaderStageCreateInfo wst[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = wvs, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = wfs, .pName = "main" } };
    VkDescriptorSetLayoutBinding dslb = { .binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT };
    VkDescriptorSetLayoutCreateInfo dsli = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1, .pBindings = &dslb };
    VkDescriptorSetLayout dsl; CHECK(vkCreateDescriptorSetLayout(dev, &dsli, NULL, &dsl));
    VkPushConstantRange wpc = { .stageFlags = VK_SHADER_STAGE_VERTEX_BIT, .offset = 0, .size = 32 };
    VkPipelineLayoutCreateInfo wpli = { .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1, .pSetLayouts = &dsl,
        .pushConstantRangeCount = 1, .pPushConstantRanges = &wpc };
    VkPipelineLayout wpl; CHECK(vkCreatePipelineLayout(dev, &wpli, NULL, &wpl));
    VkGraphicsPipelineCreateInfo wgpi = { .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2, .pStages = wst, .pVertexInputState = &vis, .pInputAssemblyState = &ias,
        .pViewportState = &vps, .pRasterizationState = &rs, .pMultisampleState = &ms,
        .pColorBlendState = &cbs, .layout = wpl, .renderPass = rp, .subpass = 0 };
    VkPipeline winpipe; CHECK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &wgpi, NULL, &winpipe));

    VkSamplerCreateInfo sci = { .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = VK_FILTER_LINEAR, .minFilter = VK_FILTER_LINEAR,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE };
    VkSampler sampler; CHECK(vkCreateSampler(dev, &sci, NULL, &sampler));
    VkDescriptorPoolSize psz = { .type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .descriptorCount = MAX_WIN };
    VkDescriptorPoolCreateInfo dpi = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = MAX_WIN, .poolSizeCount = 1, .pPoolSizes = &psz };
    VkDescriptorPool dp; CHECK(vkCreateDescriptorPool(dev, &dpi, NULL, &dp));
    VkDescriptorSetAllocateInfo dai = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &dsl };
    WinTex win[MAX_WIN]; memset(win, 0, sizeof win);
    for (int i = 0; i < MAX_WIN; i++) CHECK(vkAllocateDescriptorSets(dev, &dai, &win[i].ds));
    fprintf(stderr,"Z pipe ok\n");
    VkCommandPoolCreateInfo cpi = { .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = qi };
    VkCommandPool cp; CHECK(vkCreateCommandPool(dev, &cpi, NULL, &cp));
    VkCommandBufferAllocateInfo cai = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = cp, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1 };
    VkCommandBuffer cb; CHECK(vkAllocateCommandBuffers(dev, &cai, &cb));
    /* X image for presentation when not using DRM */
    char *xdata = use_drm ? NULL : malloc((size_t)W * H * 4);
    XImage *xim = use_drm ? NULL : XCreateImage(xd, DefaultVisual(xd, 0), 24, ZPixmap, 0, xdata, W, H, 32, W * 4);

    VkClearValue cv = { .color = { 0.02f, 0.03f, 0.08f, 1.0f } };
    VkRenderPassBeginInfo rpbi = { .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = rp, .framebuffer = fb, .renderArea = { { 0, 0 }, { (uint32_t)W, (uint32_t)H } },
        .clearValueCount = 1, .pClearValues = &cv };
    VkCommandBufferBeginInfo cbi = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    fprintf(stderr,"Z loop\n");
    for (int fr = 0; fr < frames || frames < 0; fr++) {
        /* collect windows */
        Window *kids = NULL; int nk = 0; Window rt, pt;
        XQueryTree(xd, root, &rt, &pt, &kids, (unsigned int *)&nk);
        int n = 0;
        for (int i = 0; i < nk && n < MAX_WIN; i++) {
            XWindowAttributes a;
            if (!XGetWindowAttributes(xd, kids[i], &a)) continue;
            if (a.map_state != IsViewable || a.width < 2 || a.height < 2) continue;
            if (a.override_redirect) continue;
            XWindowAttributes ra; XGetWindowAttributes(xd, root, &ra);
            if (a.x + a.width < 0 || a.y + a.height < 0 || a.x > ra.width || a.y > ra.height) continue;
            WinTex *t = &win[n];
            if (t->w != a.width || t->h != a.height) {
                win_destroy(dev, t);
                win_create(dev, pd, t, a.width, a.height);
            }
            XImage *src = XGetImage(xd, kids[i], 0, 0, a.width, a.height, AllPlanes, ZPixmap);
            if (!src) { n++; continue; }
            void *dst;
            CHECK(vkMapMemory(dev, t->smem, 0, VK_WHOLE_SIZE, 0, &dst));
            for (int y = 0; y < a.height; y++)
                memcpy((char *)dst + (size_t)y * a.width * 4,
                       src->data + (size_t)y * src->bytes_per_line, (size_t)a.width * 4);
            vkUnmapMemory(dev, t->smem);
            XDestroyImage(src);
            VkDescriptorImageInfo dii = { .sampler = sampler, .imageView = t->view,
                                          .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            VkWriteDescriptorSet wds = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet = t->ds, .dstBinding = 0, .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &dii };
            vkUpdateDescriptorSets(dev, 1, &wds, 0, NULL);
            n++;
        }
        if (kids) XFree(kids);
        CHECK(vkResetCommandBuffer(cb, 0));
        CHECK(vkBeginCommandBuffer(cb, &cbi));
        VkImageMemoryBarrier toColor = { .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT, .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .image = image, .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 } };
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                             0, 0, NULL, 0, NULL, 1, &toColor);
        /* upload window textures */
        for (int i = 0; i < n; i++) {
            WinTex *t = &win[i];
            VkImageMemoryBarrier b = { .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                .srcAccessMask = 0, .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                .image = t->image,
                .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 } };
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 0, NULL, 0, NULL, 1, &b);
            VkBufferImageCopy c = { .bufferOffset = 0,
                .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
                .imageExtent = { (uint32_t)t->w, (uint32_t)t->h, 1 } };
            vkCmdCopyBufferToImage(cb, t->stage, t->image,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
            b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                 0, 0, NULL, 0, NULL, 1, &b);
        }
        vkCmdBeginRenderPass(cb, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, bgpipe);
        float bpcv[4] = { 0.5f + fr * 0.05f, 0, 0, 0 };
        vkCmdPushConstants(cb, bpl, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof bpcv, bpcv);
        vkCmdDraw(cb, 3, 1, 0, 0);

        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, winpipe);
        for (int i = 0; i < n; i++) {
            WinTex *t = &win[i];
            XWindowAttributes a;
            /* rect was stored implicitly: re-query is expensive; use saved values below */
            (void)a;
        }
        /* second pass over kids to get geometry aligned with textures */
        Window *kids2 = NULL; int nk2 = 0;
        XQueryTree(xd, root, &rt, &pt, &kids2, (unsigned int *)&nk2);
        int j = 0;
        for (int i = 0; i < nk2 && j < n; i++) {
            XWindowAttributes a;
            if (!XGetWindowAttributes(xd, kids2[i], &a)) continue;
            if (a.map_state != IsViewable || a.width < 2 || a.height < 2 || a.override_redirect) continue;
            float pc[8] = { (float)a.x, (float)a.y, (float)a.width, (float)a.height,
                            (float)W, (float)H, 0, 0 };
            vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, wpl, 0, 1, &win[j].ds, 0, NULL);
            vkCmdPushConstants(cb, wpl, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof pc, pc);
            vkCmdDraw(cb, 6, 1, 0, 0);
            j++;
        }
        if (kids2) XFree(kids2);
        vkCmdEndRenderPass(cb);
        CHECK(vkEndCommandBuffer(cb));
        VkSubmitInfo si = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                            .commandBufferCount = 1, .pCommandBuffers = &cb };
        CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
        CHECK(vkQueueWaitIdle(queue));

        if (fr % 20 == 0) fprintf(stderr, "frame %d windows=%d\n", fr, n);
        usleep(80000);
    }
    printf("VKOMP_OK %dx%d frames=%d\n", W, H, frames);
    return 0;
}
