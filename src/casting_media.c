/* Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt. */
/* Separate, bounded decoder worker. Uses only the public C ABI of GdkPixbuf
   and OpenH264 2.6 (see MEDIA-DEPENDENCIES.txt). No graphical toolkit is loaded
   into the launcher. Decoder failures never execute privileged UI code. */
#define _GNU_SOURCE
#include "media_wire.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <grp.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <stdio.h>

/* Opaque GObject types and published functions. */
typedef struct PixLoader PixLoader;
typedef struct Pixbuf Pixbuf;
extern PixLoader *gdk_pixbuf_loader_new_with_type(const char *,void **);
extern int gdk_pixbuf_loader_write(PixLoader *,const unsigned char *,size_t,void **);
extern int gdk_pixbuf_loader_close(PixLoader *,void **);
extern Pixbuf *gdk_pixbuf_loader_get_pixbuf(PixLoader *);
extern int gdk_pixbuf_get_width(const Pixbuf *);
extern int gdk_pixbuf_get_height(const Pixbuf *);
extern int gdk_pixbuf_get_n_channels(const Pixbuf *);
extern int gdk_pixbuf_get_rowstride(const Pixbuf *);
extern unsigned char *gdk_pixbuf_get_pixels(const Pixbuf *);
extern void g_object_unref(void *);
extern void g_error_free(void *);

/* OpenH264 C decoder ABI prefix (the three unused slots are not called).
   Layout matches 2.6.0's public SDecodingParam and SBufferInfo. The worker
   is linked to the matching SONAME, and the integration test decodes real H264. */
typedef struct { unsigned size; int type; } VideoProperty;
typedef struct { char *reconstructed; unsigned cpu; unsigned char layer; int conceal; bool parse_only; VideoProperty video; } DecParams;
typedef struct {
    int ready;
    unsigned long long input_ts, output_ts;
    struct { int w,h,format,stride[2]; } picture;
    unsigned char *planes[3];
} DecInfo;
typedef struct DecoderMethods DecoderMethods;
typedef const DecoderMethods *Decoder;
struct DecoderMethods {
    long (*init)(Decoder *,const DecParams *);
    long (*close)(Decoder *);
    int (*unused_decode)(Decoder *,const unsigned char *,int,unsigned char **,int *,int *,int *);
    int (*decode)(Decoder *,const unsigned char *,int,unsigned char **,DecInfo *);
};
extern long WelsCreateDecoder(Decoder **);
extern void WelsDestroyDecoder(Decoder *);

