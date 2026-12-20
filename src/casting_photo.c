/* Isolated still-image decoder and wallpaper cropper. Input is an already
   opened regular file on stdin. Output is bounded RGB or a JPEG. */
#define _GNU_SOURCE
#include <errno.h>
#include <grp.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/prctl.h>
typedef void Pix;
extern Pix *gdk_pixbuf_loader_new_with_type(const char *,void **);
extern int gdk_pixbuf_loader_write(Pix *,const unsigned char *,size_t,void **);
extern int gdk_pixbuf_loader_close(Pix *,void **);
extern Pix *gdk_pixbuf_loader_get_pixbuf(Pix *);
extern int gdk_pixbuf_get_width(const Pix *);
extern int gdk_pixbuf_get_height(const Pix *);
extern int gdk_pixbuf_get_n_channels(const Pix *);
extern int gdk_pixbuf_get_rowstride(const Pix *);
extern unsigned char *gdk_pixbuf_get_pixels(const Pix *);
extern Pix *gdk_pixbuf_new_from_data(const unsigned char *,int,int,int,int,int,int,void *,void *);
extern Pix *gdk_pixbuf_new_subpixbuf(Pix *,int,int,int,int);
extern Pix *gdk_pixbuf_scale_simple(const Pix *,int,int,int);
extern int gdk_pixbuf_save_to_buffer(Pix *,char **,size_t *,const char *,void **,...);
extern void g_object_unref(void *);
extern void g_error_free(void *);
extern void g_free(void *);
extern int WebPGetInfo(const uint8_t *,size_t,int *,int *);
extern uint8_t *WebPDecodeRGBA(const uint8_t *,size_t,int *,int *);
extern void WebPFree(void *);
static bool allowed(unsigned w,unsigned h){return w&&h&&w<=8192&&h<=8192&&(uint64_t)w*h<=32000000;}
static bool output(const void *b,size_t n){const uint8_t *p=b;while(n){ssize_t z=write(1,p,n);if(z<0&&errno==EINTR)continue;if(z<=0)return false;p+=z;n-=(size_t)z;}return true;}
static void webp_free(unsigned char *p,void *unused){(void)unused;WebPFree(p);}
int main(int argc,char **argv){
    bool crop=argc==4&&!strcmp(argv[1],"crop");
    if(!(crop||(argc==2&&!strcmp(argv[1],"view"))))return 2;
    unsigned tw=crop?(unsigned)strtoul(argv[2],NULL,10):1280,th=crop?(unsigned)strtoul(argv[3],NULL,10):1024;
    if(!allowed(tw,th)||tw>4096||th>4096)return 2;
    struct stat st;if(fstat(0,&st)||!S_ISREG(st.st_mode)||st.st_size<12||st.st_size>16*1024*1024)return 2;
    struct rlimit mem={256u*1024u*1024u,256u*1024u*1024u},core={0,0};
    if(setrlimit(RLIMIT_AS,&mem)||setrlimit(RLIMIT_CORE,&core)||prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0))return 2;
    if(geteuid()==0&&(setgroups(0,NULL)||setgid(65534)||setuid(65534)))return 2;
    size_t size=(size_t)st.st_size;uint8_t *data=malloc(size);if(!data)return 2;
    size_t n=0;while(n<size){ssize_t r=read(0,data+n,size-n);if(r<0&&errno==EINTR)continue;if(r<=0){free(data);return 2;}n+=(size_t)r;}
    Pix *image=NULL,*loader=NULL,*sub=NULL,*scaled=NULL;void *error=NULL;
    if(!memcmp(data,"RIFF",4)&&!memcmp(data+8,"WEBP",4)){
        int w=0,h=0;if(WebPGetInfo(data,size,&w,&h)&&allowed(w,h)){uint8_t *pixels=WebPDecodeRGBA(data,size,&w,&h);if(pixels){image=gdk_pixbuf_new_from_data(pixels,0,1,8,w,h,w*4,webp_free,NULL);if(!image)WebPFree(pixels);}}
    }else{
        const char *type=data[0]==255&&data[1]==216?"jpeg":!memcmp(data,"\x89PNG\r\n\x1a\n",8)?"png":!memcmp(data,"BM",2)?"bmp":!memcmp(data,"GIF87a",6)||!memcmp(data,"GIF89a",6)?"gif":NULL;
        if(type)loader=gdk_pixbuf_loader_new_with_type(type,&error);
        if(loader&&gdk_pixbuf_loader_write(loader,data,size,&error)&&gdk_pixbuf_loader_close(loader,&error))image=gdk_pixbuf_loader_get_pixbuf(loader);
        if(error){g_error_free(error);error=NULL;}
    }
    free(data);bool ok=false;
    if(!image)goto done;
    unsigned w=(unsigned)gdk_pixbuf_get_width(image),h=(unsigned)gdk_pixbuf_get_height(image);if(!allowed(w,h))goto done;
    if(crop){
        unsigned cw=w,ch=h;
        if((uint64_t)w*th>(uint64_t)h*tw)cw=(unsigned)((uint64_t)h*tw/th);else ch=(unsigned)((uint64_t)w*th/tw);
        if(!cw||!ch)goto done;
        sub=gdk_pixbuf_new_subpixbuf(image,(int)(w-cw)/2,(int)(h-ch)/2,(int)cw,(int)ch);if(!sub)goto done;
        scaled=gdk_pixbuf_scale_simple(sub,tw,th,2);if(!scaled)goto done;
        char *out=NULL;size_t len=0;ok=gdk_pixbuf_save_to_buffer(scaled,&out,&len,"jpeg",&error,"quality","88",NULL)&&len<=16*1024*1024&&output(out,len);
        if(out)g_free(out);
        if(error)g_error_free(error);
    }else{
        if(w>tw){h=(unsigned)((uint64_t)h*tw/w);w=tw;}if(h>th){w=(unsigned)((uint64_t)w*th/h);h=th;}
        if(!w||!h)goto done;
        scaled=gdk_pixbuf_scale_simple(image,w,h,2);if(!scaled)goto done;
        int channels=gdk_pixbuf_get_n_channels(scaled),stride=gdk_pixbuf_get_rowstride(scaled);uint8_t *pixels=gdk_pixbuf_get_pixels(scaled);
        if((channels!=3&&channels!=4)||!pixels||stride<(int)w*channels)goto done;
        uint32_t header[2]={w,h};ok=output(header,sizeof header);uint8_t row[1280*3];
        for(unsigned y=0;ok&&y<h;y++){const uint8_t *p=pixels+(size_t)y*stride;if(channels==3)ok=output(p,w*3);else{for(unsigned x=0;x<w;x++)for(unsigned c=0;c<3;c++)row[x*3+c]=(uint8_t)((unsigned)p[x*4+c]*p[x*4+3]/255);ok=output(row,w*3);}}
    }
done:
    if(scaled)g_object_unref(scaled);
    if(sub)g_object_unref(sub);
    if(loader)g_object_unref(loader);else if(image)g_object_unref(image);
    return ok?0:1;
}
