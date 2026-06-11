#pragma once
#include "common.h"

void net_init(void);            /* probe the NIC */
bool net_present(void);
void net_poll(void);            /* drain RX, answer ARP/ICMP, run DHCP */

int  net_dhcp(void);            /* acquire an address; 0 ok */
u32  net_ip(void);              /* our IPv4 (network byte order), 0 if none */
u32  net_gateway(void);
const u8 *net_mac(void);

int  net_ping(u32 ip_be, u32 *rtt_ms);   /* one echo; 0 ok */

void net_format_ip(u32 ip_be, char *out);
u32  net_parse_ip(const char *s);        /* 0 on error */
