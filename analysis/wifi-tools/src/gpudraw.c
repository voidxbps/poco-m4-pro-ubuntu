/* EGL surfaceless GLES draw + readback probe for Zink/PanVK. */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <string.h>

#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif

static EGLDisplay dpy;
static EGLContext ctx;
static EGLSurface surf;

static int init(void) {
    EGLint attrs[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
                       EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_NONE };
    EGLint cfgattrs[] = { EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
                          EGL_ALPHA_SIZE, 8, EGL_NONE };
    EGLConfig cfg; EGLint n;
    PFNEGLGETPLATFORMDISPLAYEXTPROC getPlatformDisplay =
        (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    dpy = getPlatformDisplay ? getPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL)
                             : eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!dpy) return 1;
    if (!eglInitialize(dpy, NULL, NULL)) return 1;
    if (!eglChooseConfig(dpy, attrs, &cfg, 1, &n) || n < 1) {
        /* retry with minimal attrs */
        EGLint a2[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE };
        if (!eglChooseConfig(dpy, a2, &cfg, 1, &n) || n < 1) return 2;
    }
    EGLint cba[] = { EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE };
    surf = eglCreatePbufferSurface(dpy, cfg, cba);
    if (!surf) return 3;
    EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
    ctx = eglCreateContext(dpy, cfg, NULL, ca);
    if (!ctx) return 4;
    if (!eglMakeCurrent(dpy, surf, surf, ctx)) return 5;
    return 0;
}

int main(void) {
    int r = init();
    printf("init=%d\n", r);
    if (r) return r;
    printf("VENDOR=%s\nRENDERER=%s\nVERSION=%s\n",
           glGetString(GL_VENDOR), glGetString(GL_RENDERER), glGetString(GL_VERSION));
    glViewport(0, 0, 64, 64);
    glClearColor(0.2f, 0.4f, 0.8f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glFinish();
    unsigned char px[4] = {0};
    glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    printf("pixel=%d,%d,%d,%d (expect ~51,102,204,255)\n", px[0], px[1], px[2], px[3]);
    int err = glGetError();
    printf("glError=%d\n", err);
    eglMakeCurrent(dpy, NULL, NULL, NULL);
    eglDestroyContext(dpy, ctx);
    eglDestroySurface(dpy, surf);
    eglTerminate(dpy);
    return 0;
}
