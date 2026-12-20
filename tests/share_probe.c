#define _GNU_SOURCE
#include "../src/media_share.h"
#include <assert.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
static long long now_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (long long)t.tv_sec*1000+t.tv_nsec/1000000;}
int main(int argc,char **argv){
    if(argc!=4)return 2;
    MediaShare s;share_init(&s);assert(share_listen(&s,(unsigned)atoi(argv[1])));
    puts("ready");fflush(stdout);
    long long end=now_ms()+12000;
    while(now_ms()<end){
        enum share_phase before=s.phase;
        share_tick(&s,argv[2],"12345678",true,now_ms());
        if(before!=s.phase&&s.phase==SHARE_APPROVAL){puts("approval");fflush(stdout);share_choose(&s,atoi(argv[3])!=0,now_ms());}
        if(s.phase==SHARE_DONE||s.phase==SHARE_ERROR){puts(s.message);fflush(stdout);share_stop(&s);return 0;}
        struct pollfd fds[2]={{s.phase==SHARE_IDLE?s.listener:-1,POLLIN,0},{s.client,POLLIN,0}};poll(fds,2,20);
    }
    share_stop(&s);return 0;
}
