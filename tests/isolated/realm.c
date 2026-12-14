#define _GNU_SOURCE
#include "tests/observer/observe.h"
extern ObserverResult *trial_metrics;
/* Numeric families only: no JS message, stack, exception or URL leaves the
 * sealed realm. Classifications are hints, never a test oracle. */
static unsigned entry_family(const char *message){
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
    /* Prefer API or issue families over the generic error class. */
    for(unsigned pass=0;pass<3;pass++)for(unsigned i=0;i<sizeof groups/sizeof groups[0];i++){
        unsigned priority=(i>=18&&i<23)?2:(i>=23&&i<25)?1:0;
        if(pass==priority&&strstr(message,groups[i]))return i+1;
    }
    return 63;
}
#ifdef LILT_BUNDLE_FRAME
#include "report.h"
#else
static void entry_classify(const char *message){
    trial_metrics->issue_index=trial_metrics->attempted;
    trial_metrics->issue_kind=entry_family(message);
}
#endif
#include "tests/observer/realm.c"
