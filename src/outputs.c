/* Legacy DRM/KMS software scanout. No window system or libdrm dependency.
   At most two connectors on one card; framebuffer fallback in casting.c. */
#define _GNU_SOURCE
#include "outputs.h"
#include <fcntl.h>
#include <glob.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#define MAX_IDS 64
#define MAX_MODES 128
typedef struct {uint32_t id,type,type_id,possible,current; struct drm_mode_modeinfo mode;} Candidate;
static uint64_t ptr(const void *p){return (uint64_t)(uintptr_t)p;}
bool kms_is_internal(unsigned t){return t==DRM_MODE_CONNECTOR_LVDS||t==DRM_MODE_CONNECTOR_eDP||t==DRM_MODE_CONNECTOR_DSI||t==DRM_MODE_CONNECTOR_DPI||t==DRM_MODE_CONNECTOR_SPI;}
unsigned kms_mode_index(const struct drm_mode_modeinfo *m,unsigned n){
    unsigned best=n;uint64_t score=0;
    for(unsigned i=0;i<n;i++){
        if(!m[i].hdisplay||!m[i].vdisplay||m[i].hdisplay>1920||m[i].vdisplay>1200||(m[i].flags&DRM_MODE_FLAG_INTERLACE))continue;
        uint64_t rank=(uint64_t)m[i].hdisplay*m[i].vdisplay*100+m[i].vrefresh;
        if(m[i].type&DRM_MODE_TYPE_PREFERRED)rank+=1000000000ULL;
        if(best==n||rank>score){score=rank;best=i;}
    }
    return best;
}
static const char *name(unsigned t){
    switch(t){case DRM_MODE_CONNECTOR_LVDS:return "LVDS";case DRM_MODE_CONNECTOR_eDP:return "eDP";case DRM_MODE_CONNECTOR_DSI:return "DSI";case DRM_MODE_CONNECTOR_VGA:return "VGA";case DRM_MODE_CONNECTOR_HDMIA:case DRM_MODE_CONNECTOR_HDMIB:return "HDMI";case DRM_MODE_CONNECTOR_DisplayPort:return "DP";case DRM_MODE_CONNECTOR_DVID:case DRM_MODE_CONNECTOR_DVII:return "DVI";case DRM_MODE_CONNECTOR_VIRTUAL:return "Virtual";default:return "Display";}
}
void kms_init(KmsSet *s){memset(s,0,sizeof *s);s->fd=-1;}
static bool modeset(int fd,KmsOutput *o){
    uint32_t conn=o->connector;
    struct drm_mode_crtc c={.set_connectors_ptr=ptr(&conn),.count_connectors=1,.crtc_id=o->crtc,.fb_id=o->fb,.mode_valid=1,.mode=o->mode};
    return ioctl(fd,DRM_IOCTL_MODE_SETCRTC,&c)==0;
}
static void destroy(int fd,KmsOutput *o){
    if(o->pixels){munmap(o->pixels,o->size);o->pixels=NULL;}
    if(o->fb)ioctl(fd,DRM_IOCTL_MODE_RMFB,&o->fb);
    if(o->handle){struct drm_mode_destroy_dumb d={.handle=o->handle};ioctl(fd,DRM_IOCTL_MODE_DESTROY_DUMB,&d);}
    memset(o,0,sizeof *o);
}
void kms_close(KmsSet *s){
    if(s->fd>=0){for(unsigned i=0;i<s->count;i++)destroy(s->fd,&s->out[i]);close(s->fd);}
    kms_init(s);
}
static bool create(int fd,KmsOutput *o,Candidate *c,uint32_t crtc){
    o->connector=c->id;o->crtc=crtc;o->mode=c->mode;o->width=c->mode.hdisplay;o->height=c->mode.vdisplay;o->internal=kms_is_internal(c->type);
    snprintf(o->name,sizeof o->name,"%s-%u",name(c->type),c->type_id);
    struct drm_mode_create_dumb d={.width=o->width,.height=o->height,.bpp=32};
    if(ioctl(fd,DRM_IOCTL_MODE_CREATE_DUMB,&d)<0)return false;
    o->handle=d.handle;o->pitch=d.pitch;o->size=(size_t)d.size;
    if(!d.size||d.size>32u*1024u*1024u||d.pitch<o->width*4||(uint64_t)d.pitch*o->height>d.size)goto fail;
    struct drm_mode_fb_cmd fb={.width=o->width,.height=o->height,.pitch=d.pitch,.bpp=32,.depth=24,.handle=d.handle};
    if(ioctl(fd,DRM_IOCTL_MODE_ADDFB,&fb)<0)goto fail;
    o->fb=fb.fb_id;
    struct drm_mode_map_dumb map={.handle=d.handle};
    if(ioctl(fd,DRM_IOCTL_MODE_MAP_DUMB,&map)<0)goto fail;
    void *p=mmap(NULL,o->size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,(off_t)map.offset);if(p==MAP_FAILED)goto fail;
    o->pixels=p;memset(o->pixels,0,o->size);
    if(!modeset(fd,o))goto fail;
    fprintf(stderr,"Casting OS: KMS %s %ux%u %s\n",o->name,o->width,o->height,o->internal?"internal":"external");
    return true;
fail:destroy(fd,o);return false;
}
static bool get_candidate(int fd,uint32_t id,const uint32_t *crtcs,unsigned n,Candidate *dest){
    struct drm_mode_get_connector c={.connector_id=id};
    if(ioctl(fd,DRM_IOCTL_MODE_GETCONNECTOR,&c)<0||c.connection!=1||!c.count_modes||c.count_modes>MAX_MODES||c.count_encoders>MAX_IDS||c.count_props>MAX_IDS)return false;
    struct drm_mode_modeinfo modes[MAX_MODES];uint32_t encoders[MAX_IDS],props[MAX_IDS];uint64_t values[MAX_IDS];
    unsigned old_modes=c.count_modes,old_enc=c.count_encoders,old_props=c.count_props;
    c.modes_ptr=ptr(modes);c.encoders_ptr=ptr(encoders);c.props_ptr=ptr(props);c.prop_values_ptr=ptr(values);
    if(ioctl(fd,DRM_IOCTL_MODE_GETCONNECTOR,&c)<0||c.connection!=1||c.count_modes>old_modes||c.count_encoders>old_enc||c.count_props>old_props)return false;
    unsigned mode=kms_mode_index(modes,c.count_modes);if(mode==c.count_modes)return false;
    *dest=(Candidate){.id=id,.type=c.connector_type,.type_id=c.connector_type_id,.mode=modes[mode]};
    for(unsigned j=0;j<c.count_encoders;j++){
        struct drm_mode_get_encoder e={.encoder_id=encoders[j]};
        if(ioctl(fd,DRM_IOCTL_MODE_GETENCODER,&e)<0)continue;
        dest->possible|=e.possible_crtcs;
        if(e.encoder_id==c.encoder_id)for(unsigned k=0;k<n;k++)if(crtcs[k]==e.crtc_id)dest->current=1u<<k;
    }
    return dest->possible!=0;
}
static unsigned candidates(int fd,Candidate *c,uint32_t *crtcs,unsigned *ncrtc){
    struct drm_mode_card_res r={0};uint32_t conn[MAX_IDS],enc[MAX_IDS],fbs[MAX_IDS];
    if(ioctl(fd,DRM_IOCTL_MODE_GETRESOURCES,&r)<0||!r.count_crtcs||r.count_crtcs>32||r.count_connectors>MAX_IDS||r.count_encoders>MAX_IDS||r.count_fbs>MAX_IDS)return 0;
    unsigned nc=r.count_connectors,nr=r.count_crtcs,ne=r.count_encoders,nf=r.count_fbs;
    r.crtc_id_ptr=ptr(crtcs);r.connector_id_ptr=ptr(conn);r.encoder_id_ptr=ptr(enc);r.fb_id_ptr=ptr(fbs);
    if(ioctl(fd,DRM_IOCTL_MODE_GETRESOURCES,&r)<0||r.count_crtcs>nr||r.count_connectors>nc||r.count_encoders>ne||r.count_fbs>nf)return 0;
    *ncrtc=r.count_crtcs;unsigned out=0;
    for(unsigned i=0;i<r.count_connectors;i++)if(get_candidate(fd,conn[i],crtcs,*ncrtc,&c[out]))out++;
    return out;
}
bool kms_open(KmsSet *s){
    kms_init(s);glob_t g={0};if(glob("/dev/dri/card[0-9]*",0,NULL,&g)!=0){globfree(&g);return false;}
    for(size_t k=0;k<g.gl_pathc;k++){
        int fd=open(g.gl_pathv[k],O_RDWR|O_CLOEXEC);if(fd<0)continue;
        if(ioctl(fd,DRM_IOCTL_SET_MASTER,0)<0){close(fd);continue;}
        Candidate c[MAX_IDS];uint32_t crtcs[32];unsigned nr=0,n=candidates(fd,c,crtcs,&nr);
        if(!n){close(fd);continue;}
        /* First choose external. Secondary prefers internal. Preserve currently
           assigned CRTCs when possible so a laptop panel remains active. */
        unsigned primary=0;for(unsigned j=0;j<n;j++)if(!kms_is_internal(c[j].type)){primary=j;break;}
        unsigned secondary=n;
        for(unsigned j=0;j<n;j++)if(j!=primary&&kms_is_internal(c[j].type)){secondary=j;break;}
        if(secondary==n)for(unsigned j=0;j<n;j++)if(j!=primary){secondary=j;break;}
        unsigned order[2]={primary,secondary},used=0;
        for(unsigned i=0;i<2&&order[i]<n;i++){
            Candidate *a=&c[order[i]];uint32_t avail=a->possible&~used;
            if(!avail)continue;
            /* If another connected output can use only one CRTC, reserve it. */
            uint32_t pref=a->current&avail;
            if(i==0&&secondary<n){uint32_t other=c[secondary].possible;if((other&(other-1))==0&&(avail&~other)){avail&=~other;pref&=avail;}}
            for(unsigned pass=0;pass<2;pass++){
                uint32_t mask=pass==0?pref:avail;
                for(unsigned j=0;j<nr;j++)if(mask&(1u<<j)&&create(fd,&s->out[s->count],a,crtcs[j])){used|=1u<<j;s->count++;goto next;}
            }
next:;
        }
        if(s->count){s->fd=fd;globfree(&g);return true;}
        close(fd);
    }
    globfree(&g);return false;
}
bool kms_reapply(KmsSet *s){
    if(s->fd<0)return false;
    bool ok=true;for(unsigned i=0;i<s->count;i++)if(!modeset(s->fd,&s->out[i]))ok=false;return ok;
}
void kms_flush(KmsSet *s,unsigned index){
    if(s->fd<0||index>=s->count)return;
    struct drm_mode_fb_dirty_cmd d={.fb_id=s->out[index].fb};ioctl(s->fd,DRM_IOCTL_MODE_DIRTYFB,&d);
}
uint64_t kms_signature(void){
    uint64_t hash=1469598103934665603ULL;glob_t g={0};
    if(glob("/sys/class/drm/card*-*/status",0,NULL,&g)==0)for(size_t i=0;i<g.gl_pathc;i++){
        const char *path=g.gl_pathv[i];for(const unsigned char *p=(const unsigned char*)path;*p;p++)hash=(hash^*p)*1099511628211ULL;
        FILE *f=fopen(path,"r");if(f){char buf[32];while(fgets(buf,sizeof buf,f))for(unsigned char *p=(unsigned char*)buf;*p;p++)hash=(hash^*p)*1099511628211ULL;fclose(f);}
    }globfree(&g);return hash;
}
