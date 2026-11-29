/* Query Mali kbase kernel driver version via exact ioctls. */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <stdint.h>

#define KBASE_IOCTL_TYPE 0x80
#define KC(x) ((x)<<16)
struct ver { uint16_t major, minor; };
struct ddkver { uint64_t buf; uint32_t size, pad; } __attribute__((packed));
#define KBASE_IOCTL_VERSION_CHECK _IOWR(KBASE_IOCTL_TYPE, 0, struct ver)
#define KBASE_IOCTL_GET_DDK_VERSION _IOW(KBASE_IOCTL_TYPE, 13, struct ddkver)

int main(void)
{
    int fd = open("/dev/mali0", O_RDWR);
    if (fd < 0) { perror("open"); return 1; }
    struct ver v = {0,0};
    int r = ioctl(fd, KBASE_IOCTL_VERSION_CHECK, &v);
    printf("VERSION_CHECK rc=%d major=%u minor=%u errno=%d\n", r, v.major, v.minor, errno);

    char buf[128] = {0};
    struct ddkver d = { .buf = (uint64_t)(uintptr_t)buf, .size = sizeof(buf), .pad = 0 };
    errno = 0;
    r = ioctl(fd, KBASE_IOCTL_GET_DDK_VERSION, &d);
    printf("GET_DDK_VERSION rc=%d errno=%d buf=[%s]\n", r, errno, buf);
    close(fd);
    return 0;
}
