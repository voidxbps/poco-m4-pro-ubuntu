/* Minimal ioctl sender for MTK WMT device nodes. */
#include <fcntl.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    /* usage: mtkioctl <dev> <cmd-hex> <arg-hex> [string] */
    if (argc < 4) {
        fprintf(stderr, "usage: %s <dev> <cmd-hex> <arg-hex> [string]\n", argv[0]);
        return 2;
    }
    const char *dev = argv[1];
    unsigned long cmd = strtoul(argv[2], NULL, 0);
    unsigned long arg = strtoul(argv[3], NULL, 0);
    int fd = open(dev, O_RDWR);
    if (fd < 0) { perror("open"); return 1; }
    unsigned long a = arg;
    if (argc > 4) a = (unsigned long)(uintptr_t)argv[4];
    int r = ioctl(fd, cmd, a);
    printf("ioctl(%s, 0x%lx, 0x%lx) = %d errno=%d (%s)\n",
           dev, cmd, a, r, errno, strerror(errno));
    close(fd);
    return r < 0 ? 1 : 0;
}
