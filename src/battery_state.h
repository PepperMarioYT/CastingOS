#ifndef CASTING_BATTERY_STATE_H
#define CASTING_BATTERY_STATE_H
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>

/* Bound hardware counters before computing a ratio. Unknown is never shown
 * as zero percent. Full/design values are meaningful only in the same units. */
static inline int battery_health_ratio(unsigned long long full,unsigned long long design){
    if(!full||!design||full>1000000000000ULL||design>1000000000000ULL)return -1;
    unsigned long long ratio=(full*100ULL+design/2)/design;
    return ratio>100?100:(int)ratio;
}
static inline unsigned battery_warning_level(bool battery,int percent,bool external_power){
    if(!battery||percent<0||external_power)return 0;
    return percent<=5?2:percent<=15?1:0;
}
static inline unsigned long long battery_counter(const char *path){
    FILE *f=fopen(path,"r");if(!f)return 0;char b[64];unsigned long long n=0;
    if(fgets(b,sizeof b,f)){char *end;errno=0;n=strtoull(b,&end,10);if(errno||end==b||(*end!='\n'&&*end!='\0')||n>1000000000000ULL)n=0;}
    fclose(f);return n;
}
static inline int battery_health_at(const char *dir){
    char path[512];unsigned long long full,design;
    snprintf(path,sizeof path,"%s/energy_full",dir);full=battery_counter(path);
    snprintf(path,sizeof path,"%s/energy_full_design",dir);design=battery_counter(path);
    if(full&&design)return battery_health_ratio(full,design);
    snprintf(path,sizeof path,"%s/charge_full",dir);full=battery_counter(path);
    snprintf(path,sizeof path,"%s/charge_full_design",dir);design=battery_counter(path);
    return battery_health_ratio(full,design);
}
#endif
