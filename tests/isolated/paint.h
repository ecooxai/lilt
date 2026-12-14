/* Known synthetic input only. In particular, no URL or policy from a
 * network fetch may enter the paint target. The pin covers the complete
 * response record, not just the script text or the HTML body. */
#if !defined(LILT_ENTRY_FRAME) || defined(LILT_BUNDLE_FRAME) || defined(LILT_SCAN_FRAME) || defined(LILT_TEST_NETWORK)
#error isolated paint is not a network, script discovery or catalog target
#endif
#include "pinned_surface.h"
enum { PRE_DISPATCH=0, POST_COMMIT=1 };
static int pinned_input(const unsigned char *buf,guint32 len){
    if(len!=4203)return 0;
    g_autofree char *hash=g_compute_checksum_for_data(G_CHECKSUM_SHA256,buf,len);
    return !g_strcmp0(hash,"ff8c4e91b029a2ad598d01ac1ea27ef1fbf77486f4ac0eb38c47f1292556fa75");
}

static int pinned_frame(Document *d,unsigned phase){
    static const char *const expected[]={
        "0a459f46c88512f5c7fe445dae53790d5f1efcd6df2abd86a154db4a1d5a6770",
        "0527997f27d1f21cbe936dcad517e957a88c1be360a2ef1a39bebce922985d79"
    };
    if(phase>=G_N_ELEMENTS(expected))return 0;
    return surface_matches(d,expected[phase]);
}
