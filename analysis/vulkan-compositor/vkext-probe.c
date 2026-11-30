/* Check whether PanVK can import a dma-buf (DRM dumb FB) as a renderable image. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#define CHECK(x) do { VkResult r=(x); if(r!=VK_SUCCESS){fprintf(stderr,"FAIL %s %s=%d\n",#x,r);exit(1);} } while(0)

int main(void)
{
    const char *iext[] = { VK_KHR_EXTERNAL_MEMORY_CAPABILITIES_EXTENSION_NAME,
                           VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME };
    VkApplicationInfo ai = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "fleur-ext-probe", .apiVersion = VK_API_VERSION_1_2 };
    VkInstanceCreateInfo ic = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &ai, .enabledExtensionCount = 2, .ppEnabledExtensionNames = iext };
    VkInstance inst; CHECK(vkCreateInstance(&ic, NULL, &inst));
    uint32_t np = 0; vkEnumeratePhysicalDevices(inst, &np, NULL);
    VkPhysicalDevice pd; vkEnumeratePhysicalDevices(inst, &np, &pd);

    printf("--- external memory capabilities ---\n");
    VkPhysicalDeviceExternalImageFormatInfo ei = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO,
        .handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT };
    VkPhysicalDeviceImageFormatInfo2 ifi = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2,
        .pNext = &ei, .format = VK_FORMAT_R8G8B8A8_UNORM,
        .type = VK_IMAGE_TYPE_2D, .tiling = VK_IMAGE_TILING_LINEAR,
        .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        .flags = 0 };
    VkExternalImageFormatProperties props = {
        .sType = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES };
    VkImageFormatProperties2 f2 = { .sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2,
                                       .pNext = &props };
    VkResult r = vkGetPhysicalDeviceImageFormatProperties2(pd, &ifi, &f2);
    printf("linear  rc=%d compat=0x%x memTypes=0x%x dedicated=%d maxRes=%ux%u\n",
           r, props.externalMemoryProperties.compatibleHandleTypes,
           props.externalMemoryProperties.externalMemoryFeatures,
           props.externalMemoryProperties.exportFromImportedHandleTypes,
           f2.imageFormatProperties.maxExtent.width,
           f2.imageFormatProperties.maxExtent.height);

    ifi.tiling = VK_IMAGE_TILING_OPTIMAL;
    memset(&props, 0, sizeof props); props.sType = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES_KHR;
    f2.pNext = &props;
    r = vkGetPhysicalDeviceImageFormatProperties2(pd, &ifi, &f2);
    printf("optimal rc=%d compat=0x%x features=0x%x dedicated=%d\n",
           r, props.externalMemoryProperties.compatibleHandleTypes,
           props.externalMemoryProperties.externalMemoryFeatures,
           props.externalMemoryProperties.exportFromImportedHandleTypes);

    printf("--- device extension support ---\n");
    uint32_t n = 0;
    vkEnumerateDeviceExtensionProperties(pd, NULL, &n, NULL);
    VkExtensionProperties *ep = calloc(n, sizeof *ep);
    vkEnumerateDeviceExtensionProperties(pd, NULL, &n, ep);
    const char *want[] = { VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME,
                           VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME,
                           VK_EXT_IMAGE_DRM_FORMAT_MODIFIER_EXTENSION_NAME };
    for (unsigned i = 0; i < 3; i++) {
        int found = 0;
        for (uint32_t j = 0; j < n; j++) if (!strcmp(ep[j].extensionName, want[i])) found = 1;
        printf("  %s: %s\n", want[i], found ? "YES" : "NO");
    }
    return 0;
}
