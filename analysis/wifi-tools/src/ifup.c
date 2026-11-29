/* Minimal interface up/down tool: ifup <name> [up|down] */
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <net/if.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { perror("socket"); return 1; }
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, argv[1], IFNAMSIZ - 1);
    if (ioctl(fd, SIOCGIFFLAGS, &ifr) < 0) { perror("get flags"); return 1; }
    if (argc > 2 && !strcmp(argv[2], "down")) ifr.ifr_flags &= ~IFF_UP;
    else ifr.ifr_flags |= IFF_UP;
    if (ioctl(fd, SIOCSIFFLAGS, &ifr) < 0) { perror("set flags"); return 1; }
    printf("%s %s\n", argv[1], (ifr.ifr_flags & IFF_UP) ? "UP" : "DOWN");
    close(fd);
    return 0;
}
