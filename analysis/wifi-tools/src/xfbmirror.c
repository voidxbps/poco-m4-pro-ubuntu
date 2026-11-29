/* Mirror an Xvfb root/composite-overlay window into the MediaTek DRM FB.
 * Must be the FIRST opener of /dev/dri/card0 so it becomes DRM master.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/mman.h>
#include <X11/Xlib.h>
#include <X11/extensions/Xcomposite.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

static void nap(long ms) {
    struct timespec t = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&t, NULL);
}

int main(int argc, char **argv) {
    const char *disp = argc > 1 ? argv[1] : ":0";
    Display *x = NULL;
    for (int i = 0; i < 20 && !x; i++, nap(500)) x = XOpenDisplay(disp);
    if (!x) { printf("no X display %s\n", disp); return 1; }
    Window root = DefaultRootWindow(x);
    XWindowAttributes a; XGetWindowAttributes(x, root, &a);
    printf("X screen %dx%d depth=%d\n", a.width, a.height, a.depth); fflush(stdout);

    int evbase, errbase;
    Window src = root;
    if (XCompositeQueryExtension(x, &evbase, &errbase)) {
        XCompositeRedirectSubwindows(x, root, CompositeRedirectManual);
        Window ov = XCompositeGetOverlayWindow(x, root);
        if (ov) { src = ov; printf("using composite overlay 0x%x\n", (unsigned)ov); }
    }
    /* read attrs of src */
    XWindowAttributes sa; XGetWindowAttributes(x, src, &sa);
    printf("src %dx%d\n", sa.width, sa.height); fflush(stdout);

    int fd = open("/dev/dri/card0", O_RDWR);
    if (fd < 0) { perror("open drm"); return 2; }
    printf("is_master=%d\n", drmIsMaster(fd));
    int r = drmSetMaster(fd);
    printf("SetMaster rc=%d is_master=%d\n", r, drmIsMaster(fd)); fflush(stdout);

    drmModeResPtr res = drmModeGetResources(fd);
    int conn = -1, crtc = -1;
    for (int i = 0; i < res->count_connectors; i++) {
        drmModeConnectorPtr c = drmModeGetConnector(fd, res->connectors[i]);
        if (c && c->connection == DRM_MODE_CONNECTED && c->connector_type == DRM_MODE_CONNECTOR_DSI)
            conn = c->connector_id;
        if (c) drmModeFreeConnector(c);
    }
    if (conn < 0) { printf("no DSI connector\n"); return 3; }
    crtc = 0x3f;  /* DSI CRTC on fleur */
    printf("conn=%d crtc=%d\n", conn, crtc); fflush(stdout);

    drmModeModeInfo mode; memset(&mode, 0, sizeof mode);
    strcpy(mode.name, "native");
    mode.clock = 322629;
    mode.hdisplay = 1080; mode.hsync_start = 1100; mode.hsync_end = 1110; mode.htotal = 1120;
    mode.vdisplay = 2400; mode.vsync_start = 2410; mode.vsync_end = 2415; mode.vtotal = 2420;
    mode.flags = 0;

    struct drm_mode_create_dumb c; memset(&c, 0, sizeof c);
    c.width = 1080; c.height = 2400; c.bpp = 32;
    if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &c)) { perror("CREATE_DUMB"); return 4; }
    uint32_t fb = 0;
    if (drmModeAddFB(fd, 1080, 2400, 24, 32, c.pitch, c.handle, &fb)) { perror("AddFB"); return 5; }
    r = drmModeSetCrtc(fd, crtc, fb, 0, 0, &conn, 1, &mode);
    printf("SetCrtc rc=%d errno=%d fb=%u pitch=%u\n", r, errno, fb, c.pitch); fflush(stdout);
    if (r) return 6;

    struct drm_mode_map_dumb m; memset(&m, 0, sizeof m); m.handle = c.handle;
    if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &m)) { perror("MAP_DUMB"); return 7; }
    unsigned char *dst = mmap(NULL, c.size, PROT_READ|PROT_WRITE, MAP_SHARED, fd, m.offset);
    if (dst == MAP_FAILED) { perror("mmap"); return 8; }
    printf("MIRRORING\n"); fflush(stdout);

    int w = 1080, h = 2400;
    for (;;) {
        XImage *im = XGetImage(x, src, 0, 0, w, h, AllPlanes, ZPixmap);
        if (im) {
            int bpp = im->bits_per_pixel / 8;
            for (int y = 0; y < h; y++) {
                unsigned char *s = (unsigned char*)im->data + y * im->bytes_per_line;
                unsigned char *d = dst + (size_t)y * c.pitch;
                for (int px = 0; px < w; px++, s += bpp, d += 4) {
                    d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = 255;
                }
            }
            XDestroyImage(im);
        }
        static int frames=0;
        if (++frames % 50 == 0) {
            unsigned char *q = dst + (size_t)1200*c.pitch + 600*4;
            FILE*f=fopen("/var/tmp/mirror-px","w");
            if(f){for(int x=0;x<1080;x+=120){unsigned char*p=dst+(size_t)1200*c.pitch+x*4;fprintf(f,"x%d=%02x%02x%02x ",x,p[2],p[1],p[0]);}fprintf(f,"\n");fclose(f);}
        }
        nap(100);
    }
    return 0;
}
