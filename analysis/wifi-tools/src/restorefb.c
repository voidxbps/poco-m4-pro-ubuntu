/* Restore native DSI mode and paint the bound framebuffer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <xf86drm.h>
#include <errno.h>
#include <xf86drmMode.h>
int main(void) {
    int fd = open("/dev/dri/card0", O_RDWR);
    if (fd < 0) { perror("open"); return 1; }
    int mr = drmSetMaster(fd);
    printf("SetMaster rc=%d errno=%d\n", mr, errno);
    drmModeResPtr res = drmModeGetResources(fd);
    int conn_id = -1, enc_id = -1, crtc_id = -1;
    drmModeModeInfo native; memset(&native, 0, sizeof native);
    for (int i = 0; i < res->count_connectors; i++) {
        drmModeConnectorPtr c = drmModeGetConnector(fd, res->connectors[i]);
        if (c && c->connection == DRM_MODE_CONNECTED && c->connector_type == DRM_MODE_CONNECTOR_DSI) {
            conn_id = c->connector_id;
            for (int j = 0; j < c->count_modes; j++) {
                printf("mode %d %s %dx%d htotal=%d vtotal=%d clock=%u\n", j, c->modes[j].name,
                       c->modes[j].hdisplay, c->modes[j].vdisplay,
                       c->modes[j].htotal, c->modes[j].vtotal, c->modes[j].clock);
                if (c->modes[j].htotal < 1200) native = c->modes[j];
                /* build native timing manually */
            }
            if (c->count_encoders) enc_id = c->encoders[0];
        }
        if (c) drmModeFreeConnector(c);
    }
    memset(&native, 0, sizeof native);
    strcpy(native.name, "1080x2400-native");
    native.clock = 322629;
    native.hdisplay = 1080; native.hsync_start = 1100; native.hsync_end = 1110; native.htotal = 1120;
    native.vdisplay = 2400; native.vsync_start = 2410; native.vsync_end = 2415; native.vtotal = 2420;
    native.flags = 0;
    printf("conn=%d enc=%d native=%s htotal=%d\n", conn_id, enc_id, native.name, native.htotal);
    if (conn_id < 0 || !native.htotal) return 2;
    drmModeEncoderPtr e = drmModeGetEncoder(fd, enc_id);
    crtc_id = e->crtc_id; drmModeFreeEncoder(e);
    printf("crtc=%d\n", crtc_id);
    drmModeCrtcPtr crtc = drmModeGetCrtc(fd, crtc_id);
    unsigned fb_id = 106;
    printf("current fb=%u\n", fb_id);
    drmModeFreeCrtc(crtc);
    int r = drmModeSetCrtc(fd, crtc_id, fb_id, 0, 0, &conn_id, 1, &native);
    printf("SetCrtc rc=%d errno=%d\n", r, errno);
    if (r) return 3;
    /* repaint current fb */
    drmModeFBPtr fb = drmModeGetFB(fd, fb_id);
    if (!fb) { printf("no fb\n"); return 4; }
    printf("fb %ux%u pitch=%u handle=%u\n", fb->width, fb->height, fb->pitch, fb->handle);
    struct drm_mode_map_dumb m; memset(&m, 0, sizeof m); m.handle = fb->handle;
    if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &m)) { perror("MAP_DUMB"); return 5; }
    size_t sz = (size_t)fb->pitch * fb->height;
    unsigned char *p = mmap(NULL, sz, PROT_READ|PROT_WRITE, MAP_SHARED, fd, m.offset);
    if (p == MAP_FAILED) { perror("mmap"); return 6; }
    for (unsigned y = 0; y < fb->height; y++) {
        unsigned char *row = p + (size_t)y * fb->pitch;
        for (unsigned x = 0; x < fb->width; x++) {
            unsigned char *q = row + x * 4;
            q[0] = (x * 255) / fb->width;
            q[1] = (y * 255) / fb->height;
            q[2] = 255 - (x * 255) / fb->width;
            q[3] = 255;
        }
    }
    msync(p, sz, MS_SYNC);
    printf("painted fb %u\n", fb_id);
    munmap(p, sz); drmModeFreeFB(fb); drmModeFreeResources(res); close(fd);
    return 0;
}
