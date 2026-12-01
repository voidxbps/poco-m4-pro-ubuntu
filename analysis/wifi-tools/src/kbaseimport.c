/* Probe ION -> mali_kbase UMM import for every ION heap bit.
 * Handshake with kbase (VERSION_CHECK + SET_FLAGS) is required before any
 * MEM_IMPORT ioctl, otherwise the ioctl returns EPERM.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/ioctl.h>

struct ion_allocation_data {
    size_t len;
    size_t align;
    unsigned int heap_id_mask;
    unsigned int flags;
    int handle;
};
struct ion_fd_data { int handle; int fd; };

#define ION_IOC_ALLOC _IOWR('I', 0, struct ion_allocation_data)
#define ION_IOC_SHARE _IOWR('I', 4, struct ion_fd_data)

#define KBASE_IOCTL_TYPE 0x80
struct kbase_ioctl_version_check { unsigned short major, minor; };
#define KBASE_IOCTL_VERSION_CHECK _IOWR(KBASE_IOCTL_TYPE, 0, struct kbase_ioctl_version_check)
struct kbase_ioctl_set_flags { unsigned int create_flags; };
#define KBASE_IOCTL_SET_FLAGS _IOW(KBASE_IOCTL_TYPE, 1, struct kbase_ioctl_set_flags)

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
#define KBASE_IOCTL_MEM_IMPORT _IOWR(KBASE_IOCTL_TYPE, 22, union kbase_ioctl_mem_import)
#define BASE_MEM_IMPORT_TYPE_UMM 2

int main(int argc, char **argv)
{
    unsigned only = argc > 1 ? (unsigned)atoi(argv[1]) : 16;
    int mali = open("/dev/mali0", O_RDWR);
    if (mali < 0) { perror("open mali0"); return 1; }
    struct kbase_ioctl_version_check vc = { .major = 1, .minor = 0 };
    if (ioctl(mali, KBASE_IOCTL_VERSION_CHECK, &vc)) { perror("VERSION_CHECK"); return 2; }
    struct kbase_ioctl_set_flags sf = { .create_flags = 0 };
    if (ioctl(mali, KBASE_IOCTL_SET_FLAGS, &sf)) { perror("SET_FLAGS"); return 3; }
    printf("kbase handshake ok %u.%u\n", vc.major, vc.minor);

    int ion = open("/dev/ion", O_RDONLY);
    if (ion < 0) { perror("open ion"); return 4; }

    for (unsigned h = 0; h < only; h++) {
        if (argc > 1 && h != only - 1) continue;
        struct ion_allocation_data a; memset(&a, 0, sizeof a);
        a.len = 1048576; a.align = 4096; a.heap_id_mask = 1u << h;
        if (ioctl(ion, ION_IOC_ALLOC, &a)) continue;
        struct ion_fd_data sh = { .handle = a.handle, .fd = -1 };
        if (ioctl(ion, ION_IOC_SHARE, &sh)) continue;

        union kbase_ioctl_mem_import arg; memset(&arg, 0, sizeof arg);
        arg.in.flags = 0x4;  /* GPU_RD */
        arg.in.phandle = (unsigned long long)(unsigned int)sh.fd;
        arg.in.type = BASE_MEM_IMPORT_TYPE_UMM;
        arg.in.padding = 0;
        arg.out.va_pages = 256;
        errno = 0;
        int rc = ioctl(mali, KBASE_IOCTL_MEM_IMPORT, &arg);
        printf("heap %u fd %d rc=%d errno=%d\n", h, sh.fd, rc, errno);
        if (!rc) {
            printf("SUCCESS gpu_va=%llx pages=%llu flags=%llx\n",
                   arg.out.gpu_va, arg.out.va_pages, arg.out.flags);
            return 0;
        }
        close(sh.fd);
    }
    printf("no heap worked\n");
    return 5;
}
