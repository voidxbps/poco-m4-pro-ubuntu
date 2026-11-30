/* True GPU->scanout probe: render with Mesa Zink (EGL surfaceless, no GLX,
 * no GBM/glamor) into a GL texture, export that texture as a DRM GEM handle
 * via EGL_MESA_drm_image, and scan it out directly. No CPU readback.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <time.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#define W 1080
#define H 2400
#define CHK(c,msg) do { if(!(c)){fprintf(stderr,"FAIL %s:%d %s\n",__FILE__,__LINE__,msg);exit(1);} } while(0)

int main(int argc, char **argv)
{
    int frames = argc > 1 ? atoi(argv[1]) : 180;
    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    CHK(dpy != EGL_NO_DISPLAY, "eglGetDisplay");
    EGLint major, minor;
    CHK(eglInitialize(dpy, &major, &minor), "eglInitialize");
    fprintf(stderr, "EGL %d.%d\n", major, minor);

    fprintf(stderr,"Z egl init\n");
    EGLint cfgattr[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
    EGLConfig cfg; EGLint n;
    CHK(eglChooseConfig(dpy, cfgattr, &cfg, 1, &n) && n > 0, "eglChooseConfig");
    fprintf(stderr,"Z cfg=%d n=%d\n", cfg!=0, n);
    EGLint cattr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, cattr);
    CHK(ctx != EGL_NO_CONTEXT, "eglCreateContext");
    CHK(eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx), "eglMakeCurrent");

    fprintf(stderr,"Z ctx=%p\n", (void*)ctx);
    PFNEGLCREATEIMAGEKHRPROC createImage =
        (PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
    PFNEGLDESTROYIMAGEKHRPROC destroyImage =
        (PFNEGLDESTROYIMAGEKHRPROC)eglGetProcAddress("eglDestroyImageKHR");
    PFNEGLEXPORTDRMIMAGEMESAPROC exportDRM =
        (PFNEGLEXPORTDRMIMAGEMESAPROC)eglGetProcAddress("eglExportDRMImageMESA");
    CHK(createImage && destroyImage && exportDRM, "EGL image/export procs");

    fprintf(stderr,"Z procs\n");
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    fprintf(stderr,"Z tex=%u renderer=%s\n", tex, glGetString(GL_RENDERER));
    EGLImageKHR image = createImage(dpy, ctx, EGL_GL_TEXTURE_2D_KHR,
                                    (EGLClientBuffer)(uintptr_t)tex, NULL);
    CHK(image != EGL_NO_IMAGE_KHR, "eglCreateImageKHR");

    fprintf(stderr,"Z image=%p\n", (void*)image);
    PFNEGLEXPORTDMABUFIMAGEQUERYMESAPROC queryDMABUF =
        (PFNEGLEXPORTDMABUFIMAGEQUERYMESAPROC)eglGetProcAddress("eglExportDMABUFImageQueryMESA");
    PFNEGLEXPORTDMABUFIMAGEMESAPROC exportDMABUF =
        (PFNEGLEXPORTDMABUFIMAGEMESAPROC)eglGetProcAddress("eglExportDMABUFImageMESA");
    CHK(queryDMABUF && exportDMABUF, "dmabuf export procs");
    int fourcc = 0, nplanes = 0;
    EGLint modifier[1] = { 0 };
    fprintf(stderr,"Z before query\n");
    CHK(queryDMABUF(dpy, image, &fourcc, &nplanes, modifier), "queryDMABUF");
    fprintf(stderr,"Z after query fourcc=%x\n",fourcc);
    int fds[4] = { -1, -1, -1, -1 };
    EGLint strides[4] = { 0 }, offsets[4] = { 0 };
    fprintf(stderr,"Z before export\n");
    CHK(exportDMABUF(dpy, image, fds, strides, offsets), "exportDMABUF");
    fprintf(stderr,"Z after export\n");
    fprintf(stderr, "Z dmabuf fourcc=%08x planes=%d mod=%lld fd=%d stride=%d\n",
            fourcc, nplanes, (long long)modifier[0], fds[0], strides[0]);

    int fd = open("/dev/dri/card0", O_RDWR);
    CHK(fd >= 0, "open drm");
    if (!drmIsMaster(fd)) drmSetMaster(fd);
    int handle = 0;
    CHK(drmPrimeFDToHandle(fd, fds[0], (uint32_t *)&handle) == 0, "drmPrimeFDToHandle");
    uint32_t fb = 0, handles[4] = { (uint32_t)handle, 0, 0, 0 };
    uint32_t pitches[4] = { (uint32_t)strides[0], 0, 0, 0 };
    uint32_t offs[4] = { (uint32_t)offsets[0], 0, 0, 0 };
    CHK(drmModeAddFB2(fd, W, H, fourcc, handles, pitches, offs, &fb, 0) == 0, "drmModeAddFB2");
    drmModeResPtr res = drmModeGetResources(fd);
    int conn = -1;
    for (int i = 0; i < res->count_connectors; i++) {
        drmModeConnectorPtr c = drmModeGetConnector(fd, res->connectors[i]);
        if (c && c->connection == DRM_MODE_CONNECTED &&
            c->connector_type == DRM_MODE_CONNECTOR_DSI) conn = c->connector_id;
        if (c) drmModeFreeConnector(c);
    }
    CHK(conn >= 0, "DSI connector");
    drmModeModeInfo mode; memset(&mode, 0, sizeof mode);
    strcpy(mode.name, "native"); mode.clock = 322629;
    mode.hdisplay = 1080; mode.hsync_start = 1100; mode.hsync_end = 1110; mode.htotal = 1120;
    mode.vdisplay = 2400; mode.vsync_start = 2410; mode.vsync_end = 2415; mode.vtotal = 2420;
    CHK(drmModeSetCrtc(fd, 0x3f, fb, 0, 0, (uint32_t *)&conn, 1, &mode) == 0, "drmModeSetCrtc");
    fprintf(stderr, "scanout armed fb=%u conn=%d\n", fb, conn);

    GLuint fbo;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    CHK(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, "FBO incomplete");
    glViewport(0, 0, W, H);

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int i = 0; i < frames; i++) {
        float p = (float)i / frames;
        glClearColor(p, 0.2f, 1.0f - p, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glFinish();
        if (i % 60 == 0) fprintf(stderr, "frame %d\n", i);
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double sec = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
    printf("EGLZERO_OK %d frames %.2fs = %.1f fps\n", frames, sec, frames / sec);
    return 0;
}
