/* Enumerate VK_KHR_display surfaces/modes on PanVK kbase. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#define CHECK(x) do { VkResult r=(x); if(r!=VK_SUCCESS){fprintf(stderr,"FAIL %s:%d %s=%d\n",__FILE__,__LINE__,#x,r);exit(1);} } while(0)

int main(void)
{
    const char *inst_ext[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_DISPLAY_EXTENSION_NAME,
        VK_KHR_GET_DISPLAY_PROPERTIES_2_EXTENSION_NAME,
    };
    VkApplicationInfo ai = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "fleur-display-probe", .apiVersion = VK_API_VERSION_1_2 };
    VkInstanceCreateInfo ic = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &ai, .enabledExtensionCount = 3, .ppEnabledExtensionNames = inst_ext };
    VkInstance inst; CHECK(vkCreateInstance(&ic, NULL, &inst));
    uint32_t np = 0; vkEnumeratePhysicalDevices(inst, &np, NULL);
    VkPhysicalDevice *pds = calloc(np, sizeof *pds); vkEnumeratePhysicalDevices(inst, &np, pds);
    for (uint32_t d = 0; d < np; d++) {
        VkPhysicalDevice pd = pds[d];
        VkPhysicalDeviceProperties prop; vkGetPhysicalDeviceProperties(pd, &prop);
        printf("device %s\n", prop.deviceName);

        uint32_t nd = 0;
        CHECK(vkGetPhysicalDeviceDisplayPropertiesKHR(pd, &nd, NULL));
        printf("displays=%u\n", nd);
        VkDisplayPropertiesKHR *disp = calloc(nd ? nd : 1, sizeof *disp);
        if (nd) CHECK(vkGetPhysicalDeviceDisplayPropertiesKHR(pd, &nd, disp));
        for (uint32_t i = 0; i < nd; i++) {
            printf("  display[%u] name=%s %ux%u phys=%ux%u plane=%u\n", i,
                   disp[i].displayName, disp[i].physicalResolution.width, disp[i].physicalResolution.height,
                   disp[i].physicalDimensions.width, disp[i].physicalDimensions.height);
            uint32_t nm = 0;
            vkGetDisplayModePropertiesKHR(pd, disp[i].display, &nm, NULL);
            printf("    modes=%u\n", nm);
            VkDisplayModePropertiesKHR *modes = calloc(nm ? nm : 1, sizeof *modes);
            if (nm) vkGetDisplayModePropertiesKHR(pd, disp[i].display, &nm, modes);
            for (uint32_t m = 0; m < nm && m < 6; m++)
                printf("      mode[%u] %ux%u refresh=%u.%03u Hz\n", m,
                       modes[m].parameters.visibleRegion.width,
                       modes[m].parameters.visibleRegion.height,
                       modes[m].parameters.refreshRate / 1000, modes[m].parameters.refreshRate % 1000);
            free(modes);
        }
        uint32_t npl = 0;
        vkGetPhysicalDeviceDisplayPlanePropertiesKHR(pd, &npl, NULL);
        printf("planes=%u\n", npl);
        VkDisplayPlanePropertiesKHR *planes = calloc(npl ? npl : 1, sizeof *planes);
        if (npl) vkGetPhysicalDeviceDisplayPlanePropertiesKHR(pd, &npl, planes);
        for (uint32_t p = 0; p < npl; p++) {
            uint32_t ns = 0;
            vkGetDisplayPlaneSupportedDisplaysKHR(pd, p, &ns, NULL);
            printf("  plane[%u] supported_displays=%u current_display=%u stack=%u\n",
                   p, ns, (unsigned)(uintptr_t)planes[p].currentDisplay,
                   planes[p].currentStackIndex);
        }
        free(planes); free(disp);
    }
    return 0;
}
