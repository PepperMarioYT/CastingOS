#define _GNU_SOURCE
#include "wfd_client.h"
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
void wfd_init(WfdClient *w){memset(w,0,sizeof *w);w->phase=WFD_IDLE;strcpy(w->status,"Enter to start wireless display discovery");}
void wfd_stop(WfdClient *w){
    if(w->shared)atomic_store(&w->shared->command,WFD_STOP);
    if(w->pid>0){
        for(int i=0;i<30;i++){if(waitpid(w->pid,NULL,WNOHANG)!=0){w->pid=0;break;}usleep(50000);}
        if(w->pid>0){kill(-w->pid,SIGTERM);kill(w->pid,SIGTERM);for(int i=0;i<10;i++){if(waitpid(w->pid,NULL,WNOHANG)!=0){w->pid=0;break;}usleep(50000);}}
        if(w->pid>0){kill(-w->pid,SIGKILL);kill(w->pid,SIGKILL);waitpid(w->pid,NULL,0);}
    }
    if(w->shared)munmap(w->shared,sizeof *w->shared);
    free(w->rgb);wfd_init(w);
}
static bool start(WfdClient *w,const char *path){
    wfd_stop(w);
    int input=-1;if(path){input=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);struct stat st;if(input<0)return false;if(fstat(input,&st)||!S_ISREG(st.st_mode)||st.st_size>512LL*1024*1024){close(input);return false;}}
    int fd=memfd_create("casting-wfd",MFD_CLOEXEC);if(fd<0){if(input>=0)close(input);return false;}
    if(ftruncate(fd,sizeof(WfdShared))<0){close(fd);if(input>=0)close(input);return false;}
    WfdShared *m=mmap(NULL,sizeof *m,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);if(m==MAP_FAILED){close(fd);if(input>=0)close(input);return false;}
    uint8_t *rgb=malloc(WFD_RGB);if(!rgb){munmap(m,sizeof *m);close(fd);if(input>=0)close(input);return false;}
    atomic_store(&m->phase,WFD_SEARCH);atomic_store(&m->volume,75);strcpy(m->status,path?"Opening media":"Starting Wi-Fi Direct");
    pid_t pid=fork();if(pid==0){setpgid(0,0);if(path){int a=fcntl(fd,F_DUPFD_CLOEXEC,10),b=fcntl(input,F_DUPFD_CLOEXEC,10);if(a<0||b<0||dup2(a,3)<0||dup2(b,4)<0)_exit(126);close_range(5,~0U,0);execl("/bin/casting-files","casting-files",(char*)NULL);_exit(127);}if(dup2(fd,3)<0||fcntl(3,F_SETFD,0)<0)_exit(126);execl("/bin/casting-wfd-radio","casting-wfd-radio",(char*)NULL);_exit(127);}
    close(fd);if(input>=0)close(input);if(pid<0){free(rgb);munmap(m,sizeof *m);return false;}
    setpgid(pid,pid);w->shared=m;w->pid=pid;w->rgb=rgb;w->phase=WFD_SEARCH;strcpy(w->status,path?"Opening media":"Starting Wi-Fi Direct");return true;
}
bool wfd_start(WfdClient *w){return start(w,NULL);}
bool files_start(WfdClient *w,const char *path){return start(w,path);}
void wfd_command(WfdClient *w,unsigned cmd){if(w->shared)atomic_store(&w->shared->command,cmd);}
bool wfd_tick(WfdClient *w,unsigned volume,bool muted){
    if(!w->shared)return false;
    bool changed=false;w->frame_ready=false;
    atomic_store(&w->shared->volume,volume);atomic_store(&w->shared->muted,muted);
    unsigned phase=atomic_load_explicit(&w->shared->phase,memory_order_acquire);
    char message[160],peer[24];memcpy(message,w->shared->status,sizeof message);message[sizeof message-1]=0;memcpy(peer,w->shared->peer,sizeof peer);peer[sizeof peer-1]=0;
    if(phase!=w->phase||strcmp(message,w->status)||strcmp(peer,w->peer)){w->phase=phase;strcpy(w->status,message);strcpy(w->peer,peer);changed=true;}
    unsigned seq=atomic_load_explicit(&w->shared->sequence,memory_order_acquire);
    if(seq!=w->sequence&&!(seq&1)&&phase==WFD_PLAY){
        unsigned width=atomic_load(&w->shared->width),height=atomic_load(&w->shared->height);
        if(width&&height&&width<=WFD_W&&height<=WFD_H){
            memcpy(w->rgb,w->shared->rgb,(size_t)width*height*3);
            if(atomic_load_explicit(&w->shared->sequence,memory_order_acquire)==seq){w->sequence=seq;w->width=width;w->height=height;w->frame_ready=true;}
        }
    }
    w->frames=atomic_load(&w->shared->frames);w->audio_packets=atomic_load(&w->shared->audio_packets);w->audio_drops=atomic_load(&w->shared->audio_drops);
    if(w->pid>0&&waitpid(w->pid,NULL,WNOHANG)==w->pid){w->pid=0;if(w->phase!=WFD_ERROR&&w->phase!=WFD_FINISHED){w->phase=WFD_ERROR;strcpy(w->status,"Miracast service exited");changed=true;}}
    if(w->phase==WFD_ERROR||w->phase==WFD_FINISHED){w->width=w->height=0;}
    return changed;
}
