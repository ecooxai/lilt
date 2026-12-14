/* Local, deterministic comparison driver: no requests or loading. */
#include "src/lilt.h"
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *cases = fopen(argv[1], "r");
    if (!cases) return 2;
    char line[4096];
    while (fgets(line,sizeof line,cases)) {
        char *end=strchr(line,'\n');
        if (!end) return 3;
        *end=0;
        char **fields=g_strsplit(line,"\t",-1);
        if (g_strv_length(fields)!=3) return 3;
        const char *input=fields[2], *base=fields[1][0]?fields[1]:NULL;
        char *resolved=resolve_url(base,input);
        LiltOrigin raw, normalized;
        origin_init(&raw,input);
        origin_init(&normalized,resolved);
        printf("%s\t%s\t%s\t%s\n",fields[0],origin_string(&raw),
               origin_string(&normalized),resolved ? resolved : "");
        g_free(resolved);
        g_strfreev(fields);
    }
    if (ferror(cases)) return 4;
    return fclose(cases)!=0;
}
