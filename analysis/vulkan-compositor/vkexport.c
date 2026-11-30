/* Zero-copy Vulkan -> scanout: render into a Vulkan image, export its memory
 * as dma-buf, import that fd into DRM as the scanout framebuffer. No CPU
 * readback and no CPU memcpy at all.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <time.h>
#include <vulkan/vulkan.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include "shaders.h"

#define W 1080
#define H 2400
#define CHECK(x) do { VkResult r=(x); if(r!=VK_SUCCESS){fprintf(stderr,"FAIL %d %s=%d\n",__LINE__,#x,r);exit(1);} } while(0)

static uint32_t mt(VkPhysicalDevice pd, uint32_t bits, VkMemoryPropertyFlags want)
{
    VkPhysicalDeviceMemoryProperties p; vkGetPhysicalDeviceMemoryProperties(pd,&p);
    for(uint32_t i=0;i<p.memoryTypeCount;i++)
        if((bits&(1u<<i))&&(p.memoryTypes[i].propertyFlags&want)==want) return i;
    return 0;
}
static VkShaderModule sh(VkDevice d,const unsigned char*c,size_t n){
    VkShaderModuleCreateInfo ci={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n,.pCode=(const uint32_t*)c};
    VkShaderModule m; CHECK(vkCreateShaderModule(d,&ci,NULL,&m)); return m;
}

int main(int argc,char**argv)
{
    int frames = argc>1?atoi(argv[1]):200;
    const char *iext[]={"VK_KHR_external_memory_capabilities","VK_KHR_get_physical_device_properties2"};
    VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.pApplicationName="fleur-vkexport",.apiVersion=VK_API_VERSION_1_2};
    VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai,
        .enabledExtensionCount=2,.ppEnabledExtensionNames=iext};
    VkInstance inst; CHECK(vkCreateInstance(&ic,NULL,inst?&inst:&inst));
    uint32_t np=0; vkEnumeratePhysicalDevices(inst,&np,NULL);
    VkPhysicalDevice pd; vkEnumeratePhysicalDevices(inst,&np,&pd);
    uint32_t nq=0; vkGetPhysicalDeviceQueueFamilyProperties(pd,&nq,NULL);
    VkQueueFamilyProperties *qf=calloc(nq,sizeof*qf); vkGetPhysicalDeviceQueueFamilyProperties(pd,&nq,qf);
    uint32_t qi=0; for(;qi<nq;qi++) if(qf[qi].queueFlags&VK_QUEUE_GRAPHICS_BIT) break;
    const char *dext[]={"VK_KHR_external_memory","VK_KHR_external_memory_fd",
        "VK_EXT_external_memory_dma_buf","VK_KHR_get_memory_requirements2"};
    float prio=1;
    VkDeviceQueueCreateInfo dqi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=qi,.queueCount=1,.pQueuePriorities=&prio};
    VkDeviceCreateInfo dci={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&dqi,
        .enabledExtensionCount=4,.ppEnabledExtensionNames=dext};
    VkDevice dev; CHECK(vkCreateDevice(pd,&dci,NULL,&dev));
    VkQueue q; vkGetDeviceQueue(dev,qi,0,&q);

    VkExternalMemoryImageCreateInfo exi={.sType=VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO,
        .handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
    VkImageCreateInfo ii={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,
        .format=VK_FORMAT_R8G8B8A8_UNORM,.extent={W,H,1},.mipLevels=1,.arrayLayers=1,
        .samples=VK_SAMPLE_COUNT_1_BIT,.tiling=VK_IMAGE_TILING_LINEAR,
        .usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED,.pNext=&exi};
    VkImage img; CHECK(vkCreateImage(dev,&ii,NULL,&img));
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev,img,&mr);
    VkSubresourceLayout sl; vkGetImageSubresourceLayout(dev,img,&(VkImageSubresource){VK_IMAGE_ASPECT_COLOR_BIT,0,0},&sl);
    fprintf(stderr,"image size=%llu pitch=%llu offset=%llu bits=0x%x\n",
            (unsigned long long)mr.size,(unsigned long long)sl.rowPitch,
            (unsigned long long)sl.offset,mr.memoryTypeBits);
    VkExportMemoryAllocateInfo exm={.sType=VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO,
        .handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
    VkMemoryAllocateInfo ma={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,
        .memoryTypeIndex=2,.pNext=&exm};
    VkDeviceMemory mem; CHECK(vkAllocateMemory(dev,&ma,NULL,&mem));
    CHECK(vkBindImageMemory(dev,img,mem,0));
    VkMemoryGetFdInfoKHR gf={.sType=VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR,.memory=mem,
        .handleType=VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
    typedef VkResult (VKAPI_PTR *PFN_getfd)(VkDevice,const VkMemoryGetFdInfoKHR*,int*);
    PFN_getfd getfd=(PFN_getfd)vkGetDeviceProcAddr(dev,"vkGetMemoryFdKHR");
    int dmafd=-1; CHECK(getfd(dev,&gf,&dmafd));
    fprintf(stderr,"exported dmafd=%d\n",dmafd);

    /* DRM: import the Vulkan dma-buf as scanout FB */
    int fd=open("/dev/dri/card0",O_RDWR); if(fd<0){perror("drm");return 2;}
    if(!drmIsMaster(fd)) drmSetMaster(fd);
    uint32_t gem=0;
    if(drmPrimeFDToHandle(fd,dmafd,&gem)){perror("PrimeFDToHandle");return 3;}
    uint32_t fb=0;
    if(drmModeAddFB(fd,W,H,24,32,(uint32_t)sl.rowPitch,gem,&fb)){perror("AddFB");return 4;}
    drmModeModeInfo mode; memset(&mode,0,sizeof mode);
    strcpy(mode.name,"native"); mode.clock=322629;
    mode.hdisplay=1080;mode.hsync_start=1100;mode.hsync_end=1110;mode.htotal=1120;
    mode.vdisplay=2400;mode.vsync_start=2410;mode.vsync_end=2415;mode.vtotal=2420;
    if(drmModeSetCrtc(fd,0x3f,fb,0,0,(uint32_t[]){0},0,&mode)==-1){
        /* find DSI connector */
        drmModeResPtr res=drmModeGetResources(fd);
        int conn=-1;
        for(int i=0;i<res->count_connectors;i++){
            drmModeConnectorPtr c=drmModeGetConnector(fd,res->connectors[i]);
            if(c&&c->connection==DRM_MODE_CONNECTED&&c->connector_type==DRM_MODE_CONNECTOR_DSI) conn=c->connector_id;
            if(c) drmModeFreeConnector(c);
        }
        printf("conn=%d\n",conn);
        if(drmModeSetCrtc(fd,0x3f,fb,0,0,(uint32_t*)&(uint32_t){conn},1,&mode)){perror("SetCrtc");return 5;}
    }
    fprintf(stderr,"scanout armed gem=%u fb=%u\n",gem,fb);

    /* render pipeline targeting the exported image */
    VkImageViewCreateInfo vi={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=img,
        .viewType=VK_IMAGE_VIEW_TYPE_2D,.format=VK_FORMAT_R8G8B8A8_UNORM,
        .subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
    VkImageView view; CHECK(vkCreateImageView(dev,&vi,NULL,&view));
    VkAttachmentDescription ad={.format=VK_FORMAT_R8G8B8A8_UNORM,.samples=VK_SAMPLE_COUNT_1_BIT,
        .loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR,.storeOp=VK_ATTACHMENT_STORE_OP_STORE,
        .initialLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,.finalLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference ar={0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sp={.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS,.colorAttachmentCount=1,.pColorAttachments=&ar};
    VkRenderPassCreateInfo rpi={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=1,.pAttachments=&ad,
        .subpassCount=1,.pSubpasses=&sp};
    VkRenderPass rp; CHECK(vkCreateRenderPass(dev,&rpi,NULL,&rp));
    VkFramebufferCreateInfo fbi={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.renderPass=rp,
        .attachmentCount=1,.pAttachments=&view,.width=W,.height=H,.layers=1};
    VkFramebuffer fbv; CHECK(vkCreateFramebuffer(dev,&fbi,NULL,&fbv));
    VkShaderModule v=sh(dev,fullscreen_vert_spv,fullscreen_vert_spv_len);
    VkShaderModule f=sh(dev,color_frag_spv,color_frag_spv_len);
    VkPipelineShaderStageCreateInfo st[2]={
        {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=v,.pName="main"},
        {.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=f,.pName="main"}};
    VkPushConstantRange pcr={.stageFlags=VK_SHADER_STAGE_FRAGMENT_BIT,.offset=0,.size=16};
    VkPipelineLayoutCreateInfo pli={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.pushConstantRangeCount=1,.pPushConstantRanges=&pcr};
    VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(dev,&pli,NULL,&pl));
    VkViewport vp={0,0,W,H,0,1}; VkRect2D sc={{0,0},{W,H}};
    VkPipelineVertexInputStateCreateInfo vis={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ias={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkPipelineViewportStateCreateInfo vps={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.pViewports=&vp,.scissorCount=1,.pScissors=&sc};
    VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.lineWidth=1};
    VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
    VkPipelineColorBlendAttachmentState cba={.colorWriteMask=0xf};
    VkPipelineColorBlendStateCreateInfo cbs={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=1,.pAttachments=&cba};
    VkGraphicsPipelineCreateInfo gpi={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.stageCount=2,.pStages=st,
        .pVertexInputState=&vis,.pInputAssemblyState=&ias,.pViewportState=&vps,.pRasterizationState=&rs,
        .pMultisampleState=&ms,.pColorBlendState=&cbs,.layout=pl,.renderPass=rp,.subpass=0};
    VkPipeline pipe; CHECK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&gpi,NULL,&pipe));
    VkCommandPoolCreateInfo cpi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=qi};
    VkCommandPool cp; CHECK(vkCreateCommandPool(dev,&cpi,NULL,&cp));
    VkCommandBufferAllocateInfo cai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,
        .level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    VkCommandBuffer cb; CHECK(vkAllocateCommandBuffers(dev,&cai,&cb));
    VkClearValue cv={.color={0.02f,0.03f,0.08f,1}};
    struct timespec t0,t1; clock_gettime(CLOCK_MONOTONIC,&t0);
    for(int fr=0;fr<frames;fr++){
        CHECK(vkResetCommandBuffer(cb,0));
        VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        CHECK(vkBeginCommandBuffer(cb,&bi));
        VkRenderPassBeginInfo rbi={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=rp,.framebuffer=fbv,
            .renderArea={{0,0},{W,H}},.clearValueCount=1,.pClearValues=&cv};
        vkCmdBeginRenderPass(cb,&rbi,VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe);
        float pc[4]={0.5f+fr*0.05f,0,0,0};
        vkCmdPushConstants(cb,pl,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof pc,pc);
        vkCmdDraw(cb,3,1,0,0);
        vkCmdEndRenderPass(cb);
        CHECK(vkEndCommandBuffer(cb));
        VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};
        CHECK(vkQueueSubmit(q,1,&si,VK_NULL_HANDLE));
        CHECK(vkQueueWaitIdle(q));
        if(fr%60==0) fprintf(stderr,"frame %d\n",fr);
    }
    clock_gettime(CLOCK_MONOTONIC,&t1);
    double sec=(t1.tv_sec-t0.tv_sec)+(t1.tv_nsec-t0.tv_nsec)/1e9;
    printf("VEXPORT_OK %d frames in %.2fs = %.1f fps\n",frames,sec,frames/sec);
    return 0;
}
