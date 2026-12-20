#define _GNU_SOURCE
#include <sys/socket.h>
#include <sys/random.h>
#include <netdb.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <stdio.h>
#include <poll.h>
static uint32_t be32(const unsigned char *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
int main(void){
    struct addrinfo hints={.ai_family=AF_INET,.ai_socktype=SOCK_DGRAM},*list;
    FILE *log=fopen("/run/time-sync.log","w");
    if(getaddrinfo("time.cloudflare.com","123",&hints,&list)){if(log){fputs("DNS resolution failed\n",log);fclose(log);}return 1;}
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
                if(epoch>=1577836800ULL&&epoch<=4102444800ULL){struct timespec t={.tv_sec=(time_t)epoch,.tv_nsec=(long)((uint64_t)be32(resp+44)*1000000000ULL>>32)};if(!clock_settime(CLOCK_REALTIME,&t))result=0;}
            }
        }
        close(fd);if(!result)break;
    }
    freeaddrinfo(list);if(log){fprintf(log,"%s\n",result?"No valid NTP reply or clock update failed":"Network clock synchronized");fclose(log);}return result;
}
