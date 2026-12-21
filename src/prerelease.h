#ifndef CASTING_PRERELEASE_H
#define CASTING_PRERELEASE_H
#include <stdbool.h>
#include <string.h>
#include <linux/input-event-codes.h>
enum { PRERELEASE_DAYS=30, PRERELEASE_DAY_SECONDS=86400 };
static inline bool prerelease_label(const char *label){
    const char *part=strrchr(label,'-');
    if(!part)return false;
    part++;
    const char *stages[]={"alpha","beta","rc"};
    for(unsigned i=0;i<sizeof stages/sizeof stages[0];i++){
        size_t n=strlen(stages[i]);
        if(!strncmp(part,stages[i],n)){
            const char *end=part+n;
            while(*end>='0'&&*end<='9')end++;
            if(!*end)return true;
        }
    }
    return false;
}
/* Negative means the release epoch or current clock is unavailable/invalid.
   Round remaining partial days up, expire exactly at issued + 30 days. */
static inline int prerelease_remaining(long long issued,long long now){
    if(issued<1704067200LL||now<issued)return -1;
    long long elapsed=now-issued;
    if(elapsed>=PRERELEASE_DAYS*(long long)PRERELEASE_DAY_SECONDS)return 0;
    return (int)((PRERELEASE_DAYS*(long long)PRERELEASE_DAY_SECONDS-elapsed+PRERELEASE_DAY_SECONDS-1)/PRERELEASE_DAY_SECONDS);
}
/* Exact key presses, not key repeats. A mismatch resets the sequence except
   for the overlapping opening Up prefix. Both physical Launcher keys work. */
static inline bool prerelease_bypass_key(unsigned *progress,unsigned key){
    static const unsigned code[]={KEY_UP,KEY_UP,KEY_DOWN,KEY_DOWN,KEY_LEFT,KEY_RIGHT,KEY_LEFT,KEY_RIGHT,KEY_B,KEY_A,KEY_LEFTMETA};
    unsigned n=(unsigned)(sizeof code/sizeof code[0]);
    if(key==KEY_RIGHTMETA)key=KEY_LEFTMETA;
    if(*progress>=n)*progress=0;
    if(key==code[*progress]){
        if(++*progress==n){*progress=0;return true;}
    }else *progress=key==KEY_UP?(*progress==2?2:1):0;
    return false;
}
#endif
