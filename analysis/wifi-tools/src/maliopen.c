/* Basic Mali device probe: open, query version via common kbase ioctls. */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <stdlib.h>

/* Mali kbase ioctl encoding (from Arm mali_kbase_ioctl.h, DDK r3x): */
#define KBASE_IOCTL_MAGIC 'M'
/* Try known version query numbers; print results */
int main(void)
{
    int fd = open("/dev/mali0", O_RDWR);
    if (fd < 0) { perror("open /dev/mali0"); return 1; }
    printf("opened /dev/mali0 fd=%d\n", fd);
    unsigned char buf[256];
    memset(buf, 0, sizeof(buf));
    /* common kbase version ioctl _IOR(M, 0, struct) */
    for (int nr = 0; nr < 8; nr++) {
        unsigned long req = (2UL << 30) | (sizeof(buf) << 16) | (KBASE_IOCTL_MAGIC << 8) | nr;
        int r = ioctl(fd, req, buf);
        if (r == 0) {
            printf("ioctl nr=%d ok:", nr);
            for (int i = 0; i < 24; i++) printf(" %02x", buf[i]);
            printf("\n");
        }
    }
    close(fd);
    return 0;
}
