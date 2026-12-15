#ifndef LILT_POLICY_PEER_H
#define LILT_POLICY_PEER_H
#include <gio/gio.h>
/* One selected IPv4 peer, checked before connect, after connect, after
 * authenticated TLS and at the end of the response. Never try a second. */
static int permitted_address(GInetAddress *ip){
    if(!ip||g_inet_address_get_family(ip)!=G_SOCKET_FAMILY_IPV4)return 0;
    const guint8 *b=g_inet_address_to_bytes(ip);
#ifdef LILT_WATCH_FIELDS
    if(!b[0]||b[0]>=224||b[0]==127||b[0]==10||
       (b[0]==100&&(b[1]&192)==64)||(b[0]==169&&b[1]==254)||
       (b[0]==172&&(b[1]&240)==16)||
       (b[0]==192&&(!b[1]||b[1]==168||(b[1]==88&&b[2]==99)))||
       (b[0]==198&&(b[1]==18||b[1]==19||(b[1]==51&&b[2]==100)))||
       (b[0]==203&&!b[1]&&b[2]==113))return 0;
    return !g_inet_address_get_is_link_local(ip)&&!g_inet_address_get_is_site_local(ip)&&
           !g_inet_address_get_is_loopback(ip)&&!g_inet_address_get_is_multicast(ip);
#elif defined(LILT_PRIVATE_FIELDS)
    return b[0]==127&&!b[1]&&!b[2]&&b[3]==1;
#else
#error No peer profile
#endif
}
#endif
