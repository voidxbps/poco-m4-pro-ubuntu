/* Map a DRM framebuffer and paint a test pattern into it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
int main(int argc, char **argv) {
    int fd = open("/dev/dri/card0", O_RDWR);
    if (fd < 0) { perror("open"); return 1; }
    unsigned id = argc > 1 ? strtoul(argv[1], NULL, 0) : 106;
    drmModeFBPtr fb = drmModeGetFB(fd, id);
    if (!fb) { printf("no fb %u\n", id); return 2; }
    printf("fb %u %ux%u pitch=%u bpp=%u handle=%u\n", id, fb->width, fb->height, fb->pitch, fb->bpp, fb->handle);
    struct drm_mode_map_dumb m; memset(&m, 0, sizeof m); m.handle = fb->handle;
    if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &m)) { perror("MAP_DUMB"); return 3; }
    size_t sz = (size_t)fb->pitch * fb->height;
    unsigned char *p = mmap(NULL, sz, PROT_READ|PROT_WRITE, MAP_SHARED, fd, m.offset);
    if (p == MAP_FAILED) { perror("mmap"); return 4; }
    printf("mapped at %p size %zu\n", (void*)p, sz);
    for (unsigned y = 0; y < fb->height; y++) {
        unsigned char *row = p + (size_t)y * fb->pitch;
        for (unsigned x = 0; x < fb->width; x++) {
            unsigned char *q = row + x * 4;
            q[0] = (x * 255) / fb->width;          /* B */
            q[1] = (y * 255) / fb->height;         /* G */
            q[2] = 255 - (x * 255) / fb->width;    /* R */
            q[3] = 255;
        }
    }
    msync(p, sz, MS_SYNC);
    printf("painted\n");
    munmap(p, sz); drmModeFreeFB(fb); close(fd);
    return 0;
}
