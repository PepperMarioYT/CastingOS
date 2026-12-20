#include "../src/kvmcast.h"
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
    if(argc<2||argc>3)return 2;
    unsigned wanted=argc==3?(unsigned)atoi(argv[2]):1;
    Kvc k;kvc_init(&k);
    kvc_set_display(&k,1280,800);
    if(!kvc_start(&k,(unsigned)atoi(argv[1])))return 3;
    printf("PIN %s\n",k.pin);fflush(stdout);
    long long end=kvc_now()+15000;
    unsigned count=0;
    while(kvc_now()<end){
        struct pollfd p[3]={{.fd=k.listener,.events=POLLIN},{.fd=k.client,.events=POLLIN},{.fd=k.discovery,.events=POLLIN}};
        int old=k.client;if(poll(p,3,100)<0)break;
        if(p[0].revents&POLLIN)kvc_accept(&k);
        if(p[2].revents&POLLIN)kvc_discover(&k);
        if(old>=0&&old==k.client&&(p[1].revents&(POLLIN|POLLHUP|POLLERR)))kvc_receive(&k);
        kvc_expire(&k);
        kvc_feedback(&k);
        if(k.frame_ready){
            printf("FRAME %u %u %u %u %u\n",k.width,k.height,k.rgb[0],k.rgb[1],k.rgb[2]);fflush(stdout);k.frame_ready=false;
            if(++count>=wanted){if(argc==3){printf("AUDIO %u %u\n",k.audio_packets,k.audio_drops);fflush(stdout);}kvc_stop(&k);return 0;}
        }
    }
    kvc_stop(&k);return 4;
}
