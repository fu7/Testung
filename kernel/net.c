/* A small IPv4 stack: ARP, ICMP echo, UDP, DHCP client. Polled. */
#include "net.h"
#include "e1000.h"
#include "string.h"
#include "timer.h"
#include "notify.h"
#include "console.h"

#define ET_IP  0x0800
#define ET_ARP 0x0806

static bool up;
static u8 our_mac[6];
static u32 our_ip, our_mask, gw_ip, dhcp_server;   /* network byte order */
static u32 dhcp_xid;
static int dhcp_state;                  /* 0 idle, 1 offered, 2 bound */

static u8 gw_mac[6];
static bool gw_mac_known;
static u32 arp_probe_ip;
static u8 arp_probe_mac[6];
static bool arp_probe_done;

static volatile u16 ping_wait_seq;
static volatile bool ping_got;

static u8 frame[1600];
static u8 rxf[1600];

static u16 htons16(u16 v) { return (v >> 8) | (v << 8); }

static u16 checksum(const void *data, u32 len, u32 start)
{
    u32 sum = start;
    const u8 *p = data;
    while (len > 1) {
        sum += ((u32)p[0] << 8) | p[1];
        p += 2;
        len -= 2;
    }
    if (len)
        sum += (u32)p[0] << 8;
    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);
    return htons16(~sum & 0xFFFF);
}

void net_format_ip(u32 ip_be, char *out)
{
    u8 *b = (u8 *)&ip_be;
    ksprintf(out, "%d.%d.%d.%d", b[0], b[1], b[2], b[3]);
}

u32 net_parse_ip(const char *s)
{
    u32 ip = 0;
    for (int i = 0; i < 4; i++) {
        int v = 0, n = 0;
        while (*s >= '0' && *s <= '9') {
            v = v * 10 + (*s++ - '0');
            n++;
        }
        if (!n || v > 255)
            return 0;
        ip |= (u32)v << (i * 8);
        if (i < 3 && *s++ != '.')
            return 0;
    }
    return ip;
}

bool net_present(void)  { return up; }
u32  net_ip(void)       { return our_ip; }
u32  net_gateway(void)  { return gw_ip; }
const u8 *net_mac(void) { return our_mac; }

void net_init(void)
{
    if (!e1000_init())
        return;
    memcpy(our_mac, e1000_mac(), 6);
    up = true;
}

/* ---------- ethernet / ARP ---------- */

static void eth_send(const u8 *dst, u16 type, const void *payload, u32 len)
{
    memcpy(frame, dst, 6);
    memcpy(frame + 6, our_mac, 6);
    frame[12] = type >> 8;
    frame[13] = type & 0xFF;
    memcpy(frame + 14, payload, len);
    u32 total = 14 + len;
    if (total < 60)
        memset(frame + total, 0, 60 - total), total = 60;
    e1000_send(frame, total);
}

static void arp_send(u16 op, const u8 *dst_mac, u32 dst_ip)
{
    u8 p[28];
    p[0] = 0; p[1] = 1;                 /* hw = ethernet */
    p[2] = 8; p[3] = 0;                 /* proto = IPv4 */
    p[4] = 6; p[5] = 4;
    p[6] = 0; p[7] = (u8)op;
    memcpy(p + 8, our_mac, 6);
    memcpy(p + 14, &our_ip, 4);
    memcpy(p + 18, dst_mac, 6);
    memcpy(p + 24, &dst_ip, 4);
    static const u8 bc[6] = { 255, 255, 255, 255, 255, 255 };
    eth_send(op == 1 ? bc : dst_mac, ET_ARP, p, 28);
}

static void arp_input(const u8 *p, u32 len)
{
    if (len < 28)
        return;
    u16 op = p[7];
    u32 sip, tip;
    memcpy(&sip, p + 14, 4);
    memcpy(&tip, p + 24, 4);

    if (op == 1 && our_ip && tip == our_ip)
        arp_send(2, p + 8, sip);                 /* reply to who-has us */
    if (op == 2) {
        if (sip == gw_ip) {
            memcpy(gw_mac, p + 8, 6);
            gw_mac_known = true;
        }
        if (sip == arp_probe_ip) {
            memcpy(arp_probe_mac, p + 8, 6);
            arp_probe_done = true;
        }
    }
}

/* ---------- IPv4 ---------- */

