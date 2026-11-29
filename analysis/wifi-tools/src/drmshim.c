/* Forward drmModeAddFB2WithModifiers to legacy drmModeAddFB2. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <drm_mode.h>

typedef int (*addfb2_fn)(int, uint32_t, uint32_t, uint32_t,
                         const uint32_t *, const uint32_t *, const uint32_t *,
                         uint32_t *, uint32_t);

int drmModeAddFB2WithModifiers(int fd, uint32_t width, uint32_t height,
                               uint32_t pixel_format,
                               const uint32_t bo_handles[4],
                               const uint32_t pitches[4],
                               const uint32_t offsets[4],
                               const uint64_t modifier[4],
                               uint32_t *buf_id, uint32_t flags)
{
    static addfb2_fn real;
    if (!real) real = (addfb2_fn)dlsym(RTLD_NEXT, "drmModeAddFB2");
    (void)modifier;
    return real(fd, width, height, pixel_format, bo_handles, pitches,
                offsets, buf_id, flags);
}
