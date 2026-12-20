/* Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt. */
#define _GNU_SOURCE
#include "kvmcast.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>
enum { HELLO, FRAME_HEADER, FRAME_PAYLOAD };
enum { RAW=0, JPEG=1, AVC=2, PCM=3, FLOW=4, LOCAL_PNG=5 };
long long kvc_now(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return t.tv_sec*1000LL+t.tv_nsec/1000000;}
static const char *media_path(void){const char *p=getenv("KVC_MEDIA_HELPER");return p?p:"/bin/casting-media";}
static const char *audio_path(void){const char *p=getenv("KVC_AUDIO_HELPER");return p?p:"/bin/casting-audio";}
static unsigned capabilities(void){return KVC_LEGACY|KVC_FLOW|(access(media_path(),X_OK)==0?KVC_JPEG|KVC_H264:0)|(access(audio_path(),X_OK)==0?KVC_AUDIO:0);}
static bool new_pin(Kvc *k){uint32_t r;if(getrandom(&r,sizeof r,0)!=(ssize_t)sizeof r)return false;snprintf(k->pin,sizeof k->pin,"%08u",r%100000000u);return true;}
void kvc_init(Kvc *k){memset(k,0,sizeof *k);k->listener=k->client=k->discovery=k->media_fd=k->audio_fd=-1;k->volume=75;k->discovery_enabled=true;}
static void close_worker(int *fd,pid_t *pid){
    if(*fd>=0){close(*fd);*fd=-1;}
    if(*pid>0){int status;pid_t r=waitpid(*pid,&status,WNOHANG);if(r==0){kill(*pid,SIGKILL);while(waitpid(*pid,&status,0)<0&&errno==EINTR){}}*pid=0;}
}
static void media_stop(Kvc *k){
    close_worker(&k->media_fd,&k->media_pid);
    if(k->media){munmap(k->media,sizeof *k->media);k->media=NULL;}
}
static bool media_start(Kvc *k){
    if(k->media)return true;
    int mem=memfd_create("casting-media",MFD_CLOEXEC),s[2]={-1,-1};
    if(mem<0)return false;
    if(ftruncate(mem,sizeof(MediaShared))||socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,s)){close(mem);return false;}
    MediaShared *m=mmap(NULL,sizeof *m,PROT_READ|PROT_WRITE,MAP_SHARED,mem,0);
    if(m==MAP_FAILED){close(mem);close(s[0]);close(s[1]);return false;}
    pid_t pid=fork();
    if(pid==0){
        int a=fcntl(mem,F_DUPFD_CLOEXEC,10),b=fcntl(s[1],F_DUPFD_CLOEXEC,10);
        if(a<0||b<0||dup2(a,3)<0||dup2(b,4)<0)_exit(126);
        execl(media_path(),media_path(),(char *)NULL);_exit(127);
    }
    close(mem);close(s[1]);
    if(pid<0){munmap(m,sizeof *m);close(s[0]);return false;}
    k->media=m;k->media_pid=pid;k->media_fd=s[0];return true;
}
static bool audio_start(Kvc *k){
    if(k->audio_fd>=0)return true;
    if(k->audio_failed)return false;
    int s[2];if(socketpair(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0,s))return false;
    int bytes=20000;setsockopt(s[0],SOL_SOCKET,SO_SNDBUF,&bytes,sizeof bytes);
    pid_t pid=fork();
    if(pid==0){
        if(dup2(s[1],0)<0)_exit(126);
        const char *test=getenv("KVC_AUDIO_DEVICE");
        if(test)execl(audio_path(),audio_path(),test,(char *)NULL);
        else execl(audio_path(),audio_path(),(char *)NULL);
        _exit(127);
    }
    close(s[1]);
    if(pid<0){close(s[0]);return false;}
    k->audio_fd=s[0];k->audio_pid=pid;return true;
}
void kvc_volume(Kvc *k,unsigned volume,bool muted){k->volume=volume>100?100:volume;k->muted=muted;if(muted)close_worker(&k->audio_fd,&k->audio_pid);}
static void audio(Kvc *k){
    if(k->muted||!k->volume)return;
    if(!audio_start(k)){k->audio_drops++;return;}
    if(k->audio_pid>0&&waitpid(k->audio_pid,NULL,WNOHANG)==k->audio_pid){k->audio_pid=0;close_worker(&k->audio_fd,&k->audio_pid);k->audio_failed=true;k->audio_drops++;return;}
    for(size_t i=0;i<k->packed_size;i+=2){
        int16_t x=(int16_t)((unsigned)k->packed[i]|((unsigned)k->packed[i+1]<<8));
        int16_t y=(int16_t)((int)x*(int)k->volume/100);
        k->packed[i]=(uint8_t)y;k->packed[i+1]=(uint8_t)((uint16_t)y>>8);
    }
    if(send(k->audio_fd,k->packed,k->packed_size,MSG_DONTWAIT|MSG_NOSIGNAL)==(ssize_t)k->packed_size)k->audio_packets++;
    else k->audio_drops++;
}
void kvc_disconnect(Kvc *k){
    if(k->client>=0)close(k->client);
    k->client=-1;k->authenticated=false;k->frame_ready=false;k->flow=k->ack_pending=false;k->have=0;k->stage=HELLO;
    media_stop(k);close_worker(&k->audio_fd,&k->audio_pid);k->audio_failed=false;
    free(k->packed);free(k->rgb);k->packed=k->rgb=NULL;k->rgb_capacity=k->packed_capacity=0;k->width=k->height=k->decode_ms=0;
    k->frames=k->audio_packets=k->audio_drops=k->last_codec=k->version=0;k->bytes=0;
    if(!new_pin(k))k->pin[0]=0;
}
void kvc_set_discovery(Kvc *k,bool enabled){
    k->discovery_enabled=enabled;
    if(!enabled){if(k->discovery>=0)close(k->discovery);k->discovery=-1;return;}
    if(k->listener<0||k->discovery>=0)return;
    int s=socket(AF_INET,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);if(s<0)return;
    struct sockaddr_in a={.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_ANY),.sin_port=htons(KVC_DISCOVERY_PORT)};
    if(bind(s,(struct sockaddr *)&a,sizeof a)<0){close(s);return;}
    k->discovery=s;
}
void kvc_stop(Kvc *k){kvc_disconnect(k);if(k->listener>=0)close(k->listener);k->listener=-1;k->pin[0]=0;if(k->discovery>=0)close(k->discovery);k->discovery=-1;}
bool kvc_start(Kvc *k,unsigned port){
    if(k->listener>=0)return true;
    if(!new_pin(k))return false;
    int s=socket(AF_INET,SOCK_STREAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);if(s<0)return false;
    int one=1;setsockopt(s,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
    struct sockaddr_in a={.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_ANY),.sin_port=htons((uint16_t)port)};
    if(bind(s,(struct sockaddr *)&a,sizeof a)<0||listen(s,4)<0){close(s);return false;}
    k->listener=s;k->port=port;k->caps=capabilities();kvc_set_discovery(k,k->discovery_enabled);return true;
}
void kvc_discover(Kvc *k){
    if(k->discovery<0)return;
    uint8_t b[64];struct sockaddr_in peer;socklen_t n=sizeof peer;
    ssize_t got=recvfrom(k->discovery,b,sizeof b,0,(struct sockaddr *)&peer,&n);
    if(got!=12||memcmp(b,"KVD2",4))return;
    long long now=kvc_now();if(now-k->last_discovery<30)return;k->last_discovery=now;
    memcpy(b,"KVR2",4);b[12]=(uint8_t)(k->port>>8);b[13]=(uint8_t)k->port;
    b[14]=0;b[15]=(uint8_t)k->caps;b[16]=k->client>=0?1:0;
    char name[25]="Casting OS";FILE *f=fopen("/run/casting-name","r");if(f){if(fgets(name,sizeof name,f))name[strcspn(name,"\r\n")]=0;fclose(f);}size_t len=strlen(name);b[17]=(uint8_t)len;memcpy(b+18,name,len);
    sendto(k->discovery,b,18+len,MSG_NOSIGNAL,(struct sockaddr *)&peer,n);
}
void kvc_accept(Kvc *k){
    int c=accept4(k->listener,NULL,NULL,SOCK_NONBLOCK|SOCK_CLOEXEC);if(c<0)return;
    if(k->client>=0||kvc_now()<k->lock_until||!k->pin[0]){close(c);return;}
    int one=1;setsockopt(c,IPPROTO_TCP,TCP_NODELAY,&one,sizeof one);
    k->client=c;k->have=0;k->target=12;k->stage=HELLO;k->deadline=kvc_now()+5000;
}
static unsigned get16(const uint8_t *p){return ((unsigned)p[0]<<8)|p[1];}
static uint32_t get32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
void kvc_set_display(Kvc *k,unsigned w,unsigned h){k->display_w=w>65535?65535:w;k->display_h=h>65535?65535:h;}
void kvc_feedback(Kvc *k){
    if(!k->ack_pending||k->client<0)return;
    k->ack_pending=false;
    unsigned ms=(unsigned)(kvc_now()-k->frame_begin);
    uint8_t reply[8]={'A','C','K','2',(uint8_t)(ms>>24),(uint8_t)(ms>>16),(uint8_t)(ms>>8),(uint8_t)ms};
    if(send(k->client,reply,sizeof reply,MSG_NOSIGNAL)!=(ssize_t)sizeof reply)kvc_disconnect(k);
}
static bool equal_pin(const uint8_t *a,const char *b){unsigned diff=0;for(int i=0;i<8;i++)diff|=a[i]^(unsigned char)b[i];return diff==0;}
static bool frame_buffer(Kvc *k,size_t raw){
    if(k->rgb_capacity>=raw)return true;
    uint8_t *p=realloc(k->rgb,raw);if(!p)return false;k->rgb=p;k->rgb_capacity=raw;return true;
}
static int decode_frame(Kvc *k){
    size_t raw=(size_t)k->next_width*k->next_height*3;
    if(!frame_buffer(k,raw))return -1;
    if(k->kind==RAW){
        uLongf out=raw;
        return uncompress(k->rgb,&out,k->packed,k->packed_size)==Z_OK&&out==raw?1:-1;
    }
    if(!media_start(k))return -1;
    MediaShared *m=k->media;
    m->codec=k->kind==JPEG?MEDIA_JPEG:k->kind==LOCAL_PNG?MEDIA_PNG:MEDIA_H264;m->w=k->next_width;m->h=k->next_height;m->size=(uint32_t)k->packed_size;
    memcpy(m->packed,k->packed,k->packed_size);
    if(send(k->media_fd,"D",1,MSG_NOSIGNAL)!=1)return -1;
    struct pollfd p={.fd=k->media_fd,.events=POLLIN};
    if(poll(&p,1,1500)<=0||!(p.revents&POLLIN))return -1;
    char response;if(recv(k->media_fd,&response,1,0)!=1||response!='R')return -1;
    if(m->status==1)memcpy(k->rgb,m->rgb,raw);
    return m->status;
}
void kvc_receive(Kvc *k){
    if(k->client<0||k->ack_pending)return;
    /* Bounded dispatch avoids starving keyboard events; PCM shares the paired stream. */
    unsigned work=0;
    while(work++<12){
        uint8_t *dst=k->stage==FRAME_PAYLOAD?k->packed:k->header;
        ssize_t n=recv(k->client,dst+k->have,k->target-k->have,0);
        if(n==0){kvc_disconnect(k);return;}
        if(n<0){if(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR)return;kvc_disconnect(k);return;}
        k->have+=(size_t)n;if(k->have<k->target)return;
        k->have=0;
        if(k->stage==HELLO){
            unsigned v=!memcmp(k->header,"KVC1",4)?1:!memcmp(k->header,"KVC2",4)?2:0;
            if(!v||!equal_pin(k->header+4,k->pin)){
                send(k->client,"NOPE",4,MSG_NOSIGNAL);
                if(++k->failed>=3){k->lock_until=kvc_now()+30000;k->failed=0;}
                kvc_disconnect(k);return;
            }
            uint8_t reply[8]={'O','K','2','!',0,0,0,(uint8_t)k->caps};
            if(v==1?send(k->client,"OKAY",4,MSG_NOSIGNAL)!=4:send(k->client,reply,8,MSG_NOSIGNAL)!=8){kvc_disconnect(k);return;}
            k->version=v;k->authenticated=true;k->failed=0;k->stage=FRAME_HEADER;k->target=12;k->deadline=kvc_now()+10000;
        }else if(k->stage==FRAME_HEADER){
            unsigned w=get16(k->header+4),h=get16(k->header+6);uint32_t size=get32(k->header+8);
            unsigned kind=99;
            if(!memcmp(k->header,"FRM1",4))kind=RAW;
            else if(k->version==2&&!memcmp(k->header,"JPG2",4)&&(k->caps&KVC_JPEG))kind=JPEG;
            else if(k->version==2&&!memcmp(k->header,"H264",4)&&(k->caps&KVC_H264))kind=AVC;
            else if(k->version==2&&!memcmp(k->header,"AUD2",4)&&(k->caps&KVC_AUDIO))kind=PCM;
            else if(k->version==2&&!memcmp(k->header,"FLW2",4)&&!k->flow&&!k->frames)kind=FLOW;
            bool valid=kind==FLOW?w==0&&h==0&&size==1:kind==PCM?w==48000&&h==2&&size<=3840&&size%4==0:
                kind<=AVC&&w&&h&&w<=KVC_MAX_W&&h<=KVC_MAX_H&&size<=MEDIA_PACKED;
            if(!valid||!size){kvc_disconnect(k);return;}
            if(k->packed_capacity<size){uint8_t *p=realloc(k->packed,size);if(!p){kvc_disconnect(k);return;}k->packed=p;k->packed_capacity=size;}
            k->kind=kind;k->next_width=w;k->next_height=h;k->packed_size=size;k->stage=FRAME_PAYLOAD;k->target=size;
            if(kind<=AVC)k->frame_begin=kvc_now();
        }else{
            k->bytes+=k->packed_size+12;
            if(k->kind==FLOW){
                if(k->packed[0]!=1){kvc_disconnect(k);return;}
                k->flow=true;
                uint8_t reply[8]={'F','M','T','2',(uint8_t)(k->display_w>>8),(uint8_t)k->display_w,(uint8_t)(k->display_h>>8),(uint8_t)k->display_h};
                if(send(k->client,reply,sizeof reply,MSG_NOSIGNAL)!=(ssize_t)sizeof reply){kvc_disconnect(k);return;}
            }else if(k->kind==PCM)audio(k);
            else{
                long long start=kvc_now();
                int decoded=decode_frame(k);
                k->decode_ms=(unsigned)(kvc_now()-start);
                if(decoded<0){kvc_disconnect(k);return;}
                if(decoded==1){k->width=k->next_width;k->height=k->next_height;k->frame_ready=true;k->frames++;k->last_codec=k->kind;}
                if(k->flow)k->ack_pending=true;
            }
            k->stage=FRAME_HEADER;k->target=12;k->deadline=kvc_now()+10000;
            if(k->frame_ready||k->ack_pending)return;
        }
    }
}
void kvc_expire(Kvc *k){if(k->client>=0&&kvc_now()>k->deadline)kvc_disconnect(k);}
bool kvc_ipv4(char *out,size_t length){
    struct ifaddrs *list=NULL;bool found=false;if(getifaddrs(&list)!=0)return false;
    for(struct ifaddrs *i=list;i;i=i->ifa_next){
        if(!i->ifa_addr||i->ifa_addr->sa_family!=AF_INET||!(i->ifa_flags&IFF_UP)||(i->ifa_flags&IFF_LOOPBACK))continue;
        struct sockaddr_in *a=(struct sockaddr_in*)i->ifa_addr;if(inet_ntop(AF_INET,&a->sin_addr,out,length)){found=true;break;}
    }freeifaddrs(list);return found;
}
bool kvc_local_jpeg(Kvc *k,const char *path){
    /* Open only regular files, not symlinks, and cap compressed data. */
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);if(fd<0)return false;
    struct stat st;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<4||st.st_size>MEDIA_PACKED){close(fd);return false;}
    size_t n=(size_t)st.st_size;uint8_t *p=malloc(n);if(!p){close(fd);return false;}
    size_t have=0;while(have<n){ssize_t r=read(fd,p+have,n-have);if(r<=0)break;have+=(size_t)r;}close(fd);
    unsigned w=0,h=0;size_t i=2;
    bool png=have==n&&n>=24&&!memcmp(p,"\x89PNG\r\n\x1a\n",8)&&!memcmp(p+12,"IHDR",4);
    if(png){
        uint32_t pw=0,ph=0;for(unsigned j=16;j<20;j++)pw=(pw<<8)|p[j];for(unsigned j=20;j<24;j++)ph=(ph<<8)|p[j];
        w=pw;h=ph;
    }
    if(have==n&&p[0]==255&&p[1]==216)while(i+3<n){
        if(p[i++]!=255)break;
        while(i<n&&p[i]==255)i++;
        if(i>=n)break;
        unsigned m=p[i++];if(m==0xda||m==0xd9)break;
        if(m==0x01||(m>=0xd0&&m<=0xd7))continue;
        if(i+2>n)break;
        size_t len=(size_t)p[i]*256+p[i+1];if(len<2||len>n-i)break;
        if((m==0xc0||m==0xc1||m==0xc2)&&len>=8){h=(unsigned)p[i+3]*256+p[i+4];w=(unsigned)p[i+5]*256+p[i+6];break;}
        i+=len;
    }
    if(!w||!h||w>KVC_MAX_W||h>KVC_MAX_H){free(p);return false;}
    free(k->packed);k->packed=p;k->packed_size=k->packed_capacity=n;k->kind=png?LOCAL_PNG:JPEG;k->next_width=w;k->next_height=h;
    if(decode_frame(k)!=1){kvc_disconnect(k);return false;}
    k->width=w;k->height=h;return true;
}