static void ip_send(const u8 *dst_mac, u32 dst_ip, u8 proto,
                    const void *payload, u32 len)
{
    static u16 ident = 1;
    u8 pkt[1500];
    pkt[0] = 0x45; pkt[1] = 0;
    pkt[2] = (20 + len) >> 8;
    pkt[3] = (20 + len) & 0xFF;
    pkt[4] = ident >> 8; pkt[5] = ident & 0xFF;
    ident++;
    pkt[6] = pkt[7] = 0;
    pkt[8] = 64;
    pkt[9] = proto;
    pkt[10] = pkt[11] = 0;
    memcpy(pkt + 12, &our_ip, 4);
    memcpy(pkt + 16, &dst_ip, 4);
    u16 csum = checksum(pkt, 20, 0);
    memcpy(pkt + 10, &csum, 2);
    memcpy(pkt + 20, payload, len);
    eth_send(dst_mac, ET_IP, pkt, 20 + len);
}

/* ---------- UDP + DHCP ---------- */

static void udp_send(const u8 *dst_mac, u32 dst_ip, u16 sport, u16 dport,
                     const void *payload, u32 len)
{
    u8 seg[1400];
    seg[0] = sport >> 8; seg[1] = sport & 0xFF;
    seg[2] = dport >> 8; seg[3] = dport & 0xFF;
    seg[4] = (8 + len) >> 8; seg[5] = (8 + len) & 0xFF;
    seg[6] = seg[7] = 0;                /* checksum optional for IPv4 */
    memcpy(seg + 8, payload, len);
    ip_send(dst_mac, dst_ip, 17, seg, 8 + len);
}

static void dhcp_send(u8 msgtype)
{
    u8 p[300];
    memset(p, 0, sizeof(p));
    p[0] = 1; p[1] = 1; p[2] = 6;       /* BOOTREQUEST, ethernet */
    memcpy(p + 4, &dhcp_xid, 4);
    p[10] = 0x80;                       /* broadcast flag; ciaddr stays 0 */
    memcpy(p + 28, our_mac, 6);
    p[236] = 99; p[237] = 130; p[238] = 83; p[239] = 99;   /* magic */
    u32 o = 240;
    p[o++] = 53; p[o++] = 1; p[o++] = msgtype;
    if (msgtype == 3) {
        p[o++] = 50; p[o++] = 4;        /* requested IP */
        memcpy(p + o, &our_ip, 4); o += 4;
        p[o++] = 54; p[o++] = 4;        /* server id */
        memcpy(p + o, &dhcp_server, 4); o += 4;
    }
    p[o++] = 55; p[o++] = 2; p[o++] = 1; p[o++] = 3;   /* want mask+router */
    p[o++] = 255;

    static const u8 bc[6] = { 255, 255, 255, 255, 255, 255 };
    u32 saved_ip = our_ip;
    our_ip = 0;                          /* DHCP speaks from 0.0.0.0 */
    udp_send(bc, 0xFFFFFFFFu, 68, 67, p, o);
    our_ip = saved_ip;
}

static void dhcp_input(const u8 *p, u32 len)
{
    if (len < 244 || memcmp(p + 4, &dhcp_xid, 4) != 0)
        return;
    u32 yiaddr;
    memcpy(&yiaddr, p + 16, 4);
    u8 msgtype = 0;
    u32 o = 240;
    u32 router = 0, mask = 0, server = 0;
    while (o + 1 < len && p[o] != 255) {
        u8 opt = p[o], ol = p[o + 1];
        if (o + 2 + ol > len)
            break;
        if (opt == 53) msgtype = p[o + 2];
        if (opt == 1 && ol == 4)  memcpy(&mask, p + o + 2, 4);
        if (opt == 3 && ol == 4)  memcpy(&router, p + o + 2, 4);
        if (opt == 54 && ol == 4) memcpy(&server, p + o + 2, 4);
        o += 2 + ol;
    }
    if (msgtype == 2 && dhcp_state == 0) {        /* OFFER */
        our_ip = yiaddr;
        dhcp_server = server;
        dhcp_state = 1;
        dhcp_send(3);                             /* REQUEST */
    } else if (msgtype == 5 && dhcp_state == 1) { /* ACK */
        our_ip = yiaddr;
        if (mask)   our_mask = mask;
        if (router) gw_ip = router;
        dhcp_state = 2;
    }
}

/* ---------- ICMP ---------- */

