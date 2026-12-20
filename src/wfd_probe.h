#ifndef CASTING_WFD_PROBE_H
#define CASTING_WFD_PROBE_H
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
/* iw prints P2P names in frame-type tables even when the driver cannot
   create those interfaces. Only examine its supported interface modes. */
static inline bool wfd_supported_modes(FILE *f){
    char line[512];bool section=false,client=false,go=false;
    while(fgets(line,sizeof line,f)){
        char *p=line;while(isspace((unsigned char)*p))p++;
        p[strcspn(p,"\r\n")]=0;
        size_t n=strlen(p);while(n&&isspace((unsigned char)p[n-1]))p[--n]=0;
        if(!section){if(!strcmp(p,"Supported interface modes:"))section=true;continue;}
        if(!*p)continue;
        if(*p!='*')break;
        p++;while(isspace((unsigned char)*p))p++;
        if(!strcmp(p,"P2P-client"))client=true;
        if(!strcmp(p,"P2P-GO"))go=true;
    }
    return section&&client&&go;
}
#endif
