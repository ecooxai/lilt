/* Standalone private fixture browser. No public endpoints and no fallback
 * to the user's display. Print only checked, fixed-format test milestones. */
#define _GNU_SOURCE
#include "contract.h"
#include "launch.h"
#include "route.h"

int main(int argc,char **argv){
    static const struct {const char *name;unsigned profile,mode;} cases[]={
        {"search",CATALOG,NORMAL},{"lesson",SHARE_YES,NORMAL},{"gold",SHARE_YES,GOLD},
        {"movie",FILM,NORMAL},{"stream",STREAM,NORMAL},
        {"held",STREAM,SLOW},{"deny",STREAM,DENY}};
    if(argc!=2)return 2;
    unsigned i=0;
    while(i<G_N_ELEMENTS(cases)&&strcmp(argv[1],cases[i].name))i++;
    if(i==G_N_ELEMENTS(cases))return 2;
    setvbuf(stdout,NULL,_IONBF,0);
    Browser s={0};init(&s);
    int ok=setup_lab()&&run_profile(&s,cases[i].profile,cases[i].mode);
    dispose(&s);
    int clean=shutdown_lab();
    if(!ok||!clean){
        printf("INCOMPLETE %u %d\n",machine.failure,clean);
        return 3;
    }
    printf("REAPED %u %u\n",s.epoch,s.shown);
    return 0;
}
