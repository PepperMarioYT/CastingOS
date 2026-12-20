#define _GNU_SOURCE
#include <sys/socket.h>
#include <sys/random.h>
#include <sys/ioctl.h>
#include <linux/rtc.h>
#include <netdb.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <stdio.h>
#include <poll.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdlib.h>
static uint32_t be32(const unsigned char *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
/* The clock chip stores UTC, never the displayed local time zone. Skip
   unnecessary writes; a missing/readonly RTC never prevents network sync. */
static bool rtc_write_needed(time_t desired,time_t current){
    double diff=difftime(desired,current);
    return diff>5.0||diff< -5.0;
}
static const char *sync_rtc(time_t now){
    struct tm utc;
    if(!gmtime_r(&now,&utc))return "Hardware clock: invalid time";
    int fd=open("/dev/rtc0",O_RDWR|O_CLOEXEC);
    if(fd<0)fd=open("/dev/rtc",O_RDWR|O_CLOEXEC);
    if(fd<0)return "Hardware clock unavailable";
    struct rtc_time old={0};
    if(ioctl(fd,RTC_RD_TIME,&old)==0){
        struct tm t={.tm_year=old.tm_year,.tm_mon=old.tm_mon,.tm_mday=old.tm_mday,.tm_hour=old.tm_hour,.tm_min=old.tm_min,.tm_sec=old.tm_sec};
        if(!rtc_write_needed(now,timegm(&t))){close(fd);return "Hardware clock already correct";}
    }
    struct rtc_time next={.tm_sec=utc.tm_sec,.tm_min=utc.tm_min,.tm_hour=utc.tm_hour,.tm_mday=utc.tm_mday,.tm_mon=utc.tm_mon,.tm_year=utc.tm_year};
    const char *result=ioctl(fd,RTC_SET_TIME,&next)==0?"Hardware clock synchronized (UTC)":"Hardware clock could not be saved";
    close(fd);return result;
}
static void rtc_status(const char *msg){
    FILE *f=fopen("/run/rtc-sync.status","w");if(f){fprintf(f,"%s\n",msg);fclose(f);}
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--self-test")){
        return rtc_write_needed(100,96)||!rtc_write_needed(100,0)||!rtc_write_needed(100,120)?1:0;
    }
    bool update_rtc=argc==2&&!strcmp(argv[1],"sync-rtc");
    if(argc>2||(argc==2&&!update_rtc&&strcmp(argv[1],"sync")))return 2;
    struct addrinfo hints={.ai_family=AF_INET,.ai_socktype=SOCK_DGRAM},*list;
    FILE *log=fopen("/run/time-sync.log","w");
    if(getaddrinfo("time.cloudflare.com","123",&hints,&list)){if(log){fputs("DNS resolution failed\n",log);fclose(log);}rtc_status("Hardware clock unchanged: network time failed");return 1;}
    int result=1;
    for(struct addrinfo *a=list;a;a=a->ai_next){
        int fd=socket(a->ai_family,a->ai_socktype|SOCK_CLOEXEC,a->ai_protocol);if(fd<0)continue;
        unsigned char req[48]={0},resp[512];req[0]=0x23;
        if(getrandom(req+40,8,0)!=8){close(fd);break;}
        struct pollfd p={.fd=fd,.events=POLLIN};
        if(!connect(fd,a->ai_addr,a->ai_addrlen)&&send(fd,req,48,0)==48&&poll(&p,1,2500)>0){
            ssize_t n=recv(fd,resp,sizeof resp,0);
            if(n>=48&&(resp[0]&7)==4&&(resp[0]>>6)!=3&&resp[1]>=1&&resp[1]<=15&&!memcmp(resp+24,req+40,8)){
                uint64_t ntp=be32(resp+40);if(ntp<2208988800ULL)ntp+=4294967296ULL;
                uint64_t epoch=ntp-2208988800ULL;
                if(epoch>=1577836800ULL&&epoch<=4102444800ULL){
                    struct timespec t={.tv_sec=(time_t)epoch,.tv_nsec=(long)((uint64_t)be32(resp+44)*1000000000ULL>>32)};
                    if(!clock_settime(CLOCK_REALTIME,&t)){result=0;rtc_status(update_rtc?sync_rtc(t.tv_sec):"Hardware clock sync disabled");}
                }
            }
        }
        close(fd);if(!result)break;
    }
    freeaddrinfo(list);if(result)rtc_status("Hardware clock unchanged: network time failed");
    if(log){fprintf(log,"%s\n",result?"No valid NTP reply or clock update failed":"Network clock synchronized");fclose(log);}return result;
}
