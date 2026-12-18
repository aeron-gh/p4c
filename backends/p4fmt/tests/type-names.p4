/*
 * SPDX-FileCopyrightText: 2026 Abhishek Agarwal
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <v1model.p4>
#define WIDTH 16 /* bits in
                    an index */

// p4fmt does not read the include, so it has to tell the types from the syntax.
struct metadata_t {
    port_t port;
    index_t<bit<WIDTH>,_> index;
    index_t<bit<(WIDTH>8 ? 32 : 16)>,_>  wide;
    tag_t[4] tags;
}
parser start_parser(packet_in packet) {
    value_set<port_t>(4)  ports;
    state start { transition accept; }
}
control ingress(inout headers_t hdr, inout metadata_t meta) {
    register<bit<32>>(1024) counters;
    register<pair_t<port_t,port_t>>(4) pairs;
    action_profile(16)  profile;
    apply {
        port_t port=(port_t)hdr.port;
        bit<16> sum = (bit<16>)(port_t)port;
        if (port<sum) { digest<learn_t>(1, hdr); update(port < sum, port);  }
        hdr.greater = port>sum;
        digest<pair_t<port_t,port_t>>(2, hdr);
        hdr.length = length<port_t,_>(port);
        hdr.hash = (pair_t<port_t,port_t>){port, port};
    }
}
