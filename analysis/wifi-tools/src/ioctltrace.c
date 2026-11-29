/* LD_PRELOAD ioctl tracer for Mali version handshake. */
#define _GNU_SOURCE
#include <stdarg.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdint.h>
__attribute__((constructor)) static void init(void){fprintf(stderr,"[TRACE] preload loaded\n");}
#include <sys/ioctl.h>
#include <errno.h>

typedef int (*ioctl_fn)(int, unsigned long, ...);

int ioctl(int fd, unsigned long req, ...) {
    static ioctl_fn real;
    if (!real) real = (ioctl_fn)dlsym(RTLD_NEXT, "ioctl");
    va_list ap; void *arg;
    va_start(ap, req); arg = va_arg(ap, void*); va_end(ap);
    if ((req & 0xff) == 0x80) {
        uint16_t *v = (uint16_t*)arg;
        fprintf(stderr, "[TRACE] kbase ioctl req=0x%lx nr=%lu size=%lu arg=%p half0=%u,%u\n",
                req, (req >> 8) & 0xff, (req >> 16) & 0x1fff, arg, v[0], v[1]);
    }
    int r = real(fd, req, arg);
    if ((req & 0xff) == 0x80) {
        uint16_t *v = (uint16_t*)arg;
        fprintf(stderr, "[TRACE] kbase ioctl rc=%d errno=%d half=%u,%u\n", r, errno, v[0], v[1]);
    }
    return r;
}
