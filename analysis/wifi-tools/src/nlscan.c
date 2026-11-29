/* Minimal nl80211 scan trigger + result lister (no libnl). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <linux/netlink.h>
#include <linux/genetlink.h>
#include <net/if.h>

#ifndef NETLINK_GENERIC
#define NETLINK_GENERIC 16
#endif
#ifndef NLA_HDRLEN
#define NLA_HDRLEN ((int) NLA_ALIGN(sizeof(struct nlattr)))
#define NLA_ALIGNTO 4
#define NLA_ALIGN(len) (((len) + NLA_ALIGNTO - 1) & ~(NLA_ALIGNTO - 1))
#endif
static inline int nla_ok(const struct nlattr *nla, int remaining) {
    return remaining >= (int)sizeof(struct nlattr) && nla->nla_len >= sizeof(struct nlattr)
        && nla->nla_len <= remaining;
}
static inline struct nlattr *nla_next(const struct nlattr *nla, int *remaining) {
    int totlen = NLA_ALIGN(nla->nla_len);
    *remaining -= totlen;
    return (struct nlattr *)((char *)nla + totlen);
}
static inline void *nla_data(const struct nlattr *nla) {
    return (char *)nla + NLA_HDRLEN;
}

/* nl80211 commands/attrs (from linux/nl80211.h) */
#define NL80211_GENL_NAME "nl80211"
enum {
    NL80211_CMD_GET_WIPHY=1, NL80211_CMD_SET_WIPHY, NL80211_CMD_NEW_WIPHY,
    NL80211_CMD_DEL_WIPHY, NL80211_CMD_GET_INTERFACE, NL80211_CMD_SET_INTERFACE,
    NL80211_CMD_NEW_INTERFACE, NL80211_CMD_DEL_INTERFACE, NL80211_CMD_GET_STATION,
    NL80211_CMD_SET_STATION, NL80211_CMD_NEW_STATION, NL80211_CMD_DEL_STATION,
    NL80211_CMD_GET_MPATH, NL80211_CMD_SET_MPATH, NL80211_CMD_NEW_MPATH,
    NL80211_CMD_DEL_MPATH, NL80211_CMD_SET_BSS, NL80211_CMD_GET_MESH_PARAMS,
    NL80211_CMD_SET_MESH_PARAMS, NL80211_CMD_SET_MGMT_EXTRA_IE,
    NL80211_CMD_GET_REG, NL80211_CMD_SET_REG, NL80211_CMD_REQ_SET_REG,
    NL80211_CMD_GET_MESH_CONFIG=43, NL80211_CMD_TRIGGER_SCAN=50,
    NL80211_CMD_GET_SCAN=52, NL80211_CMD_NEW_SCAN_RESULTS=53,
    NL80211_CMD_SCAN_ABORTED=54, NL80211_CMD_GET_SURVEY=55,
};
enum {
    NL80211_ATTR_WIPHY=1, NL80211_ATTR_IFNAME=2, NL80211_ATTR_IFINDEX=3,
    NL80211_ATTR_WIPHY_FREQ=4, NL80211_ATTR_WIPHY_CHANNEL_TYPE=5,
    NL80211_ATTR_KEY_DATA=6, NL80211_ATTR_SCAN_FREQUENCIES=14,
    NL80211_ATTR_SCAN_SSIDS=15, NL80211_ATTR_BSS=17,
    NL80211_ATTR_SCAN_SUPP_RATES=19, NL80211_ATTR_BEACON_INTERVAL=20,
    NL80211_ATTR_WPA_VERSIONs_DUMMY=9999,
    NL80211_ATTR_SSID=34, NL80211_ATTR_BSSID=35,
};
#define NL80211_ATTR_MAC 38

static int nlfd = -1;
static unsigned char msgbuf[8192];
static int seq = 1;

static int send_ctrl_getfamily(void)
{
    struct nlmsghdr *nlh = (void*)msgbuf;
    struct genlmsghdr *gnlh = (void*)(nlh+1);
    struct nlattr *a = (void*)(gnlh+1);
    a->nla_type = CTRL_ATTR_FAMILY_NAME;
    a->nla_len = NLA_HDRLEN + strlen(NL80211_GENL_NAME) + 1;
    strcpy((char*)nla_data(a), NL80211_GENL_NAME);
    nlh->nlmsg_len = NLMSG_LENGTH(sizeof(*gnlh)) + NLA_ALIGN(a->nla_len);
    nlh->nlmsg_type = GENL_ID_CTRL;
    nlh->nlmsg_flags = NLM_F_REQUEST;
    nlh->nlmsg_seq = seq++;
    gnlh->cmd = CTRL_CMD_GETFAMILY;
    gnlh->version = 1;
    return send(nlfd, msgbuf, nlh->nlmsg_len, 0);
}