static void icmp_input(const u8 *src_mac, u32 src_ip, const u8 *p, u32 len)
{
    if (len < 8)
        return;
    if (p[0] == 8 && our_ip) {           /* echo request -> reply */
        u8 reply[600];
        u32 n = len > 600 ? 600 : len;
        memcpy(reply, p, n);
        reply[0] = 0;
        reply[2] = reply[3] = 0;
        u16 c = checksum(reply, n, 0);
        memcpy(reply + 2, &c, 2);
        ip_send(src_mac, src_ip, 1, reply, n);
    } else if (p[0] == 0) {              /* echo reply */
        u16 seq = ((u16)p[6] << 8) | p[7];
        if (seq == ping_wait_seq)
            ping_got = true;
    }
}

/* ---------- RX dispatch ---------- */

void net_poll(void)
{
    if (!up)
        return;
    int len;
    while ((len = e1000_recv(rxf, sizeof(rxf))) > 0) {
        if (len < 14)
            continue;
        u16 type = ((u16)rxf[12] << 8) | rxf[13];
        if (type == ET_ARP) {
            arp_input(rxf + 14, len - 14);
        } else if (type == ET_IP && len >= 34) {
            const u8 *ip = rxf + 14;
            u32 ihl = (ip[0] & 0xF) * 4;
            u8 proto = ip[9];
            u32 src_ip;
            memcpy(&src_ip, ip + 12, 4);
            const u8 *pl = ip + ihl;
            u32 pllen = len - 14 - ihl;
            if (proto == 1)
                icmp_input(rxf + 6, src_ip, pl, pllen);
            else if (proto == 17 && pllen >= 8) {
                u16 dport = ((u16)pl[2] << 8) | pl[3];
                if (dport == 68)
                    dhcp_input(pl + 8, pllen - 8);
                else if (dport == 7777) {
                    char msg[64];
                    u32 n = pllen - 8 < 60 ? pllen - 8 : 60;
                    memcpy(msg, pl + 8, n);
                    msg[n] = 0;
                    notify("Network", msg);
                }
            }
        }
    }
}

/* ---------- client operations ---------- */

int net_dhcp(void)
{
    if (!up)
        return -1;
    dhcp_state = 0;
    our_ip = 0;
    dhcp_xid = timer_ticks() ^ 0x67676767;
    dhcp_send(1);                        /* DISCOVER */
    u32 deadline = timer_ticks() + 300;  /* 3 s */
    while (timer_ticks() < deadline) {
        net_poll();
        if (dhcp_state == 2)
            return 0;
        __asm__ volatile("hlt");
    }
    return -1;
}

static int arp_resolve(u32 ip, u8 *mac_out)
{
    if (ip == gw_ip && gw_mac_known) {
        memcpy(mac_out, gw_mac, 6);
        return 0;
    }
    arp_probe_ip = ip;
    arp_probe_done = false;
    arp_send(1, (const u8 *)"\xFF\xFF\xFF\xFF\xFF\xFF", ip);
    u32 deadline = timer_ticks() + 100;
    while (timer_ticks() < deadline) {
        net_poll();
        if (arp_probe_done) {
            memcpy(mac_out, arp_probe_mac, 6);
            if (ip == gw_ip) {
                memcpy(gw_mac, arp_probe_mac, 6);
                gw_mac_known = true;
            }
            return 0;
        }
        __asm__ volatile("hlt");
    }
    return -1;
}

int net_ping(u32 ip_be, u32 *rtt_ms)
{
    if (!up || !our_ip)
        return -1;

    u32 hop = ip_be;
    if (our_mask && (ip_be & our_mask) != (our_ip & our_mask))
        hop = gw_ip;                     /* off-subnet: via the gateway */
    u8 mac[6];
    if (arp_resolve(hop, mac) != 0)
        return -2;

    static u16 seq = 1;
    u8 p[40];
    memset(p, 0, sizeof(p));
    p[0] = 8;                            /* echo request */
    p[4] = 0x67; p[5] = 0x67;            /* ident */
    p[6] = seq >> 8; p[7] = seq & 0xFF;
    for (int i = 8; i < 40; i++)
        p[i] = 'a' + (i % 23);
    u16 c = checksum(p, sizeof(p), 0);
    memcpy(p + 2, &c, 2);

    ping_wait_seq = seq++;
    ping_got = false;
    u32 t0 = timer_ticks();
    ip_send(mac, ip_be, 1, p, sizeof(p));

    u32 deadline = t0 + 200;             /* 2 s */
    while (timer_ticks() < deadline) {
        net_poll();
        if (ping_got) {
            *rtt_ms = (timer_ticks() - t0) * 10;
            return 0;
        }
        __asm__ volatile("hlt");
    }
    return -3;
}
