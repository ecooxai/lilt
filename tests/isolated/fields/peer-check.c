/* In-memory address classification. No sockets or lookup. */
#include "peer.h"
int main(void){
    static const char *const samples[]={
        "8.8.8.8","142.250.100.1","172.32.1.2","100.128.0.1",
        "127.0.0.1","127.0.0.3","0.0.0.0","0.0.0.1","10.1.1.1","100.64.0.1","100.127.255.1",
        "169.254.1.2","172.16.1.1","172.31.2.2","192.0.2.1","192.0.0.1","192.88.99.2",
        "192.168.56.1","198.18.0.1","198.19.2.3","198.51.100.4","203.0.113.5","224.0.0.1",
        "240.0.0.1","255.255.255.255","::1","::ffff:127.0.0.1","2606:4700:4700::1111"};
    for(unsigned i=0;i<G_N_ELEMENTS(samples);i++){
        g_autoptr(GInetAddress) ip=g_inet_address_new_from_string(samples[i]);
        if(!ip||!!permitted_address(ip)!=(i<4))return 1;
    }
    g_print("PASS %u address classifications; no I/O\n",(unsigned)G_N_ELEMENTS(samples));return 0;
}