static int parse_family(unsigned char *buf, int len)
{
    struct nlmsghdr *nlh;
    for (nlh = (void*)buf; NLMSG_OK(nlh, len); nlh = NLMSG_NEXT(nlh, len)) {
        struct genlmsghdr *gnlh = (void*)(nlh+1);
        struct nlattr *tb[CTRL_ATTR_MAX+1] = {}, *attr;
        int rem = nlh->nlmsg_len - NLMSG_LENGTH(sizeof(*gnlh));
        attr = (void*)(gnlh+1);
        for (; nla_ok(attr, rem); attr = nla_next(attr, &rem)) {
            if (attr->nla_type <= CTRL_ATTR_MAX) tb[attr->nla_type] = attr;
        }
        if (tb[CTRL_ATTR_FAMILY_ID])
            return *(unsigned short*)nla_data(tb[CTRL_ATTR_FAMILY_ID]);
    }
    return -1;
}

static int send_nl80211(unsigned short family, int cmd, int ifindex)
{
    struct nlmsghdr *nlh = (void*)msgbuf;
    struct genlmsghdr *gnlh = (void*)(nlh+1);
    struct nlattr *a;
    memset(msgbuf, 0, sizeof(msgbuf));
    nlh->nlmsg_len = NLMSG_LENGTH(sizeof(*gnlh));
    nlh->nlmsg_type = family;
    nlh->nlmsg_flags = NLM_F_REQUEST;
    nlh->nlmsg_seq = seq++;
    gnlh->cmd = cmd;
    gnlh->version = 0;
    a = (void*)(gnlh+1);
    a->nla_type = NL80211_ATTR_IFINDEX;
    a->nla_len = NLA_HDRLEN + 4;
    *(int*)nla_data(a) = ifindex;
    nlh->nlmsg_len += NLA_ALIGN(a->nla_len);
    return send(nlfd, msgbuf, nlh->nlmsg_len, 0);
}

int main(int argc, char **argv)
{
    const char *ifname = argc > 1 ? argv[1] : "wlan0";
    int ifindex = if_nametoindex(ifname);
    if (!ifindex) { fprintf(stderr, "no iface %s\n", ifname); return 1; }
    nlfd = socket(AF_NETLINK, SOCK_RAW, NETLINK_GENERIC);
    if (nlfd < 0) { perror("socket"); return 1; }
    struct sockaddr_nl sa = { .nl_family = AF_NETLINK };
    if (bind(nlfd, (void*)&sa, sizeof(sa)) < 0) { perror("bind"); return 1; }
    send_ctrl_getfamily();
    unsigned char buf[8192];
    int len = recv(nlfd, buf, sizeof(buf), 0);
    unsigned short fam = parse_family(buf, len > 0 ? len : 0);
    printf("nl80211 family id: %d\n", fam);
    if (fam == (unsigned short)-1) return 1;
    send_nl80211(fam, NL80211_CMD_TRIGGER_SCAN, ifindex);
    printf("scan triggered on %s (ifindex %d)\n", ifname, ifindex);
    sleep(5);
    send_nl80211(fam, NL80211_CMD_GET_SCAN, ifindex);
    len = recv(nlfd, buf, sizeof(buf), 0);
    printf("scan dump: %d bytes received\n", len > 0 ? len : 0);
    if (len > 0) {
        unsigned short fam2 = 0;
        struct nlmsghdr *nlh2;
        int rem = len;
        for (nlh2 = (void*)buf; NLMSG_OK(nlh2, rem); nlh2 = NLMSG_NEXT(nlh2, rem)) {
            struct genlmsghdr *g2 = (void*)(nlh2+1);
            int r2 = nlh2->nlmsg_len - NLMSG_LENGTH(sizeof(*g2));
            struct nlattr *a2 = (void*)(g2+1);
            if (nlh2->nlmsg_type == NLMSG_ERROR) {
                int err = *(int*)((char*)g2 - 0);
                printf("  NLMSG_ERROR err=%d\n", err);
                continue;
            }
            printf("  nlmsg type=%d cmd=%d attrs:\n", nlh2->nlmsg_type, g2->cmd);
            for (; nla_ok(a2, r2); a2 = nla_next(a2, &r2)) {
                printf("    attr %d len %d\n", a2->nla_type & 0x3fff, a2->nla_len);
            }
        }
    }
    close(nlfd);
    return 0;
}
