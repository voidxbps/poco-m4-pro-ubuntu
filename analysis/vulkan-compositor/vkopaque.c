/* Test Vulkan OPAQUE_FD import of a DRM dumb framebuffer.
 * compat mask from extfmt probe was 0x201 = OPAQUE_FD(0x1)|DMA_BUF(0x200).
 * DMA_BUF import crashed; this tests the other supported handle type.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include "shaders.h"

#define W 64
#define H 64
#define CHECK(x) do { VkResult r=(x); if(r!=VK_SUCCESS){fprintf(stderr,"FAIL %d %s=%d\n",__LINE__,#x,r);exit(1);} } while(0)

static uint32_t mt(VkPhysicalDevice pd, uint32_t bits, VkMemoryPropertyFlags want){
    VkPhysicalDeviceMemoryProperties p; vkGetPhysicalDeviceMemoryProperties(pd,&p);
    for(uint32_t i=0;i<p.memoryTypeCount;i++)
        if((bits&(1u<<i))&&(p.memoryTypes[i].propertyFlags&want)==want) return i;
    return 0;
}
static VkShaderModule sh(VkDevice d,const unsigned char*c,size_t n){
    VkShaderModuleCreateInfo ci={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n,.pCode=(const uint32_t*)c};
    VkShaderModule m; CHECK(vkCreateShaderModule(d,&ci,NULL,&m)); return m;
}

int main(void)
{
    /* DRM dumb FB + prime fd */
    int drm=open("/dev/dri/card0",O_RDWR); if(drm<0){perror("drm");return 1;}
    struct drm_mode_create_dumb c; memset(&c,0,sizeof c);
    c.width=W; c.height=H; c.bpp=32;
    if(drmIoctl(drm,DRM_IOCTL_MODE_CREATE_DUMB,&c)){perror("CREATE_DUMB");return 2;}
    int fd=-1;
    if(drmPrimeHandleToFD(drm,c.handle,DRM_CLOEXEC|DRM_RDWR,&fd)){perror("PrimeFDToHandle");return 3;}
    printf("drm handle=%u pitch=%u fd=%d\n",c.handle,c.pitch,fd);

    const char *iext[]={"VK_KHR_external_memory_capabilities","VK_KHR_get_physical_device_properties2"};
    VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.pApplicationName="opaque",.apiVersion=VK_API_VERSION_1_2};
    VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai,
        .enabledExtensionCount=2,.ppEnabledExtensionNames=iext};
    VkInstance inst; CHECK(vkCreateInstance(&ic,NULL,&inst));
    uint32_t np=0; vkEnumeratePhysicalDevices(inst,&np,NULL);
    VkPhysicalDevice pd; vkEnumeratePhysicalDevices(inst,&np,&pd);
    uint32_t nq=0; vkGetPhysicalDeviceQueueFamilyProperties(pd,&nq,NULL);
    VkQueueFamilyProperties *qf=calloc(nq,sizeof*qf); vkGetPhysicalDeviceQueueFamilyProperties(pd,&nq,qf);
    uint32_t qi=0; for(;qi<nq;qi++) if(qf[qi].queueFlags&VK_QUEUE_GRAPHICS_BIT) break;
    const char *dext[]={"VK_KHR_external_memory","VK_KHR_external_memory_fd","VK_KHR_get_memory_requirements2"};
    float prio=1;
    VkDeviceQueueCreateInfo dqi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=qi,.queueCount=1,.pQueuePriorities=&prio};
    VkDeviceCreateInfo dci={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&dqi,
        .enabledExtensionCount=3,.ppEnabledExtensionNames=dext};
    VkDevice dev; CHECK(vkCreateDevice(pd,&dci,NULL,&dev));
    VkQueue q; vkGetDeviceQueue(dev,qi,0,&q);

    VkExternalMemoryImageCreateInfo exi={.sType=VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO,
        .handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT_KHR};
    VkImageCreateInfo ii={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,
        .format=VK_FORMAT_R8G8B8A8_UNORM,.extent={W,H,1},.mipLevels=1,.arrayLayers=1,
        .samples=VK_SAMPLE_COUNT_1_BIT,.tiling=VK_IMAGE_TILING_LINEAR,
        .usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
        .initialLayout=VK_IMAGE_LAYOUT_UNDEFINED,.pNext=&exi};
    VkImage img; CHECK(vkCreateImage(dev,&ii,NULL,&img));
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev,img,&mr);
    printf("img bits=0x%x size=%llu align=%llu\n",mr.memoryTypeBits,(unsigned long long)mr.size,(unsigned long long)mr.alignment);

    typedef VkResult (VKAPI_PTR *PFN_getfdprops)(VkDevice,VkExternalMemoryHandleTypeFlagBits,int,VkMemoryFdPropertiesKHR*);
    PFN_getfdprops getfdprops=(PFN_getfdprops)vkGetDeviceProcAddr(dev,"vkGetMemoryFdPropertiesKHR");
    if(!getfdprops){fprintf(stderr,"no getfdprops\n");return 4;}
    VkMemoryFdPropertiesKHR fdp={.sType=VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR};
    CHECK(getfdprops(dev,VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT_KHR,fd,&fdp));
    printf("fdp bits=0x%x\n",fdp.memoryTypeBits);

    VkImportMemoryFdInfoKHR imf={.sType=VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR,
        .handleType=VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT_KHR,.fd=fd};
    VkMemoryAllocateInfo ma={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,
        .memoryTypeIndex=mt(pd,fdp.memoryTypeBits&mr.memoryTypeBits,0),.pNext=&imf};
    VkDeviceMemory mem; CHECK(vkAllocateMemory(dev,&ma,NULL,&mem));
    printf("OPAQUE_FD import OK memtype=%u\n",ma.memoryTypeIndex);
    return 0;
}
