/* Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt. */
#define _GNU_SOURCE
#include "media_share.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#define MIB (1024ULL*1024)
static const char *extension(const char *n){const char *e=strrchr(n,'.');return e?e:"";}
bool share_name_valid(const char *n){
    size_t l=strlen(n);if(l<5||l>SHARE_NAME||n[0]=='.'||n[0]==' '||n[l-1]==' '||strstr(n,".."))return false;
    if(strspn(n,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ._-")!=l)return false;
    const char *e=extension(n);
    return !strcasecmp(e,".jpg")||!strcasecmp(e,".jpeg")||!strcasecmp(e,".png")||!strcasecmp(e,".wav");
}
static void close_fd(int *p){if(*p>=0)close(*p);*p=-1;}
static void clear_file(MediaShare *s){
    close_fd(&s->file);
    if(s->dir>=0&&s->temp[0])unlinkat(s->dir,s->temp,0);
    s->temp[0]=0;close_fd(&s->dir);
}
static void reply(MediaShare *s,char c){if(s->client>=0)(void)send(s->client,&c,1,MSG_NOSIGNAL|MSG_DONTWAIT);}
static void finish(MediaShare *s,char code,const char *message,enum share_phase phase){
    clear_file(s);reply(s,code);close_fd(&s->client);s->phase=phase;
    snprintf(s->message,sizeof s->message,"%s",message);
}
void share_init(MediaShare *s){memset(s,0,sizeof *s);s->listener=s->client=s->dir=s->file=-1;}
bool share_listen(MediaShare *s,unsigned port){
    if(s->listener>=0)return true;
    int fd=socket(AF_INET,SOCK_STREAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);if(fd<0)return false;
    int one=1;setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
    struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(port),.sin_addr.s_addr=htonl(INADDR_ANY)};
    if(bind(fd,(struct sockaddr*)&a,sizeof a)||listen(fd,2)){close(fd);return false;}s->listener=fd;return true;
}
void share_dismiss(MediaShare *s){close_fd(&s->client);clear_file(s);s->phase=SHARE_IDLE;s->message[0]=0;}
void share_stop(MediaShare *s){if(s->client>=0)reply(s,'D');share_dismiss(s);close_fd(&s->listener);}
static uint64_t mem_available(void){
    FILE *f=fopen("/proc/meminfo","r");if(!f)return 0;char line[100];unsigned long long k=0;
    while(fgets(line,sizeof line,f))if(sscanf(line,"MemAvailable: %llu kB",&k)==1)break;
    fclose(f);return k*1024;
}
static bool capacity(MediaShare *s,bool persistent){
    struct statvfs v;if(fstatvfs(s->dir,&v))return false;
    uint64_t limit=persistent?512*MIB:16*MIB;
    const char *e=extension(s->name);
    if(strcasecmp(e,".wav"))limit=4*MIB;
    if(s->size<12||s->size>limit)return false;
    if((persistent||v.f_blocks)&&(uint64_t)v.f_bavail*v.f_frsize<s->size+8*MIB)return false;
    /* All live files occupy RAM even if ramfs reports effectively infinite space. */
    if(!persistent&&mem_available()<s->size+64*MIB)return false;
    return true;
}
static bool type_ok(MediaShare *s){
    const unsigned char *p=s->magic;const char *e=extension(s->name);
    if(!strcasecmp(e,".wav"))return !memcmp(p,"RIFF",4)&&!memcmp(p+8,"WAVE",4);
    if(!strcasecmp(e,".png"))return s->magic_size>=16&&!memcmp(p,"\x89PNG\r\n\x1a\n",8)&&!memcmp(p+12,"IHDR",4);
    return p[0]==0xff&&p[1]==0xd8&&p[2]==0xff;
}
void share_choose(MediaShare *s,bool accept,long long now){
    if(!accept&&(s->phase==SHARE_APPROVAL||s->phase==SHARE_TRANSFER)){finish(s,'D',"Transfer cancelled",SHARE_ERROR);return;}
    if(s->phase!=SHARE_APPROVAL)return;
    uint64_t r=0;
    if(getrandom(&r,sizeof r,0)!=(ssize_t)sizeof r){finish(s,'E',"Could not create a temporary file",SHARE_ERROR);return;}
    snprintf(s->temp,sizeof s->temp,".upload-%016llx.part",(unsigned long long)r);
    s->file=openat(s->dir,s->temp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(s->file<0){s->temp[0]=0;finish(s,'E',"Could not create a temporary file",SHARE_ERROR);return;}
    if(send(s->client,"A",1,MSG_NOSIGNAL|MSG_DONTWAIT)!=1){finish(s,'E',"Sender disconnected",SHARE_ERROR);return;}
    s->phase=SHARE_TRANSFER;s->deadline=now+15000;
}
bool share_tick(MediaShare *s,const char *directory,const char *pin,bool persistent,long long now){
    enum share_phase before=s->phase;unsigned old=s->progress;
    if(s->phase==SHARE_IDLE&&s->listener>=0&&now>=s->blocked){
        struct sockaddr_in a;socklen_t n=sizeof a;
        int fd=accept4(s->listener,(struct sockaddr*)&a,&n,SOCK_NONBLOCK|SOCK_CLOEXEC);
        if(fd>=0){s->client=fd;s->phase=SHARE_HEADER;s->have=0;s->target=22;s->size=s->received=0;s->progress=0;s->magic_size=0;
            memset(s->magic,0,sizeof s->magic);s->deadline=now+5000;
            inet_ntop(AF_INET,&a.sin_addr,s->peer,sizeof s->peer);}
    }
    if(s->phase==SHARE_HEADER){
        ssize_t n=recv(s->client,s->header+s->have,s->target-s->have,0);
        if(n>0)s->have+=(size_t)n;
        else if(!n||(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)){finish(s,'E',"Sender disconnected",SHARE_IDLE);}
        if(s->phase==SHARE_HEADER&&s->have==22&&s->target==22){
            unsigned len=(unsigned)s->header[20]*256+s->header[21];
            unsigned diff=0;for(unsigned i=0;i<8;i++)diff|=s->header[i+4]^(strlen(pin)==8?(unsigned char)pin[i]:0);
            if(memcmp(s->header,"KMS1",4)||strlen(pin)!=8||diff||!len||len>SHARE_NAME){
                if(++s->failures>=3){s->blocked=now+30000;s->failures=0;}
                finish(s,'D',"Invalid request",SHARE_IDLE);
            }else{
                s->failures=0;s->target=22+len;
                for(unsigned i=12;i<20;i++)s->size=(s->size<<8)|s->header[i];
            }
        }
        if(s->phase==SHARE_HEADER&&s->target>22&&s->have==s->target){
            size_t len=s->target-22;
            memcpy(s->name,s->header+22,len);s->name[len]=0;
            if(strlen(s->name)!=len||!share_name_valid(s->name)){finish(s,'E',"Unsupported media filename",SHARE_IDLE);}
            else{
                s->dir=open(directory,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
                struct stat st;
                if(s->dir<0||!capacity(s,persistent)){finish(s,'E',"File too large or storage full",SHARE_IDLE);}
                else if(fstatat(s->dir,s->name,&st,AT_SYMLINK_NOFOLLOW)==0||errno!=ENOENT){finish(s,'E',"A file with this name already exists",SHARE_IDLE);}
                else{s->phase=SHARE_APPROVAL;s->deadline=now+30000;}
            }
        }
    }else if(s->phase==SHARE_APPROVAL){
        unsigned char b;ssize_t n=recv(s->client,&b,1,MSG_PEEK);
        if(n>=0||(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR))finish(s,'D',"Sender disconnected or sent before approval",SHARE_ERROR);
    }else if(s->phase==SHARE_TRANSFER){
        unsigned char buf[65536];uint64_t remaining=s->size-s->received;
        ssize_t n=recv(s->client,buf,remaining<sizeof buf?(size_t)remaining:sizeof buf,0);
        if(n>0){
            size_t count=(size_t)n,copy=sizeof s->magic-s->magic_size;if(copy>count)copy=count;
            memcpy(s->magic+s->magic_size,buf,copy);s->magic_size+=copy;
            size_t pos=0;while(pos<count){ssize_t w=write(s->file,buf+pos,count-pos);if(w<0&&errno==EINTR)continue;if(w<=0)break;pos+=(size_t)w;}
            if(pos!=count){finish(s,'E',"Could not write media",SHARE_ERROR);}
            else{
                s->received+=count;s->deadline=now+15000;s->progress=(unsigned)(s->received*100/s->size);
                if(s->received==s->size){
                    bool ok=type_ok(s)&&fsync(s->file)==0;
                    close_fd(&s->file);
                    /* Atomic no-overwrite publication, even if another file appeared. */
                    if(ok&&linkat(s->dir,s->temp,s->dir,s->name,0)==0){
                        unlinkat(s->dir,s->temp,0);s->temp[0]=0;
                        if(fsync(s->dir)==0)finish(s,'S',"Saved to Media Player",SHARE_DONE);
                        else finish(s,'E',"File saved, but storage synchronization failed",SHARE_ERROR);
                    }else finish(s,'E',"Invalid format or file already exists",SHARE_ERROR);
                }
            }
        }else if(!n||(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR))finish(s,'E',"Transfer interrupted",SHARE_ERROR);
    }
    if((s->phase==SHARE_HEADER||s->phase==SHARE_APPROVAL||s->phase==SHARE_TRANSFER)&&now>=s->deadline){
        finish(s,'D',"Request timed out",s->phase==SHARE_HEADER?SHARE_IDLE:SHARE_ERROR);
    }
    return before!=s->phase||old!=s->progress;
}
