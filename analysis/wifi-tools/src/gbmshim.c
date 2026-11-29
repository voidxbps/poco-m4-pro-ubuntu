/* Force Xorg's GBM BO creation onto the legacy path (valid DRM handle). */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <gbm.h>

typedef struct gbm_bo *(*cf)(struct gbm_device *, uint32_t, uint32_t,
                             uint32_t, uint32_t);

struct gbm_bo *gbm_bo_create_with_modifiers(struct gbm_device *g,
                                            uint32_t w, uint32_t h,
                                            uint32_t fmt, const uint64_t *m,
                                            const unsigned int n)
{
    static cf real;
    if (!real) real = (cf)dlsym(RTLD_NEXT, "gbm_bo_create");
    (void)m; (void)n;
    return real(g, w, h, fmt, GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING);
}

union gbm_bo_handle gbm_bo_get_handle_for_plane(struct gbm_bo *bo, int plane)
{
    union gbm_bo_handle h = gbm_bo_get_handle(bo);
    FILE *f = fopen("/tmp/gbmshim_called", "a");
    if (f) { fprintf(f, "plane %d handle=%u\n", plane, h.u32); fclose(f); }
    return h;
}
