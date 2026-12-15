#ifndef CORE_NETWORK_IPV4_H
#define CORE_NETWORK_IPV4_H

#include <stdbool.h>
#include <stdint.h>

#define IPV4_PROTO_ICMP 1
#define IPV4_PROTO_TCP  6
#define IPV4_PROTO_UDP  17

/* Handle an IPv4 packet. `p` points at the IP header (Ethernet payload
 * already stripped), len is the remaining length. */
void ipv4_handle(const uint8_t *p, uint16_t len, const uint8_t *src_mac);

/* Build + send an ICMP echo request from us to dst_ip. Returns true if
 * the frame was handed to the NIC. */
bool ipv4_send_icmp_echo(uint32_t dst_ip, uint16_t seq);

/* Called by the ICMP handler when an echo reply arrives. Weak hook so
 * the caller (net.c or a test) can observe it. Default: log. */
void ipv4_on_icmp_echo_reply(uint32_t src_ip, uint16_t seq, uint16_t id);

/* Set by the ICMP echo-reply path; observed by net_selftest_ipv4. */
extern volatile bool g_icmp_reply_seen;

/* diagnostics */
uint64_t ipv4_get_packets_total(void);
uint64_t ipv4_get_dropped_total(void);
uint64_t ipv4_get_echo_total(void);

#endif