/* Bound JPEG allocation before submitting the image to an external decoder. */
static bool jpeg_dimensions(const uint8_t *p,size_t n,unsigned w,unsigned h){
    if(n<4||p[0]!=255||p[1]!=216)return false;
    size_t i=2;
    while(i+3<n){
        if(p[i++]!=255)return false;
        while(i<n&&p[i]==255)i++;
        if(i>=n)return false;
        unsigned m=p[i++];
        if(m==0xda||m==0xd9)return false;
        if(m==0x01||(m>=0xd0&&m<=0xd7))continue;
        if(i+2>n)return false;
        size_t size=(size_t)p[i]*256+p[i+1];
        if(size<2||size>n-i)return false;
        if(m==0xc0||m==0xc1||m==0xc2){
            return size>=8&&p[i+2]==8&&((unsigned)p[i+3]*256+p[i+4])==h&&
                   ((unsigned)p[i+5]*256+p[i+6])==w&&(p[i+7]==1||p[i+7]==3);
        }
        i+=size;
    }
    return false;
}
static bool jpeg(MediaShared *s){
    bool png=s->codec==MEDIA_PNG;
    if(png){
        const uint8_t *p=s->packed;uint32_t w=0,h=0;
        if(s->size<24||memcmp(p,"\x89PNG\r\n\x1a\n",8)||memcmp(p+12,"IHDR",4))return false;
        for(unsigned j=16;j<20;j++)w=(w<<8)|p[j];
        for(unsigned j=20;j<24;j++)h=(h<<8)|p[j];
        if(w!=s->w||h!=s->h)return false;
    }else if(!jpeg_dimensions(s->packed,s->size,s->w,s->h))return false;
    void *error=NULL;
    PixLoader *l=gdk_pixbuf_loader_new_with_type(png?"png":"jpeg",&error);
    if(!l){if(error)g_error_free(error);return false;}
    bool ok=gdk_pixbuf_loader_write(l,s->packed,s->size,&error)!=0;
    if(error){g_error_free(error);error=NULL;}
    bool closed=gdk_pixbuf_loader_close(l,&error)!=0;
    if(error)g_error_free(error);
    Pixbuf *im=gdk_pixbuf_loader_get_pixbuf(l);
    if(ok&&closed&&im&&gdk_pixbuf_get_width(im)==(int)s->w&&gdk_pixbuf_get_height(im)==(int)s->h&&(gdk_pixbuf_get_n_channels(im)==3||gdk_pixbuf_get_n_channels(im)==4)){
        int stride=gdk_pixbuf_get_rowstride(im);
        unsigned char *data=gdk_pixbuf_get_pixels(im);
        int channels=gdk_pixbuf_get_n_channels(im);ok=data&&stride>=(int)s->w*channels;
        if(ok)for(unsigned y=0;y<s->h;y++){
            uint8_t *dst=s->rgb+(size_t)y*s->w*3,*src=data+(size_t)y*stride;
            if(channels==3)memcpy(dst,src,s->w*3);
            else for(unsigned x=0;x<s->w;x++)for(unsigned c=0;c<3;c++)dst[x*3+c]=(uint8_t)((unsigned)src[x*4+c]*src[x*4+3]/255u);
        }
    }else ok=false;
    g_object_unref(l);return ok;
}
static void destroy(Decoder **d){if(*d){(**d)->close(*d);WelsDestroyDecoder(*d);*d=NULL;}}
static inline uint8_t clp(int v){return v<0?0:v>255?255:(uint8_t)v;}
static int h264(MediaShared *s,Decoder **d){
    if(!*d){
        if(WelsCreateDecoder(d)||!*d)return -1;
        DecParams param={0};param.layer=255;param.video.size=sizeof param.video;param.video.type=0;
        if((**d)->init(*d,&param)){destroy(d);return -1;}
    }
    DecInfo info={0};unsigned char *planes[3]={0};
    int result=(**d)->decode(*d,s->packed,(int)s->size,planes,&info);
    if(result)return -1;
    if(!info.ready)return 0;
    int w=info.picture.w,h=info.picture.h,ys=info.picture.stride[0],cs=info.picture.stride[1];
    if(w!=(int)s->w||h!=(int)s->h||ys<w||cs<(w+1)/2||!planes[0]||!planes[1]||!planes[2])return -1;
    for(int y=0;y<h;y++){
        const uint8_t *yp=planes[0]+(size_t)y*ys,*u=planes[1]+(size_t)(y/2)*cs,*v=planes[2]+(size_t)(y/2)*cs;
        uint8_t *out=s->rgb+(size_t)y*w*3;
        for(int x=0;x<w;x++){
            /* BT.601 limited-range software conversion; screen color is approximate. */
            int a=298*((int)yp[x]-16),b=(int)u[x/2]-128,c=(int)v[x/2]-128;
            out[x*3]=clp((a+409*c+128)>>8);
            out[x*3+1]=clp((a-100*b-208*c+128)>>8);
            out[x*3+2]=clp((a+516*b+128)>>8);
        }
    }
    return 1;
}
int main(void){
    MediaShared *s=mmap(NULL,sizeof *s,PROT_READ|PROT_WRITE,MAP_SHARED,3,0);
    if(s==MAP_FAILED)return 2;
    close(3);
    struct rlimit memory={192u*1024u*1024u,192u*1024u*1024u},core={0,0};
    if(setrlimit(RLIMIT_AS,&memory)||setrlimit(RLIMIT_CORE,&core)||prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0))return 3;
    if(geteuid()==0&&(setgroups(0,NULL)||setgid(65534)||setuid(65534)))return 3;
    Decoder *d=NULL;char ch;
    while(recv(4,&ch,1,0)==1&&ch=='D'){
        s->status=-1;
        if(s->w&&s->w<=MEDIA_MAX_W&&s->h&&s->h<=MEDIA_MAX_H&&s->size&&s->size<=MEDIA_PACKED){
            if(s->codec==MEDIA_JPEG||s->codec==MEDIA_PNG){destroy(&d);s->status=jpeg(s)?1:-1;}
            else if(s->codec==MEDIA_H264)s->status=h264(s,&d);
        }
        if(send(4,"R",1,MSG_NOSIGNAL)!=1)break;
    }
    destroy(&d);munmap(s,sizeof *s);return 0;
}
