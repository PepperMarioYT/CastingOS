#ifndef CASTING_WFD_DIAG_H
#define CASTING_WFD_DIAG_H
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

#define WFD_DIAG_FILE "/run/wfd/diagnostics"
enum { WD_UNKNOWN, WD_ACCEPTED, WD_FAILED, WD_STOPPED, WD_CONFIRMED };
enum { WD_PEER_LIMIT=32, WD_DISPLAY_PEERS=3 };
typedef struct {
    char iface[16],driver[48],name[25],nearby[WD_DISPLAY_PEERS][40];
    unsigned capability,advertisement,discovery,count;
} WfdDiagnostic;
typedef struct {char mac[18],name[40];} WfdObservedPeer;
typedef struct {WfdObservedPeer peers[WD_PEER_LIMIT];unsigned count;} WfdPeerTracker;

/* Peer names and all displayed fields are untrusted radio input.
   Only visible ASCII, no newlines or control codes; bounded and terminated. */
static inline void wd_clean(char *dest,size_t size,const char *src,size_t n){
    size_t j=0;for(size_t i=0;i<n&&src[i]&&j+1<size;i++){
        unsigned char c=(unsigned char)src[i];dest[j++]=c>=32&&c<=126?(char)c:'?';
    }dest[j]=0;
}
static inline bool wd_mac(const char *p){
    if(strlen(p)!=17)return false;
    for(int i=0;i<17;i++)if(i%3==2?p[i]!=':':!isxdigit((unsigned char)p[i]))return false;
    return true;
}
/* Observe the existing supplicant event stream; no new active scan commands. */
static inline bool wd_event(WfdPeerTracker *t,const char *event){
    char mac[18]={0};bool found=!strncmp(event,"P2P-DEVICE-FOUND ",17);
    bool lost=!strncmp(event,"P2P-DEVICE-LOST ",16);
    if(!found&&!lost)return false;
    const char *p=event+(found?17:16);
    if(sscanf(p,"%17s",mac)!=1||!wd_mac(mac)|| (p[17]&&p[17]!=' '&&p[17]!='\n'))return false;
    unsigned i;
    for(i=0;i<t->count;i++)if(!strcasecmp(t->peers[i].mac,mac))break;
    if(lost){if(i==t->count)return false;t->peers[i]=t->peers[--t->count];return true;}
    char name[40]="Unnamed device";const char *start=strstr(event," name='");
    if(start){start+=7;const char *end=strchr(start,'\'');if(end&&end>start)wd_clean(name,sizeof name,start,(size_t)(end-start));}
    if(i==t->count){if(t->count==WD_PEER_LIMIT)return false;t->count++;strcpy(t->peers[i].mac,mac);}
    else if(!strcmp(t->peers[i].name,name))return false;
    strcpy(t->peers[i].name,name);return true;
}
static inline void wd_peers(WfdDiagnostic *d,const WfdPeerTracker *t){
    d->count=t->count;memset(d->nearby,0,sizeof d->nearby);
    for(unsigned i=0;i<t->count&&i<WD_DISPLAY_PEERS;i++)strcpy(d->nearby[i],t->peers[i].name);
}
static inline bool wd_emit(FILE *f,const WfdDiagnostic *d){
    return fprintf(f,"CASTING-WFD-DIAGNOSTICS 1\n%s\n%s\n%s\n%u %u %u %u\n%s\n%s\n%s\n",
                   d->iface,d->driver,d->name,d->capability,d->advertisement,d->discovery,d->count,
                   d->nearby[0],d->nearby[1],d->nearby[2])>0;
}
static inline bool wd_line(FILE *f,char *dest,size_t size){
    char b[200];if(!fgets(b,sizeof b,f))return false;
    char *end=strchr(b,'\n');if(!end||(size_t)(end-b)>=size)return false;
    wd_clean(dest,size,b,(size_t)(end-b));return true;
}
static inline bool wd_parse(FILE *f,WfdDiagnostic *out){
    WfdDiagnostic d={0};char b[200];if(!fgets(b,sizeof b,f)||strcmp(b,"CASTING-WFD-DIAGNOSTICS 1\n"))return false;
    if(!wd_line(f,d.iface,sizeof d.iface)||!wd_line(f,d.driver,sizeof d.driver)||!wd_line(f,d.name,sizeof d.name)||
       !fgets(b,sizeof b,f))return false;
    char extra;if(sscanf(b,"%u %u %u %u %c",&d.capability,&d.advertisement,&d.discovery,&d.count,&extra)!=4||
        d.capability>WD_CONFIRMED||d.advertisement>WD_CONFIRMED||d.discovery>WD_CONFIRMED||d.count>WD_PEER_LIMIT)return false;
    for(unsigned i=0;i<WD_DISPLAY_PEERS;i++)if(!wd_line(f,d.nearby[i],sizeof d.nearby[i]))return false;
    *out=d;return true;
}
#endif
