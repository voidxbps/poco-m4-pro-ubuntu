/* Dump DRM connector/CRTC/framebuffer scanout state. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

int main(void) {
    int fd = drmOpen("mediatek", NULL);
    if (fd < 0) fd = open("/dev/dri/card0", O_RDWR);
    if (fd < 0) { perror("drmOpen"); return 1; }
    drmModeResPtr res = drmModeGetResources(fd);
    if (!res) { perror("GetResources"); return 2; }
    printf("fbs=%d crtcs=%d connectors=%d encoders=%d\n",
           res->count_fbs, res->count_crtcs, res->count_connectors, res->count_encoders);
    for (int i = 0; i < res->count_connectors; i++) {
        drmModeConnectorPtr c = drmModeGetConnector(fd, res->connectors[i]);
        if (!c) continue;
        printf("connector %d type=%d status=%s encoders=%d modes=%d\n",
               c->connector_id, c->connector_type,
               c->connection == DRM_MODE_CONNECTED ? "connected" : "disconnected",
               c->count_encoders, c->count_modes);
        drmModeEncoderPtr e = c->count_encoders ? drmModeGetEncoder(fd, c->encoders[0]) : NULL;
        if (e) {
            printf("  encoder %d crtc_id=0x%x\n", e->encoder_id, e->crtc_id);
            drmModeCrtcPtr crtc = drmModeGetCrtc(fd, e->crtc_id);
            if (crtc) {
                printf("  crtc mode=%s %dx%d fb=%u x=%d y=%d\n",
                       crtc->mode.name, crtc->mode.hdisplay, crtc->mode.vdisplay,
                       crtc->buffer_id, crtc->x, crtc->y);
                printf("  timing: hsync %d-%d htotal %d vsync %d-%d vtotal %d flags 0x%x clock %u\n",
                       crtc->mode.hsync_start, crtc->mode.hsync_end, crtc->mode.htotal,
                       crtc->mode.vsync_start, crtc->mode.vsync_end, crtc->mode.vtotal,
                       crtc->mode.flags, crtc->mode.clock);
                drmModeFBPtr fb = drmModeGetFB(fd, crtc->buffer_id);
                if (fb) {
                    printf("  fb %ux%u pitch=%u bpp=%u depth=%u handle=%u\n",
                           fb->width, fb->height, fb->pitch, fb->bpp, fb->depth, fb->handle);
                    struct drm_mode_map_dumb m = { .handle = fb->handle };
                    if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &m) == 0) {
                        void *p = mmap(NULL, fb->pitch * fb->height, PROT_READ, MAP_SHARED, fd, m.offset);
                        if (p != MAP_FAILED) {
                            unsigned char *px = p;
                            printf("  corner px: %02x%02x%02x center: %02x%02x%02x\n",
                                   px[2],px[1],px[0],
                                   px[(fb->height/2)*fb->pitch+(fb->width/2)*4+2],
                                   px[(fb->height/2)*fb->pitch+(fb->width/2)*4+1],
                                   px[(fb->height/2)*fb->pitch+(fb->width/2)*4]);
                            munmap(p, fb->pitch * fb->height);
                        } else printf("  mmap failed\n");
                    } else printf("  MAP_DUMB failed\n");
                    drmModeFreeFB(fb);
                } else printf("  no fb %u\n", crtc->buffer_id);
                drmModeFreeCrtc(crtc);
            } else printf("  no crtc\n");
            drmModeFreeEncoder(e);
        }
        drmModeFreeConnector(c);
    }
    drmModeFreeResources(res);
    close(fd);
    return 0;
}
