/* Bubblewrap appends PWD even to a cleared environment. Start the fixed,
 * read-only executable without even this one synthetic entry. No shell,
 * no caller-supplied path, and no page data received at launch. */
#include <unistd.h>
int main(void){
    char *const args[]={"/lilt",NULL};
    char *const env[]={NULL};
    execve(args[0],args,env);
    return 127;
}
