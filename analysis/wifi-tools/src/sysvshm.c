/* Minimal SysV shared-memory compatibility shim for the fleur phone kernel.
 * The MediaTek Android kernel has CONFIG_SYSV_IPC disabled (shmget returns
 * ENOSYS), but POSIX shm (/dev/shm tmpfs) works. PostgreSQL 12 only needs
 * shmget/shmat/shmdt/shmctl; its semaphores are POSIX already.
 *
 * Build: gcc -shared -fPIC -o /usr/local/lib/sysvshm.so sysvshm.c -lrt -ldl
 * Use:   LD_PRELOAD=/usr/local/lib/sysvshm.so <program>
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <sys/stat.h>
#include <unistd.h>

#define PREFIX "/fleur-shm."

static void shim_name(char *out, size_t n, int id)
{
    snprintf(out, n, "%s%d", PREFIX, id);
}

/* Larger segments are prefixed with a page storing the real size. */
#define HDR SZ_MAX_ALIGN
#define SZ_MAX_ALIGN 4096

int shmget(key_t key, size_t size, int shmflg)
{
    int create = shmflg & IPC_CREAT;
    int excl = shmflg & IPC_EXCL;
    char name[64];
    shim_name(name, sizeof name, (int)key);

    int fd = shm_open(name, create ? (O_CREAT | O_RDWR) : O_RDWR, 0600);
    if (fd < 0) {
        if (create && errno == ENOENT) errno = ENOENT;
        return -1;
    }
    if (create && excl) {
        struct stat st;
        if (fstat(fd, &st) == 0 && st.st_size > 0) {
            close(fd);
            errno = EEXIST;
            return -1;
        }
    }
    if (create && size) {
        if (ftruncate(fd, (off_t)(size + SZ_MAX_ALIGN)) < 0) {
            int e = errno; close(fd); errno = e; return -1;
        }
        void *hdr = mmap(NULL, SZ_MAX_ALIGN, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (hdr != MAP_FAILED) {
            memcpy(hdr, &size, sizeof size);
            munmap(hdr, SZ_MAX_ALIGN);
        }
    }
    close(fd);
    return (int)key;
}

void *shmat(int shmid, const void *addr, int shmflg)
{
    (void)addr;
    char name[64];
    shim_name(name, sizeof name, shmid);
    int fd = shm_open(name, O_RDWR, 0600);
    if (fd < 0) return (void *)-1;
    struct stat st;
    if (fstat(fd, &st) < 0) { int e = errno; close(fd); errno = e; return (void *)-1; }
    size_t total = (size_t)st.st_size;
    void *p = mmap(NULL, total, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    int e = errno;
    close(fd);
    if (p == MAP_FAILED) { errno = e; return (void *)-1; }
    return (char *)p + SZ_MAX_ALIGN;
}

int shmdt(const void *shmaddr)
{
    size_t size;
    memcpy(&size, (const char *)shmaddr - SZ_MAX_ALIGN, sizeof size);
    if (size == 0 || size > (1ULL << 40)) { errno = EINVAL; return -1; }
    return munmap((void *)((const char *)shmaddr - SZ_MAX_ALIGN), size + SZ_MAX_ALIGN);
}

int shmctl(int shmid, int cmd, struct shmid_ds *buf)
{
    char name[64];
    shim_name(name, sizeof name, shmid);
    switch (cmd) {
    case IPC_RMID:
        return shm_unlink(name);
    case IPC_STAT:
        if (!buf) { errno = EFAULT; return -1; }
        memset(buf, 0, sizeof *buf);
        buf->shm_perm.__key = (key_t)shmid;
        return 0;
    case IPC_SET:
        return 0;
    default:
        errno = EINVAL;
        return -1;
    }
}
