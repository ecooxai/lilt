#define _GNU_SOURCE
#include "tests/observer/observe.h"
extern ObserverResult *trial_metrics;
/* Numeric families only: no JS message, stack, exception or URL leaves the
 * sealed realm. Classifications are hints, never a test oracle. */
static void entry_classify(const char *message){
    static const char *const groups[]={
        "performance","localStorage","sessionStorage","location","trustedTypes",
        "matchMedia","getComputedStyle","requestIdleCallback","XMLHttpRequest","fetch",
        "currentScript","screen","innerWidth","insertAdjacentHTML","getElementsBy",
        "Dynamic resource","TrustedHTML","Promise","ReferenceError","TypeError","SyntaxError",
        "RangeError","interrupted","not a function","undefined",
        "MediaSource","ResizeObserver","IntersectionObserver","URL","crypto",
        "getContext","querySelector","getAttribute","addEventListener","classList","createElement",
        "Cannot read","null","is not defined","dataset","documentElement","createPolicy","getElementById",
        "cookie","appendChild","setAttribute","insertBefore","append","userAgentData","document",
        "history","style","contains","postMessage","canvas","HTMLElement","parentNode","getBoundingClientRect"
    };
    trial_metrics->issue_index=trial_metrics->attempted;
    trial_metrics->issue_kind=63;
    /* Prefer API exceptions to the generic Error class name. */
    for(unsigned pass=0;pass<2;pass++)for(unsigned i=0;i<sizeof groups/sizeof groups[0];i++){
        if((i>=18&&i<25)!=(pass==1))continue;
        if(strstr(message,groups[i])){trial_metrics->issue_kind=i+1;return;}
    }
}
#include "tests/observer/realm.c"
