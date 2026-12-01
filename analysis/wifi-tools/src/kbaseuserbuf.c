/* Probe mali_kbase BASE_MEM_IMPORT_TYPE_USER_BUFFER (type 3).
 * Imports ordinary CPU-mapped pages into the GPU via get_user_pages — no ION
 * and no dma-buf. If this works, the compositor can render into a CPU-mapped
 * buffer that is also the DRM scanout source, closing the zero-copy loop.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

struct kbase_ioctl_version_check { unsigned short major, minor; };
struct kbase_ioctl_set_flags { unsigned int create_flags; };
struct base_mem_import_user_buffer { unsigned long long ptr; size_t length; };

union kbase_ioctl_mem_import {
    struct {
        unsigned long long flags;
        unsigned long long phandle;
        unsigned int type;
        unsigned int padding;
    } in;
    struct {
        unsigned long long flags;
        unsigned long long gpu_va;
        unsigned long long va_pages;
    } out;
};

#define KC 0x80
#define KBASE_IOCTL_VERSION_CHECK _IOWR(KC, 0, struct kbase_ioctl_version_check)
#define KBASE_IOCTL_SET_FLAGS     _IOW(KC, 1, struct kbase_ioctl_set_flags)
#define KBASE_IOCTL_MEM_IMPORT    _IOWR(KC, 22, union kbase_ioctl_mem_import)
#define USER_BUFFER 3

int main(int argc, char **argv)
{
    size_t len = argc > 1 ? (size_t)atoi(argv[1]) : 1048576;
    int mali = open("/dev/mali0", O_RDWR);
    if (mali < 0) { perror("open mali0"); return 1; }
    struct kbase_ioctl_version_check vc = { .major = 1, .minor = 0 };
    if (ioctl(mali, KBASE_IOCTL_VERSION_CHECK, &vc)) { perror("VERSION_CHECK"); return 2; }
    struct kbase_ioctl_set_flags sf = { .create_flags = 0 };
    if (ioctl(mali, KBASE_IOCTL_SET_FLAGS, &sf)) { perror("SET_FLAGS"); return 3; }
    printf("handshake %u.%u\n", vc.major, vc.minor);

    void *buf = mmap(0, len, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    if (buf == MAP_FAILED) { perror("mmap"); return 4; }
    memset(buf, 0, len);
    struct base_mem_import_user_buffer ub = {
        .ptr = (unsigned long long)(uintptr_t)buf, .length = len
    };
    unsigned long long flagsets[] = {0xC, 0x4, 0x8, 0xF, 0x1C, 0x24, 0x2C, 0x3C, 0x44, 0x4C};
    for (unsigned i = 0; i < sizeof(flagsets)/sizeof(flagsets[0]); i++) {
      union kbase_ioctl_mem_import arg; memset(&arg, 0, sizeof arg);
      arg.in.flags = flagsets[i];
      arg.in.phandle = (unsigned long long)(uintptr_t)&ub;
      arg.in.type = USER_BUFFER;
      arg.in.padding = 0;
      arg.out.va_pages = 0;
      errno = 0;
      if (!ioctl(mali, KBASE_IOCTL_MEM_IMPORT, &arg)) {
        printf("SUCCESS flags=%llx ptr=%p gpu_va=%llx pages=%llu outflags=%llx\n",
               flagsets[i], buf, arg.out.gpu_va, arg.out.va_pages, arg.out.flags);
        return 0;
      }
      printf("flags=%llx rc=%d errno=%d\n", flagsets[i], errno, errno);
    }
    printf("all flagsets failed\n");
    return 5;
}
