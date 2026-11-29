/* Take DRM master, set native DSI mode, paint scanout buffer. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/mman.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

int main(void) {
    int fd = open("/dev/dri/card0", O_RDWR);
    if (fd < 0) { perror("open"); return 1; }
    printf("is_master=%d\n", drmIsMaster(fd));
    int r = drmSetMaster(fd);
    printf("SetMaster rc=%d errno=%d is_master=%d\n", r, errno, drmIsMaster(fd));

    drmModeResPtr res = drmModeGetResources(fd);
    int conn = -1, enc = -1, crtc = -1;
    for (int i = 0; i < res->count_connectors; i++) {
        drmModeConnectorPtr c = drmModeGetConnector(fd, res->connectors[i]);
        if (c && c->connection == DRM_MODE_CONNECTED && c->connector_type == DRM_MODE_CONNECTOR_DSI) {
            conn = c->connector_id;
            if (c->count_encoders) enc = c->encoders[0];
        }
        if (c) drmModeFreeConnector(c);
    }
    drmModeEncoderPtr e = drmModeGetEncoder(fd, enc); crtc = e->crtc_id; drmModeFreeEncoder(e);
    printf("conn=%d crtc=%d\n", conn, crtc);

    /* Native timing */
    drmModeModeInfo mode; memset(&mode, 0, sizeof mode);
    strcpy(mode.name, "native");
    mode.clock = 322629;
    mode.hdisplay = 1080; mode.hsync_start = 1100; mode.hsync_end = 1110; mode.htotal = 1120;
    mode.vdisplay = 2400; mode.vsync_start = 2410; mode.vsync_end = 2415; mode.vtotal = 2420;
    mode.flags = 0;

    struct drm_mode_create_dumb c; memset(&c, 0, sizeof c);
    c.width = 1080; c.height = 2400; c.bpp = 32;
    r = drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &c);
    printf("CREATE_DUMB rc=%d size=%u pitch=%u handle=%u\n", r, c.size, c.pitch, c.handle);
    if (r) return 2;

    uint32_t fb = 0;
    r = drmModeAddFB(fd, 1080, 2400, 24, 32, c.pitch, c.handle, &fb);
    printf("AddFB rc=%d fb=%u\n", r, fb);
    if (r) return 3;

    r = drmModeSetCrtc(fd, crtc, fb, 0, 0, &conn, 1, &mode);
    printf("SetCrtc rc=%d errno=%d\n", r, errno);
    if (r) return 4;

    struct drm_mode_map_dumb m; memset(&m, 0, sizeof m); m.handle = c.handle;
    r = drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &m);
    if (r) { perror("MAP_DUMB"); return 5; }
    unsigned char *p = mmap(NULL, c.size, PROT_READ|PROT_WRITE, MAP_SHARED, fd, m.offset);
    if (p == MAP_FAILED) { perror("mmap"); return 6; }
    for (unsigned y = 0; y < 2400; y++) {
        unsigned char *row = p + (size_t)y * c.pitch;
        for (unsigned x = 0; x < 1080; x++) {
            unsigned char *q = row + x * 4;
            q[0] = (x * 255) / 1080;
            q[1] = (y * 255) / 2400;
            q[2] = 255 - (x * 255) / 1080;
            q[3] = 255;
        }
    }
    msync(p, c.size, MS_SYNC);
    printf("PAINTED fb=%u\n", fb);
    fflush(stdout);
    sleep(300);  /* hold master + scanout */
    return 0;
}
