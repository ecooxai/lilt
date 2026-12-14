#ifndef LILT_CAPTURE_CONSTANTS_H
#define LILT_CAPTURE_CONSTANTS_H
#include <string.h>
enum { DEVICE_CAMERA=1, DEVICE_MIC=2, DEVICE_DISPLAY=4, DEVICE_ALL=7 };
static inline int capture_id(const char *name){
    return !strcmp(name,"camera")?DEVICE_CAMERA:!strcmp(name,"microphone")?DEVICE_MIC:
        !strcmp(name,"display-capture")?DEVICE_DISPLAY:0;
}
#endif
