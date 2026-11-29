/* Minimal DHCP client: minidhcp <ifname> — discover, request, configure IP. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/udp.h>
#include <net/if.h>
#include <arpa/inet.h>

#define DHCP_SERVER 67
#define DHCP_CLIENT 68

struct dhcp {
    unsigned char op, htype, hlen, hops;
    unsigned int xid;
    unsigned short secs, flags;
    unsigned int ciaddr, yiaddr, siaddr, giaddr;
    unsigned char chaddr[16];
    char sname[64], file[128];
    unsigned char magic[4];
    unsigned char opts[1024];
} __attribute__((packed));

static int add_opt(unsigned char *p, int code, int len, const void *val) {
    p[0] = code; p[1] = len;
    if (len) memcpy(p+2, val, len);
    return len + 2;
}

int main(int argc, char **argv) {
    const char *ifname = argc > 1 ? argv[1] : "wlan0";
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct ifreq ifr; memset(&ifr,0,sizeof(ifr));
    strncpy(ifr.ifr_name, ifname, IFNAMSIZ-1);
    if (ioctl(s, SIOCGIFHWADDR, &ifr) < 0) { perror("hwaddr"); return 1; }
    unsigned char mac[6]; memcpy(mac, ifr.ifr_hwaddr.sa_data, 6);
    close(s);

    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof(one));
    setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, ifname, strlen(ifname)+1);
    struct sockaddr_in addr; memset(&addr,0,sizeof(addr));
    addr.sin_family = AF_INET; addr.sin_port = htons(DHCP_CLIENT);
    addr.sin_addr.s_addr = INADDR_ANY;
    if (bind(fd, (void*)&addr, sizeof(addr)) < 0) { perror("bind"); return 1; }

    unsigned int xid = (unsigned int)time(NULL);
    struct dhcp pkt; memset(&pkt,0,sizeof(pkt));
    pkt.op = 1; pkt.htype = 1; pkt.hlen = 6; pkt.xid = htonl(xid);
    memcpy(pkt.chaddr, mac, 6);
    pkt.magic[0]=99; pkt.magic[1]=130; pkt.magic[2]=83; pkt.magic[3]=99;
    unsigned char *o = pkt.opts;
    o += add_opt(o, 53, 1, (unsigned char[]){1}); /* DISCOVER */
    o += add_opt(o, 55, 3, (unsigned char[]){1,3,6}); /* subnet,router,dns */
    *o++ = 255;

    struct sockaddr_in dest; memset(&dest,0,sizeof(dest));
    dest.sin_family = AF_INET; dest.sin_port = htons(DHCP_SERVER);
    dest.sin_addr.s_addr = INADDR_BROADCAST;
    int sent = sendto(fd, &pkt, (o - (unsigned char*)&pkt), 0, (void*)&dest, sizeof(dest));
    printf("DISCOVER sent=%d, xid=%x, len=%ld\n", sent, xid, (long)(o - (unsigned char*)&pkt));
    if (sent < 0) perror("sendto");

    unsigned char buf[2048];
    struct timeval tv = {5,0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    int n = recvfrom(fd, buf, sizeof(buf), 0, NULL, NULL);
    if (n < 0) { perror("recv offer"); return 1; }
    struct dhcp *r = (void*)buf;
    unsigned int yiaddr = r->yiaddr;
    printf("OFFER ip=%s\n", inet_ntoa(*(struct in_addr*)&yiaddr));

    /* REQUEST */
    memset(&pkt,0,sizeof(pkt));
    pkt.op=1; pkt.htype=1; pkt.hlen=6; pkt.xid=htonl(xid);
    memcpy(pkt.chaddr, mac, 6);
    pkt.magic[0]=99; pkt.magic[1]=130; pkt.magic[2]=83; pkt.magic[3]=99;
    o = pkt.opts;
    o += add_opt(o, 53, 1, (unsigned char[]){3}); /* REQUEST */
    unsigned char req[4]; memcpy(req, &yiaddr, 4);
    o += add_opt(o, 50, 4, req); /* requested IP */
    *o++ = 255;
    sendto(fd, &pkt, (o - (unsigned char*)&pkt), 0, (void*)&dest, sizeof(dest));

    n = recvfrom(fd, buf, sizeof(buf), 0, NULL, NULL);
    if (n < 0) { perror("recv ack"); return 1; }
    r = (void*)buf;
    yiaddr = r->yiaddr;
    printf("ACK ip=%s\n", inet_ntoa(*(struct in_addr*)&yiaddr));

    /* parse options for router, mask, dns */
    unsigned int mask=0, router=0, dns=0;
    unsigned char *p = r->opts;
    while (p < buf+n && *p != 255) {
        int code=p[0], len=p[1];
        if (code==1 && len==4) memcpy(&mask,p+2,4);
        if (code==3 && len>=4) memcpy(&router,p+2,4);
        if (code==6 && len>=4) memcpy(&dns,p+2,4);
        p += len+2;
    }
    printf("mask=%s router=%s dns=%s\n",
        inet_ntoa(*(struct in_addr*)&mask),
        inet_ntoa(*(struct in_addr*)&router),
        inet_ntoa(*(struct in_addr*)&dns));

    /* configure interface via ioctl */
    s = socket(AF_INET, SOCK_DGRAM, 0);
    memset(&ifr,0,sizeof(ifr)); strncpy(ifr.ifr_name, ifname, IFNAMSIZ-1);
    ifr.ifr_addr.sa_family = AF_INET;
    ((struct sockaddr_in*)&ifr.ifr_addr)->sin_addr.s_addr = yiaddr;
    if (ioctl(s, SIOCSIFADDR, &ifr) < 0) perror("set addr");
    memset(&ifr,0,sizeof(ifr)); strncpy(ifr.ifr_name, ifname, IFNAMSIZ-1);
    ifr.ifr_addr.sa_family = AF_INET;
    ((struct sockaddr_in*)&ifr.ifr_addr)->sin_addr.s_addr = mask;
    if (ioctl(s, SIOCSIFNETMASK, &ifr) < 0) perror("set mask");
    memset(&ifr,0,sizeof(ifr)); strncpy(ifr.ifr_name, ifname, IFNAMSIZ-1);
    ioctl(s, SIOCGIFFLAGS, &ifr);
    ifr.ifr_flags |= IFF_UP;
    ioctl(s, SIOCSIFFLAGS, &ifr);
    close(s);

    /* add default route */
    FILE *f = fopen("/proc/net/route","r");
    (void)f;
    printf("configured %s\n", ifname);
    return 0;
}
