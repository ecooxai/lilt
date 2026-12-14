#ifndef LILT_LAB_CONTRACT_H
#define LILT_LAB_CONTRACT_H
#include "../plan.h"
#include "lifecycle.h"
/* Only the parent launches the local origin pair and assigns this finite
 * mode. Neither the keyboard nor any page can set a port, path or phase. */
enum { CA_READY=32, SERVER_STOP, SERVER_DONE, HELD,
       NORMAL=0, SLOW=1, DENY=2, GOLD=3,
       F5_ACTION=4, ESC_ACTION=5 };
static inline int valid_case(unsigned profile,unsigned mode){
    return mode==NORMAL?(is_movie(profile)||profile==SHARE_YES||is_catalog(profile)):
           mode==GOLD?profile==SHARE_YES:
           (mode==SLOW||mode==DENY)&&profile==STREAM;
}
#endif
