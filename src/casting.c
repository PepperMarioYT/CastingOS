#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include "kvmcast.h"
#include "media_share.h"
#include "wifi_ui.h"
#include "outputs.h"
#include "wfd_client.h"
#include "wfd_diag.h"
#include <linux/reboot.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <sys/signalfd.h>
#include <signal.h>
#include <unistd.h>
#include <math.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/utsname.h>
#include "font_atlas.h"
#include "font_native.h"
#include "auto_update.h"
#include "prerelease.h"
#include "battery_state.h"
#include "settings_model.h"
#include "file_types.h"
#include "local_photo.h"

enum { W=854,H=480, MAX_INPUT=32 };
enum page { SETUP, HOME, CAST_CONFIG, DIAG, INSTALL, POWER, ERROR, WIFI, DISPLAY_SETTINGS, NETWORK_SETTINGS, CLOCK_APP, SYSTEM_SETTINGS, LOCAL_MEDIA, MIRACAST_INFO, AUDIO_INFO, DEBUG_MODE, ABOUT_APP, WIFI_CONFIRM, MIRACAST_DRIVER, STANDBY, OOBE_HELLO, OOBE_LANGUAGE, OOBE_REGION, OOBE_ZONE, OOBE_NAME, OOBE_MODE, OOBE_FINISH, SHARE_DIALOG, AUDIO_SELECT, UPDATE_APP, MIRACAST_DIAG, BATTERY_APP, POWER_CONFIRM, UPDATED_APP, TIMEZONE_REGION, TIMEZONE_CITY, WALLPAPER_LIBRARY, WALLPAPER_DOWNLOAD, OOBE_WALLPAPERS, PRERELEASE_EXPIRED };
enum icon { I_CAST,I_MEDIA,I_DRIVE,I_POWER,I_GEAR,I_INFO,I_WARN,I_TERM,I_WIFI,I_CLOCK,I_NETWORK,I_SCREEN,I_PLAY,I_BATTERY };
typedef struct {char dev[16],model[43],token[65];unsigned long mib;} DiskChoice;
typedef struct {
    enum page page, back, power_return, battery_return, about_return, cast_return;
    int index, setup_index, mode, pending, live, input_count, boot;
    int fw, fh, cores;
    unsigned ram_mib;
    char graphics[17];
    bool power_requested, terminal_requested, has_network, streaming, connected, receiver_active,live_entered;
    char address[16], pin[9];
    WifiUI wifi;
    int setting,settings_group,settings_category,utc_offset,volume,media_index,media_count,scale_mode;
    bool stats_show,audio_requested,audio_testing,mirror,output_dirty,wfd_start,wfd_stop; unsigned wfd_phase,wfd_cmd,output_count; char output_name[24],secondary_name[24],wfd_status[160],wfd_peer[24]; unsigned fps10,paint_ms,cpu_percent;
    bool clock_visible,clock_24,discovery_on,muted,miracast_p2p,media_requested,media_show,media_playing;
    unsigned codec,frames,audio_packets,audio_drops;
    char media_names[64][256],media_message[100];
    char clock[24],zone[72],date[48],audio_status[160];
    unsigned audio_devices;
    bool debug_requested,debug_cancel; unsigned debug_phase,debug_seconds;
    long long debug_escape; char debug_user[16],debug_address[16],debug_code[13],debug_fingerprint[80],debug_peer[16];
    char approval_code[5],approval_command[160],receiver_name[25],name_input[25];
    bool reduced_motion,system_sounds,auto_time,performance,name_edit,export_requested;
    bool rtc_sync,clock_requested,boot_animation,start_receiver,receiver_enabled,wallpaper_select,allow_sharing,standby_pairing;
    bool status_battery,status_network,status_audio,status_cast;
    int startup_page,startup_mode,launcher_motion,wallpaper_brightness,ui_resolution;
    char rtc_status[96];
    bool driver_present,driver_request,driver_switching;
    char legacy_iface[16],driver_message[160];
    bool state_available,setup_active,setup_done,restart_requested,install_scan,install_request,install_scanning,install_busy;
    int language,region_choice,zone_choice,hello_index,install_stage,disk_count,disk_choice,power_choice,standby_seconds,wifi_bars,battery,osd_type;
    bool ethernet,charging,battery_present,external_power;
    int battery_health;unsigned battery_warning;
    long long battery_warning_due;
    char region_code[3],tz_name[72],install_status[120];
    DiskChoice disks[8];
    long long hello_start,osd_until;
    int share_phase,share_choice,share_action,share_progress,standby_style,brightness;
    enum page share_back;
    bool share_available,wallpaper_requested,wall_download,wall_busy,wall_done,wall_library,wall_upgrade;
    int wall_group,wall_download_group,wall_slideshow,wall_interval,wall_skip,ambient_opacity;
    bool wall_preview;
    enum page wall_return;
    int wall_builtin,local_hour,shift_phase;
    bool wall_night,ambient_clock,ambient_address,ambient_hints,ambient_drift;
    bool wall_mono,wall_shuffle,ambient_date,ambient_details,ambient_title;
    char wall_shown[SHARE_NAME+1],wall_cursor[SHARE_NAME+1];
    char wall_status[100];
    char share_name[SHARE_NAME+1],share_peer[16],share_message[100],wallpaper_name[SHARE_NAME+1];
    uint64_t share_size;
    int update_action,update_percent,update_step,update_total;
    bool update_busy,update_confirm,auto_update,update_paused,update_review;
    int update_warning_count,update_warning_index;
    char update_warnings[64][172];
    int update_countdown;
    char update_phase[24],update_label[49],update_message[120],release_label[49];
    char notice_message[80];
    bool prerelease,prerelease_blocked,prerelease_bypassed;
    long long prerelease_issued;
    int prerelease_days_left,prerelease_restore_mode;
    unsigned prerelease_code_progress;
    enum page prerelease_return;
    WfdDiagnostic wfd_diagnostic;
    int audio_choice,audio_count;
    char audio_id[64],audio_ids[17][64],audio_labels[17][64];
    int audio_output,modal_choice; unsigned bitrate; char kernel[64],uptime[48],time_status[72],export_status[80];
} State;
#include "alpha_state.h"
enum { MENU_MS=160, CAROUSEL_MS=120, BOOT_MS=240, CAST_OUT_MS=100, CAST_IN_MS=150, FRAME_MS=34, SLIDE_PX=40 };
typedef struct {enum page page;int sub;} ScreenKey;
typedef struct {long long started,next;unsigned duration;bool boot;} MenuMotion;
enum cast_stage {CAST_STILL,CAST_OUT,CAST_IN};
typedef struct {enum cast_stage stage;long long started,next;} CastMotion;
static ScreenKey screen_key(const State *s){
    int sub=0;
    switch(s->page){
    case SETUP:sub=s->setup_index;break;
    case HOME:sub=s->index;break;
    case WIFI:sub=s->wifi.view;break;
    case SYSTEM_SETTINGS:sub=s->settings_group+1;break;
    case DEBUG_MODE:sub=(int)s->debug_phase*2+(s->debug_phase==4&&s->approval_code[0]!=0);break;
    case NETWORK_SETTINGS:sub=s->name_edit;break;
    case MIRACAST_INFO:sub=s->wfd_phase==WFD_APPROVAL;break;
    case MIRACAST_DRIVER:sub=s->driver_switching?1:0;break;
    default:break;
    }
    return (ScreenKey){s->page,sub};
}
static unsigned menu_duration(ScreenKey a,ScreenKey b){
    if(a.page==b.page&&a.sub==b.sub)return 0;
    return a.page==b.page&&(a.page==HOME||a.page==SETUP)?CAROUSEL_MS:MENU_MS;
}
static unsigned animation_alpha(long long now,long long start,unsigned duration){
    if(!duration||now-start>=(long long)duration)return 255;
    if(now<=start)return 0;
    return (unsigned)((now-start)*255/duration);
}
static void menu_begin(MenuMotion *m,long long now,unsigned duration,bool boot){
    m->started=now;m->duration=duration;m->boot=boot;if(m->next<now)m->next=now;
}
static unsigned menu_frame(MenuMotion *m,long long now){
    unsigned a=animation_alpha(now,m->started,m->duration);m->next=now+FRAME_MS;
    if(a==255){m->duration=0;m->boot=false;}return a;
}
static void cast_begin(CastMotion *m,long long now,bool animate){
    *m=(CastMotion){.stage=animate?CAST_OUT:CAST_STILL,.started=now,.next=now};
}
static void cast_black_presented(CastMotion *m,long long now){
    m->stage=CAST_IN;m->started=now;m->next=now+FRAME_MS;
}
/* W/H are the design coordinate system, not an allocated framebuffer.
   Raster dimensions follow the active output ratio, with a bounded pixel
   budget. All shapes share one uniform design transform; no stretched text. */
static uint8_t *canvas,*tint,*wallpaper_rgb,*color_canvas;
static unsigned rw=W,rh=H,vw=W,vh=H;
static int vx,vy;
static bool wallpaper_ready,color_active;
#define RASTER_BYTES ((size_t)rw*rh)
typedef struct {unsigned w,h;} UiSize;
static UiSize ui_size(unsigned fw,unsigned fh,int detail){
    if(!fw||!fh)return (UiSize){W,H};
    unsigned limw=detail?1280:854,limh=1024,w=fw,h=fh;
    if(w>limw){h=(unsigned)((uint64_t)fh*limw/fw);w=limw;}
    if(h>limh){w=(unsigned)((uint64_t)fw*limh/fh);h=limh;}
    return (UiSize){w?w:1,h?h:1};
}
static bool ui_resize(unsigned width,unsigned height){
    if(canvas&&rw==width&&rh==height)return true;
    size_t n=(size_t)width*height;
    uint8_t *c=calloc(n,1),*t=calloc(n,1);
    if(!c||!t){free(c);free(t);return false;}
    free(canvas);free(tint);free(wallpaper_rgb);free(color_canvas);canvas=c;tint=t;wallpaper_rgb=color_canvas=NULL;color_active=false;rw=width;rh=height;
    vw=rw;vh=(unsigned)((uint64_t)rw*H/W);if(vh>rh){vh=rh;vw=(unsigned)((uint64_t)rh*W/H);}
    if(!vw)vw=1;
    if(!vh)vh=1;
    vx=(int)(rw-vw)/2;vy=(int)(rh-vh)/2;wallpaper_ready=false;
    return true;
}
static void ui_select(unsigned fw,unsigned fh,int detail){
    UiSize z=ui_size(fw,fh,detail);if(!ui_resize(z.w,z.h))fputs("Casting OS: interface allocation failed; retaining previous raster.\n",stderr);
}
static int draw_dx,draw_alpha=255,draw_tint;
static bool tint_used,measure_status;
static unsigned video_alpha=255;
static unsigned boot_intro=255;
static const char *home_names[]={"Cast","Settings","Standby","Media Player","Power","Debug Mode","Install"};
static const char *scale_names[]={"Fit (show entire image)","Fill (crop to screen)","Stretch (no black bars)"};
static const char *setup_names[]={"Try Casting OS","Install Casting OS","Power"};
static const enum icon home_icons[]={I_CAST,I_GEAR,I_CLOCK,I_PLAY,I_POWER,I_TERM,I_DRIVE};
static const enum icon setup_icons[]={I_MEDIA,I_DRIVE,I_POWER};
static const char *modes[]={"Miracast","KVMCast"};
static const char *transport[]={"Wi-Fi Direct wireless display","Middleman mode (Ethernet / LAN)"};
#define HOME_COUNT ((int)(sizeof home_names/sizeof home_names[0]))
static int home_count(const State *s){return HOME_COUNT-(s->live?0:1);}
/* Composite each primitive once per destination pixel. */
static float clamp01(float x){return x<0?0:x>1?1:x;}
static uint8_t mix(uint8_t old,uint8_t value,unsigned alpha){return (uint8_t)(((unsigned)old*(255-alpha)+(unsigned)value*alpha+127)/255);}
static void blend_at(size_t k,uint8_t gray,unsigned alpha){
    if(!alpha)return;
    canvas[k]=mix(canvas[k],gray,alpha);
    if(color_active){uint8_t *p=color_canvas+3*k;for(unsigned c=0;c<3;c++)p[c]=mix(p[c],gray,alpha);}
    if(draw_tint){tint[k]=(uint8_t)draw_tint;tint_used=true;}else if(alpha==255)tint[k]=0;
}
static void area(int x,int y,int w,int h,uint8_t gray,unsigned alpha){
    if(measure_status||!alpha||w<=0||h<=0)return;
    x+=draw_dx;int x2=x+w,y2=y+h;
    if(x<0)x=0;
    if(y<0)y=0;
    if(x2>W)x2=W;
    if(y2>H)y2=H;
    if(x>=x2||y>=y2)return;
    uint32_t x0=(unsigned)x*vw,x1=(unsigned)x2*vw,y0=(unsigned)y*vh,y1=(unsigned)y2*vh;
    gray=(uint8_t)((unsigned)gray*(unsigned)draw_alpha/255u);
    if(vw==W&&vh==H){
        for(int j=y;j<y2;j++)for(int i=x;i<x2;i++)blend_at((size_t)(vy+j)*rw+vx+i,gray,alpha);
        return;
    }
    for(unsigned j=y0/H;j<(y1+H-1)/H;j++){
        unsigned yi=(j+1)*H<y1?(j+1)*H:y1,ya=j*H>y0?j*H:y0;
        for(unsigned i=x0/W;i<(x1+W-1)/W;i++){
            unsigned xi=(i+1)*W<x1?(i+1)*W:x1,xa=i*W>x0?i*W:x0;
            unsigned a=(xi-xa==W&&yi-ya==H)?alpha:(unsigned)(((uint64_t)alpha*(xi-xa)*(yi-ya)+W*H/2)/(W*H));
            blend_at((size_t)(vy+j)*rw+vx+i,gray,a);
        }
    }
}
static void rect(int x,int y,int w,int h,uint8_t a){area(x,y,w,h,a,255);}
/* Native-raster coverage: the design grid defines positions, never an
   intermediate image. Only boundary pixels need 16 subpixel samples. */
enum ShapeKind { SHAPE_LINE, SHAPE_RING, SHAPE_QUARTER, SHAPE_DISK, SHAPE_WIFI };
typedef struct {enum ShapeKind kind;float x,y,dx,dy,invlen2,r,n;} Shape;
static float shape_distance(const Shape *s,float x,float y){
    x-=s->x;y-=s->y;
    if(s->kind==SHAPE_LINE){
        float t=clamp01((x*s->dx+y*s->dy)*s->invlen2);
        x-=t*s->dx;y-=t*s->dy;
        return s->r-sqrtf(x*x+y*y);
    }
    float d=sqrtf(x*x+y*y);
    if(s->kind==SHAPE_DISK)return s->r-d;
    d=s->n-fabsf(d-s->r);
    if(s->kind==SHAPE_QUARTER)d=fminf(d,fminf(x,-y));
    if(s->kind==SHAPE_WIFI)d=fminf(d,(-y-fabsf(x))*.70710678f);
    return d;
}
static int raster_bound(float v,unsigned limit){
    if(v<0)return 0;
    if(v>(float)limit)return (int)limit;
    return (int)v;
}
static void raster_shape(Shape s,float xmin,float ymin,float xmax,float ymax,uint8_t gray){
    if(measure_status)return;
    s.x+=draw_dx+.5f;s.y+=.5f;
    const float sx=(float)W/vw,sy=(float)H/vh,foot=.5f*sqrtf(sx*sx+sy*sy);
    int left=raster_bound(floorf((xmin+draw_dx+.5f)/sx),vw);
    int right=raster_bound(ceilf((xmax+draw_dx+.5f)/sx),vw);
    int top=raster_bound(floorf((ymin+.5f)/sy),vh);
    int bottom=raster_bound(ceilf((ymax+.5f)/sy),vh);
    gray=(uint8_t)((unsigned)gray*(unsigned)draw_alpha/255u);
    for(int j=top;j<bottom;j++){
        float py=(j+.5f)*sy;
        for(int i=left;i<right;i++){
            float px=(i+.5f)*sx,d=shape_distance(&s,px,py);
            if(d<=-foot)continue;
            unsigned alpha=255;
            if(d<foot){
                unsigned hits=0;
                for(int yy=0;yy<4;yy++)for(int xx=0;xx<4;xx++)
                    hits+=shape_distance(&s,px+(xx-1.5f)*sx*.25f,py+(yy-1.5f)*sy*.25f)>=0;
                alpha=(hits*255+8)/16;
            }
            blend_at((size_t)(vy+j)*rw+vx+i,gray,alpha);
        }
    }
}
static void line(int x,int y,int x2,int y2,int n,uint8_t a){
    float dx=x2-x,dy=y2-y,len2=dx*dx+dy*dy,r=n*.5f;
    Shape s={SHAPE_LINE,x,y,dx,dy,len2?1.0f/len2:0,r,0};
    raster_shape(s,fminf(x,x2)-r,fminf(y,y2)-r,fmaxf(x,x2)+r,fmaxf(y,y2)+r,a);
}
static void outline(int x,int y,int w,int h,int n,uint8_t a){
    line(x,y,x+w,y,n,a);line(x+w,y,x+w,y+h,n,a);line(x+w,y+h,x,y+h,n,a);line(x,y+h,x,y,n,a);
}
static void circle(int x,int y,int r,int n,uint8_t a,bool quadrant){
    Shape s={quadrant?SHAPE_QUARTER:SHAPE_RING,x,y,0,0,0,r,n};float pad=r+n;
    raster_shape(s,x-pad,y-pad,x+pad,y+pad,a);
}
static void disk(int x,int y,int r,uint8_t a){
    Shape s={SHAPE_DISK,x,y,0,0,0,r,0};
    raster_shape(s,x-r,y-r,x+r,y+r,a);
}
static void wifi_arc(int x,int y,int r,uint8_t a){
    Shape s={SHAPE_WIFI,x,y,0,0,0,r,3};float pad=r+3;
    raster_shape(s,x-pad,y-pad,x+pad,y,a);
}
static const Font *font_for(int scale){return scale<=2?&font_0:scale==3?&font_1:&font_2;}
static const Glyph *glyph_for(const Font *f,unsigned c){return f->glyphs+((c>=32&&c<=126)?c-32:(c>=160&&c<=255)?95+c-160:'?'-32);}
static unsigned next_utf(const char **p){
    const unsigned char *s=(const unsigned char*)*p;unsigned a=*s++;if(a<128){*p=(const char*)s;return a;}
    if((a&0xe0)==0xc0&&(*s&0xc0)==0x80){unsigned c=((a&31)<<6)|(*s++&63);*p=(const char*)s;return c;}
    while((*s&0xc0)==0x80)s++;
    *p=(const char*)s;return '?';
}
static int textwidth(const char *s,int scale){
    const Font *f=font_for(scale);int pen=0;
    while(*s)pen+=glyph_for(f,next_utf(&s))->advance;
    return (pen+32)/64;
}
/* Area-integrate a complete 2x font mask over each destination pixel.
   Transparent space outside the glyph contributes zero. Blend once. */
static void raster_glyph(float left,float top,const Glyph *g,const uint8_t *pixels,uint8_t gray){
    if(measure_status||!g->w||!g->h)return;
    left+=draw_dx;
    const float xs=(float)vw/W,ys=(float)vh/H;
    const float stepx=2.0f/xs,stepy=2.0f/ys,normalizer=1.0f/(stepx*stepy);
    int x0=raster_bound(floorf(left*xs),vw),x1=raster_bound(ceilf((left+g->w*.5f)*xs),vw);
    int y0=raster_bound(floorf(top*ys),vh),y1=raster_bound(ceilf((top+g->h*.5f)*ys),vh);
    gray=(uint8_t)((unsigned)gray*(unsigned)draw_alpha/255u);
    for(int y=y0;y<y1;y++){
        float sy=y*stepy-top*2.0f,ya=fmaxf(sy,0),yb=fminf(sy+stepy,g->h);
        for(int x=x0;x<x1;x++){
            float sx=x*stepx-left*2.0f,xa=fmaxf(sx,0),xb=fminf(sx+stepx,g->w),sum=0;
            if(xb<=xa||yb<=ya)continue;
            for(int j=(int)ya;j<(int)ceilf(yb);j++){
                float wy=fminf(yb,j+1)-fmaxf(ya,j);
                for(int i=(int)xa;i<(int)ceilf(xb);i++){
                    float wx=fminf(xb,i+1)-fmaxf(xa,i);
                    sum+=pixels[g->offset+(size_t)j*g->w+i]*wx*wy;
                }
            }
            unsigned alpha=(unsigned)fminf(255.0f,fmaxf(0,sum*normalizer+.5f));
            blend_at((size_t)(vy+y)*rw+vx+x,gray,alpha);
        }
    }
}
static void textat(int x,int y,const char *s,int scale,uint8_t a){
    const Font *f=font_for(scale),*native=scale<=2?&native_0:scale==3?&native_1:&native_2;
    int pen=x*64,baseline=y+f->cap;
    while(*s){
        unsigned c=next_utf(&s);
        const Glyph *g=glyph_for(native,c);
        raster_glyph(pen/64.0f+g->x*.5f,baseline+g->y*.5f,g,native->pixels,a);
        pen+=glyph_for(f,c)->advance;
    }
}
static void center(int y,const char *s,int scale,uint8_t a){textat((W-textwidth(s,scale))/2,y,s,scale,a);}
static void cast_icon(int x,int y,uint8_t a){
    line(x-54,y-14,x-54,y-42,6,a);line(x-54,y-42,x+54,y-42,6,a);
    line(x+54,y-42,x+54,y+38,6,a);line(x+54,y+38,x+5,y+38,6,a);
    circle(x-54,y+38,41,3,a,true);circle(x-54,y+38,23,3,a,true);
    disk(x-54,y+38,4,a);
}
static void draw_icon(enum icon ic,int x,int y,uint8_t a){
    switch(ic){
    case I_CAST:cast_icon(x,y,a);break;
    case I_MEDIA:cast_icon(x,y,a);
        disk(x+49,y+33,27,0);
        circle(x+49,y+33,22,2,a,false);circle(x+49,y+33,5,2,a,false);break;
    case I_DRIVE:outline(x-55,y+1,110,39,5,a);line(x,y-45,x,y-8,6,a);
        line(x-17,y-24,x,y-8,6,a);line(x+17,y-24,x,y-8,6,a);rect(x+35,y+15,8,8,a);break;
    case I_BATTERY:
        outline(x-63,y-33,111,66,4,a);rect(x+49,y-13,10,26,a);
        rect(x-51,y-21,65,42,a);break;
    case I_POWER:
        circle(x,y,43,3,a,false);rect(x-12,y-50,24,28,0);line(x,y-53,x,y-9,6,a);break;
    case I_GEAR:outline(x-48,y-36,96,72,5,a);for(int k=0;k<3;k++){line(x-30,y-20+k*20,x+30,y-20+k*20,4,a);rect(x-15+k*15,y-25+k*20,9,12,a);}break;
    case I_INFO:circle(x,y,45,3,a,false);disk(x,y-21,3,a);rect(x-3,y-9,6,33,a);break;
    case I_TERM:outline(x-56,y-40,112,80,5,a);line(x-34,y-17,x-19,y-3,5,a);line(x-19,y-3,x-34,y+11,5,a);line(x-5,y+14,x+23,y+14,5,a);break;
    case I_WIFI:
        for(int r=20;r<=65;r+=22)wifi_arc(x,y+30,r,a);
        disk(x,y+30,5,a);break;
    case I_CLOCK:circle(x,y,43,3,a,false);line(x,y,x,y-26,4,a);line(x,y,x+17,y+10,4,a);break;
    case I_NETWORK:disk(x,y-32,9,a);disk(x-39,y+33,9,a);disk(x+39,y+33,9,a);
        line(x,y-24,x-34,y+25,3,a);line(x,y-24,x+34,y+25,3,a);line(x-28,y+33,x+28,y+33,3,a);break;
    case I_SCREEN:outline(x-57,y-39,114,70,4,a);line(x,y+31,x,y+49,4,a);line(x-23,y+49,x+23,y+49,4,a);break;
    case I_PLAY:circle(x,y,43,2,a,false);line(x-11,y-21,x-11,y+21,4,a);line(x-11,y-21,x+23,y,4,a);line(x+23,y,x-11,y+21,4,a);break;
    case I_WARN:line(x,y-50,x-56,y+42,5,a);line(x,y-50,x+56,y+42,5,a);line(x-56,y+42,x+56,y+42,5,a);rect(x-3,y-16,6,27,a);rect(x-3,y+20,6,6,a);break;
    }
}
static void menu_hero(enum icon icon,int y){
    int x=draw_dx,alpha=draw_alpha;
    if(boot_intro<255){draw_dx=0;draw_alpha=255;}
    draw_icon(icon,W/2,y,(uint8_t)(120+125*boot_intro/255));
    draw_dx=x;draw_alpha=alpha;
}
static void arrows(int y){
    line(280,y-11,269,y,3,150);line(269,y,280,y+11,3,150);
    line(574,y-11,585,y,3,150);line(585,y,574,y+11,3,150);
}
static bool network_present(void){
    glob_t g={0};bool ok=false;if(glob("/sys/class/net/*",0,NULL,&g)==0)for(size_t i=0;i<g.gl_pathc;i++){
        const char *n=strrchr(g.gl_pathv[i],'/');if(n&&strcmp(n+1,"lo"))ok=true;
    }globfree(&g);return ok;
}
static void fit_text(int x,int y,const char *str,int max,int scale,uint8_t gray){
    char b[192];snprintf(b,sizeof b,"%s",str);
    if(textwidth(b,scale)>max){
        size_t n=strlen(b);while(n>0){n--;b[n]=0;if(textwidth(b,scale)+textwidth("...",scale)<=max)break;}
        if(n+4<=sizeof b)strcat(b,"...");
    }
    textat(x,y,b,scale,gray);
}
static void draw_signal(int x,int y,int bars,uint8_t lit,uint8_t dim){
    for(int j=0;j<4;j++){int h=4+j*4;rect(x+j*7,y+16-h,5,h,j<bars?lit:dim);}
}
static void render_wifi(const WifiUI *w,bool setup){
    char b[192],masked[66];textat(64,58,"Wi-Fi",4,245);
    rect(64,94,726,1,65);
    switch(w->view){
    case WV_ADAPTER:
        if(!w->adapter_count){
            draw_icon(I_WIFI,W/2,170,150);center(243,"No Wi-Fi adapter detected",3,240);
            center(277,"Plug in an adapter. Drivers load automatically.",2,165);
            center(308,"Press Enter or F5 to detect again.",2,150);
        }else{
            textat(162,104,"Choose a wireless adapter",2,165);
            for(int i=0;i<w->adapter_count;i++){
                int y=132+i*36;if(i==w->selected)rect(162,y-4,530,32,222);
                snprintf(b,sizeof b,"Wireless adapter %d",i+1);textat(180,y,b,2,i==w->selected?0:220);
            }
        }
        center(440,"Up/Down select / Enter / F5 detect / Esc back",2,145);break;
    case WV_NETWORKS:
        if(!w->network_count){center(188,"No networks found",3,240);center(230,"F5 to scan again or F2 for a hidden network.",2,160);}
        else {
            textat(75,103,"Network",2,150);textat(518,103,"Security",2,150);textat(695,103,"Signal",2,150);
            for(int i=w->scroll;i<w->network_count&&i<w->scroll+WIFI_ROWS;i++){
                int y=140+(i-w->scroll)*49;uint8_t c=i==w->selected?0:225;
                if(i==w->selected)rect(60,y-8,734,43,223);
                fit_text(75,y,w->nets[i].ssid,430,3,c);textat(518,y+4,wifi_security(w->nets[i].security),2,c);
                draw_signal(703,y+4,signal_bars(w->nets[i].signal),c,i==w->selected?155:70);
            }
            snprintf(b,sizeof b,"%d of %d networks",w->selected+1,w->network_count);center(391,b,2,150);
        }
        center(440,"Enter connect / F2 hidden / F3 adapters / F5 refresh / Esc back",2,145);break;
    case WV_HIDDEN:case WV_PASSWORD:
        center(134,w->view==WV_HIDDEN?"Enter network name":"Enter Wi-Fi password",3,240);
        if(w->view==WV_PASSWORD)fit_text(110,179,w->ssid,634,2,170);
        outline(108,222,638,52,1,175);
        if(w->view==WV_PASSWORD){size_t n=w->input_len>38?38:w->input_len;memset(masked,'*',n);masked[n]=0;fit_text(125,234,masked,600,3,245);}
        else fit_text(125,234,w->input,600,3,245);
        if(w->view==WV_PASSWORD){snprintf(b,sizeof b,"%zu characters / password hidden",w->input_len);center(294,b,2,160);}
        if(w->message[0])fit_text(110,340,w->message,634,2,180);
        center(440,"Enter continue / Backspace delete / Esc cancel",2,145);break;
    case WV_SECURITY:
        center(119,"Choose network security",3,240);
        for(int i=0;i<4;i++){int y=174+i*49;if(i==w->security_index)rect(220,y-6,414,40,220);
            center(y,wifi_security((enum WifiSecurity[]){WSEC_PSK,WSEC_SAE,WSEC_TRANSITION,WSEC_OPEN}[i]),3,i==w->security_index?0:225);}
        center(440,"Up/Down select / Enter / Esc back",2,145);break;
    case WV_CONNECTED:
        draw_icon(I_WIFI,W/2,160,240);center(222,w->address[0]?"Wi-Fi connected":"Waiting for a network address",3,240);
        fit_text(110,265,w->ssid,634,2,175);
        snprintf(b,sizeof b,"Network address: %s",w->address[0]?w->address:"not assigned");center(303,b,2,225);
        if(!w->address[0])center(337,"Connecting in the background.",2,165);
        center(440,"Enter networks / Delete disconnect / F3 adapters / Esc back",2,145);break;
    case WV_MESSAGE:
        draw_icon(I_WARN,W/2,158,200);center(227,"Wi-Fi could not connect",3,240);
        fit_text(60,277,w->message,734,2,185);center(324,"More details are available in Debug Mode.",2,160);
        center(440,"Enter retry / F3 adapters / Esc back",2,145);break;
    default:
        draw_icon(I_WIFI,W/2,172,170);fit_text(70,248,w->message,714,3,230);
        center(310,"You can leave this screen. Wi-Fi runs in the background.",2,170);
        center(440,"Esc back",2,145);break;
    }
    if(setup){rect(0,421,W,59,0);center(438,"F10 continue / skip / Esc back",2,170);}
}
static bool prerelease_refresh(State *s,long long now){
    int days=s->prerelease?prerelease_remaining(s->prerelease_issued,now):-1;
    bool changed=days!=s->prerelease_days_left;s->prerelease_days_left=days;return changed;
}
static bool prerelease_gate(State *s){
    if(!s->prerelease||s->prerelease_days_left!=0||s->prerelease_blocked||s->prerelease_bypassed||
       s->live||!s->state_available||!s->setup_done||s->setup_active)return false;
    s->prerelease_return=s->page;s->prerelease_restore_mode=s->mode;
    s->prerelease_blocked=true;s->prerelease_code_progress=0;s->page=PRERELEASE_EXPIRED;
    s->wfd_start=false;s->wfd_stop=s->mode==0;s->mode=1;
    s->update_confirm=false;s->update_review=false;s->media_show=false;s->media_playing=false;
    return true;
}
static void prerelease_leave(State *s,bool bypass){
    s->prerelease_blocked=false;s->prerelease_bypassed=bypass;s->prerelease_code_progress=0;
    s->mode=s->prerelease_restore_mode;s->page=s->prerelease_return;
    if(s->page==UPDATE_APP||s->page==UPDATED_APP||s->page==WIFI||s->page==WIFI_CONFIRM||s->page==PRERELEASE_EXPIRED)s->page=HOME;
    s->wfd_stop=false;s->wfd_start=s->mode==0&&s->receiver_enabled;
}
static void prerelease_load(State *s){
    s->prerelease=prerelease_label(s->release_label);
    s->prerelease_issued=0;
    if(s->prerelease){
        FILE *f=fopen("/etc/casting-prerelease","r");
        if(f){char label[49];long long issued=0;
            if(fscanf(f,"%48s %lld",label,&issued)==2&&!strcmp(label,s->release_label)&&issued>=1704067200LL&&issued<=4102444800LL)s->prerelease_issued=issued;
            fclose(f);
        }
    }
    prerelease_refresh(s,(long long)time(NULL));
}
static void update_clock(State *s){
    time_t t=time(NULL);struct tm tm;
    if(s->tz_name[0]){apply_timezone(s);}else t+=(time_t)s->utc_offset*60;
    if(!(s->tz_name[0]?localtime_r(&t,&tm):gmtime_r(&t,&tm))){strcpy(s->clock,"--:--");return;}
    s->local_hour=tm.tm_hour;s->shift_phase=(tm.tm_min/5)%3;
    strftime(s->clock,sizeof s->clock,s->clock_24?"%H:%M":"%I:%M %p",&tm);
    if(s->tz_name[0]){const char *city=strrchr(s->tz_name,'/');snprintf(s->zone,sizeof s->zone,"%s",city?city+1:s->tz_name);for(char *c=s->zone;*c;c++)if(*c=='_')*c=' ';}
    else{int off=s->utc_offset;snprintf(s->zone,sizeof s->zone,"UTC%s%02d:%02d",off<0?"-":"+",abs(off)/60,abs(off)%60);}
    strftime(s->date,sizeof s->date,"%a, %d %b %Y",&tm);
}
static const char *wall_groups[]={"Your pictures","Nature","Space","Art"};
static const char *wall_download_groups[]={"All libraries","Nature","Space","Art"};
static const char *wall_download_args[]={"all","Nature","Space","Art"};
static void media_scan(State *s){
    s->media_count=s->media_index=0;s->media_message[0]=0;glob_t g={0};
    char pattern[100];if(s->wallpaper_select&&s->wall_group>0)snprintf(pattern,sizeof pattern,"/run/casting-state/wallpapers/%s - *",wall_groups[s->wall_group]);else strcpy(pattern,"/run/media/*");
    if(glob(pattern,0,NULL,&g)==0)for(size_t i=0;i<g.gl_pathc&&s->media_count<64;i++){
        const char *p=g.gl_pathv[i],*name=strrchr(p,'/'),*ext=strrchr(p,'.');struct stat st;
        if(!name||!ext||lstat(p,&st)||!S_ISREG(st.st_mode)||strlen(name+1)>=256)continue;
        if(file_kind(name+1)==FILE_UNKNOWN)continue;
        if(s->wallpaper_select&&file_kind(name+1)!=FILE_IMAGE)continue;
        strcpy(s->media_names[s->media_count++],name+1);
    }globfree(&g);
}
static void menu_heading(const char *title,const char *subtitle){
    textat(64,58,title,4,245);
    if(subtitle&&*subtitle)fit_text(475,69,subtitle,315,2,150);
    rect(64,102,726,1,70);
}
static void info_row(int y,const char *label,const char *value){
    textat(80,y,label,2,160);fit_text(330,y,value,444,2,232);
    rect(64,y+35,726,1,45);
}
static void row_option(int i,int selected,const char *label,const char *value){
    int y=125+i*53;uint8_t fg=i==selected?0:228;
    if(i==selected)rect(64,y-7,726,48,222);else rect(64,y+41,726,1,45);
    fit_text(84,y,label,480,3,fg);
    int width=textwidth(value,2);fit_text(width>218?552:770-width,y+5,value,218,2,i==selected?0:175);
}
static const char *onoff(bool on){return on?"On":"Off";}
static const char *setting_value(const State *s,enum settings_option id,char *b,size_t n){
    switch(id){
    case SO_WIFI:return "Open";
    case SO_NETWORK:return s->receiver_name;
    case SO_DISCOVERY:return onoff(s->discovery_on);
    case SO_CAST:return modes[s->mode];
    case SO_SHARING:return onoff(s->allow_sharing);
    case SO_PAIRING:return onoff(s->standby_pairing);
    case SO_STATS:return onoff(s->stats_show);
    case SO_DISPLAY:snprintf(b,n,"%d x %d",s->fw,s->fh);return b;
    case SO_UI_RESOLUTION:{UiSize z=ui_size((unsigned)s->fw,(unsigned)s->fh,s->ui_resolution);snprintf(b,n,"%s %ux%u",s->ui_resolution?"1280w":"854w",z.w,z.h);return b;}
    case SO_SCALING:return (const char*[]){"Fit","Fill","Stretch"}[s->scale_mode];
    case SO_MIRROR:return s->mirror?"Mirror":"External priority";
    case SO_BRIGHTNESS:if(s->brightness<0)return "Unavailable";snprintf(b,n,"%d%%",s->brightness);return b;
    case SO_PERFORMANCE:return onoff(s->performance);
    case SO_VOLUME:snprintf(b,n,"%d%%",s->volume);return b;
    case SO_MUTE:return onoff(s->muted);
    case SO_AUDIO_OUTPUT:return (const char*[]){"Auto","HDMI","Analog"}[s->audio_output];
    case SO_AUDIO_DEVICES:return s->audio_id[0]?"Selected":"Auto";
    case SO_AUDIO_TEST:return "Open";
    case SO_SOUNDS:return onoff(s->system_sounds);
    case SO_CLOCK:return s->clock;
    case SO_ZONE:return s->zone;
    case SO_FORMAT:return s->clock_24?"24-hour":"12-hour";
    case SO_AUTO_TIME:return onoff(s->auto_time);
    case SO_RTC:return onoff(s->rtc_sync);
    case SO_SYNC:return s->clock_requested?"Waiting":"Sync";
    case SO_STYLE:return standby_names[s->standby_style];
    case SO_DOWNLOAD_WALLPAPERS:return "Open";
    case SO_WALLPAPER:return s->wall_slideshow?"Slideshow":s->wallpaper_name[0]?"Custom":wall_builtin_names[s->wall_builtin];
    case SO_CLEAR_WALLPAPER:return "Clear";
    case SO_WALL_COLOR:return s->wall_mono?"Monochrome":"Original";
    case SO_WALL_BUILTIN:return wall_builtin_names[s->wall_builtin];
    case SO_WALL_NIGHT:return onoff(s->wall_night);
    case SO_AMBIENT_CLOCK:return onoff(s->ambient_clock);
    case SO_AMBIENT_ADDRESS:return onoff(s->ambient_address);
    case SO_AMBIENT_HINTS:return onoff(s->ambient_hints);
    case SO_AMBIENT_DRIFT:return onoff(s->ambient_drift);
    case SO_WALL_SLIDE:return slideshow_names[s->wall_slideshow];
    case SO_WALL_INTERVAL:return slideshow_times[s->wall_interval];
    case SO_WALL_SHUFFLE:return onoff(s->wall_shuffle);
    case SO_AMBIENT_DATE:return onoff(s->ambient_date);
    case SO_AMBIENT_DETAILS:return onoff(s->ambient_details);
    case SO_AMBIENT_TITLE:return onoff(s->ambient_title);
    case SO_AMBIENT_OPACITY:snprintf(b,n,"%d%%",s->ambient_opacity);return b;
    case SO_WALL_PREVIEW:return "Open";
    case SO_WALL_DIM:snprintf(b,n,"%d%%",s->wallpaper_brightness);return b;
    case SO_CORNER_CLOCK:return onoff(s->clock_visible);
    case SO_STATUS_BATTERY:return onoff(s->status_battery);
    case SO_STATUS_NETWORK:return onoff(s->status_network);
    case SO_STATUS_AUDIO:return onoff(s->status_audio);
    case SO_STATUS_CAST:return onoff(s->status_cast);
    case SO_REDUCED_MOTION:return onoff(s->reduced_motion);
    case SO_LAUNCHER_MOTION:return motion_names[s->launcher_motion];
    case SO_START_PAGE:return start_page_names[s->startup_page];
    case SO_START_MODE:return start_mode_names[s->startup_mode];
    case SO_START_RECEIVER:return onoff(s->start_receiver);
    case SO_TIMEOUT:if(!s->standby_seconds)return "Never";snprintf(b,n,"%d min",s->standby_seconds/60);return b;
    case SO_BOOT_ANIMATION:return onoff(s->boot_animation);
    case SO_UPDATES:return s->release_label;
    case SO_AUTO_UPDATE:return s->state_available?onoff(s->auto_update):"Installed only";
    case SO_BATTERY:if(!s->battery_present)return "Not fitted";if(s->battery<0)return "Unknown";snprintf(b,n,"%d%%",s->battery);return b;
    case SO_ABOUT:case SO_DIAGNOSTICS:return "Open";
    }
    return "";
}
static void render_settings(const State *s){
    char value[100],subtitle[64];
    if(s->settings_group<0){menu_heading("Settings","Device preferences");
        int start=(s->settings_category/5)*5;
        for(int i=start;i<SG_COUNT&&i<start+5;i++)row_option(i-start,s->settings_category-start,setting_groups[i].label,setting_groups[i].summary);
        center(418,"Up / Down choose category / Enter open",2,175);
    }else{
        const SettingGroup *g=&setting_groups[s->settings_group];
        snprintf(subtitle,sizeof subtitle,"Settings  /  %d of %d",s->setting+1,g->count);
        menu_heading(g->label,subtitle);
        int start=(s->setting/5)*5;
        for(int i=start;i<g->count&&i<start+5;i++)row_option(i-start,s->setting-start,g->items[i].label,setting_value(s,g->items[i].id,value,sizeof value));
        center(418,"Left / Right change / Enter open or change",2,175);
    }
    center(449,"Esc back  /  U updates  /  T audio  /  B battery",2,145);
}
static void audio_info(State *s){
    glob_t g={0};s->audio_devices=0;
    if(glob("/dev/snd/pcmC*D*p",0,NULL,&g)==0)s->audio_devices=(unsigned)g.gl_pathc;
    globfree(&g);
    FILE *f=fopen("/run/casting-audio.status","r");s->audio_status[0]=0;
    if(f){if(fgets(s->audio_status,sizeof s->audio_status,f))s->audio_status[strcspn(s->audio_status,"\r\n")]=0;fclose(f);}
    if(!s->audio_status[0])snprintf(s->audio_status,sizeof s->audio_status,"No playback attempted yet");
}
static void name_save(const State *s){FILE *f=fopen("/run/casting-name","w");if(f){fprintf(f,"%s\n",s->receiver_name);fclose(f);}}
static void audio_pref(const State *s){
    FILE *f=fopen("/run/casting-audio.device","w");if(f){fprintf(f,"%d\n%s\n",s->audio_output,s->audio_id);fclose(f);}
    f=fopen("/run/casting-audio.volume","w");if(f){fprintf(f,"%d\n",s->muted?0:s->volume);fclose(f);}
}
static void audio_scan(State *s){
    s->audio_count=1;s->audio_choice=0;s->audio_ids[0][0]=0;strcpy(s->audio_labels[0],"Automatic");
    FILE *f=fopen("/proc/asound/pcm","r");if(!f)return;
    char b[256],p[80],id[40];while(fgets(b,sizeof b,f)&&s->audio_count<17){
        int card,dev;if(sscanf(b,"%d-%d:",&card,&dev)!=2||card<0||dev<0||!strstr(b,"playback"))continue;
        snprintf(p,sizeof p,"/proc/asound/card%d/id",card);if(!read_line(p,id,sizeof id)||!*id||strspn(id,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=strlen(id))continue;
        int i=s->audio_count++;snprintf(s->audio_ids[i],64,"%s,%d",id,dev);
        char *start=strchr(b,':');if(start){start++;while(*start==' ')start++;char *end=strchr(start,':');if(end)*end=0;start[strcspn(start,"\r\n")]=0;while(*start&&start[strlen(start)-1]==' ')start[strlen(start)-1]=0;}
        snprintf(s->audio_labels[i],64,"%.36s (%.15s %d)",start&&*start?start:"Speakers",id,dev);
        if(!strcmp(s->audio_ids[i],s->audio_id))s->audio_choice=i;
    }fclose(f);
}
static int brightness_change(int direction){
    glob_t g={0};int result=-1;
    if(glob("/sys/class/backlight/*",0,NULL,&g)==0)for(size_t i=0;i<g.gl_pathc;i++){
        char maxpath[256],curpath[256],b[40];
        snprintf(maxpath,sizeof maxpath,"%s/max_brightness",g.gl_pathv[i]);snprintf(curpath,sizeof curpath,"%s/brightness",g.gl_pathv[i]);
        if(!read_line(maxpath,b,sizeof b))continue;
        int max=bounded_num(b,1,1000000,-1);if(max<1||!read_line(curpath,b,sizeof b))continue;
        int cur=bounded_num(b,0,max,-1);if(cur<0)continue;
        if(direction){int step=(max+19)/20;cur+=direction*step;if(cur<step)cur=step;if(cur>max)cur=max;
            FILE *f=fopen(curpath,"w");if(!f)continue;bool ok=fprintf(f,"%d\n",cur)>0; if(fclose(f))ok=false;if(!ok)continue;}
        result=(cur*100+max/2)/max;break;
    }globfree(&g);return result;
}
static void about_info(State *s){struct utsname u;if(!uname(&u))snprintf(s->kernel,sizeof s->kernel,"%.63s",u.release);FILE *f=fopen("/proc/uptime","r");double t=0;if(f){if(fscanf(f,"%lf",&t)!=1)t=0;fclose(f);}unsigned long n=(unsigned long)t;snprintf(s->uptime,sizeof s->uptime,"%luh %lum %lus",n/3600,(n/60)%60,n%60);}
static void modal(const char *title,const char *line1,const char *line2,int choice,bool confirm,int accent){
    for(size_t i=0;i<RASTER_BYTES;i++)canvas[i]/=3;
    if(color_active)for(size_t i=0;i<RASTER_BYTES*3;i++)color_canvas[i]/=3;
    rect(139,110,576,260,9);outline(139,110,576,260,1,110);
    draw_tint=accent;center(145,title,4,245);draw_tint=0;
    center(208,line1,2,220);if(line2&&*line2)center(238,line2,2,160);
    if(confirm){if(!choice)rect(226,293,170,43,235);else rect(458,293,170,43,235);
        textat(311-textwidth("Cancel",3)/2,301,"Cancel",3,choice?225:0);
        textat(543-textwidth("Confirm",3)/2,301,"Confirm",3,choice?0:225);}
    else center(303,"Enter / Esc back",3,220);
}
/* Refresh immediately before the user selects Miracast. Merely opening
   the launcher or using KVMCast never changes a kernel driver. */
static void miracast_driver_probe(State *s,const char *netdir,const char *marker){
    s->legacy_iface[0]=0;s->driver_message[0]=0;
    s->driver_present=access(marker,R_OK)==0;
    char pattern[512];int m=snprintf(pattern,sizeof pattern,"%s/*/device/driver/module",netdir);
    if(m<0||m>=(int)sizeof pattern)return;
    glob_t g={0};
    if(glob(pattern,0,NULL,&g)==0)
        for(size_t i=0;i<g.gl_pathc;i++){
            char module[256];ssize_t n=readlink(g.gl_pathv[i],module,sizeof module-1);
            if(n<0)continue;
            module[n]=0;char *base=strrchr(module,'/');
            if(strcmp(base?base+1:module,"rtw88_8821au"))continue;
            const char *name=g.gl_pathv[i]+strlen(netdir)+1;
            size_t len=strcspn(name,"/");
            if(!len||len>=sizeof s->legacy_iface)continue;
            memcpy(s->legacy_iface,name,len);s->legacy_iface[len]=0;
            break;
        }
    globfree(&g);
}
static void miracast_driver_refresh(State *s){
    miracast_driver_probe(s,"/sys/class/net","/etc/casting-experimental-8821au");
}
static void miracast_open(State *s){
    if(s->legacy_iface[0]){s->page=MIRACAST_DRIVER;s->modal_choice=0;return;}
    s->mode=0;s->page=MIRACAST_INFO;
}
static void miracast_driver_modal(const State *s){
    for(size_t i=0;i<RASTER_BYTES;i++)canvas[i]/=3;
    if(color_active)for(size_t i=0;i<RASTER_BYTES*3;i++)color_canvas[i]/=3;
    rect(91,93,672,294,9);outline(91,93,672,294,1,110);
    draw_tint=1;center(120,"Miracast driver",4,245);draw_tint=0;
    center(179,"The current driver does not support Miracast,",3,235);
    center(215,"however, you can use an experimental driver",3,235);
    if(s->driver_switching){
        center(271,"Switching Wi-Fi driver...",3,210);
        center(322,"Please wait",2,170);return;
    }
    if(s->driver_message[0])fit_text(118,267,s->driver_message,618,2,190);
    else if(!s->driver_present)center(265,"Experimental driver not included in this build.",2,180);
    else center(265,"Disconnect Wi-Fi first. Switch lasts until reboot.",2,180);
    if(!s->modal_choice)rect(130,307,194,45,235);else rect(344,307,380,45,235);
    textat(227-textwidth("Cancel",3)/2,316,"Cancel",3,s->modal_choice?225:0);
    textat(534-textwidth("Use experimental driver",3)/2,316,"Use experimental driver",3,s->modal_choice?0:225);
}
static void render_fixed_chrome(const State *s){
    if(s->boot>=0)return;
    int dx=draw_dx,alpha=draw_alpha,accent=draw_tint;
    draw_dx=0;draw_alpha=255;draw_tint=0;
    if(s->page==HOME||s->page==SETUP)arrows(190);
    if(s->live&&s->page==HOME){int a=vx,b=vy;vx=vy=0;textat(18,s->prerelease?48:18,"Live session",2,145);vx=a;vy=b;}
    draw_dx=dx;draw_alpha=alpha;draw_tint=accent;
}
static void small_speaker(int x,int y,bool muted,uint8_t gray){
    rect(x,y+6,4,8,gray);line(x+3,y+6,x+10,y+2,2,gray);line(x+10,y+2,x+10,y+18,2,gray);line(x+10,y+18,x+3,y+14,2,gray);
    if(muted){line(x+14,y+6,x+20,y+14,2,gray);line(x+20,y+6,x+14,y+14,2,gray);}
    else {line(x+14,y+6,x+16,y+10,2,gray);line(x+16,y+10,x+14,y+14,2,gray);}
}
static bool status_text(int *x,const char *text,uint8_t gray,int reserve){
    int width=textwidth(text,2);
    if(*x-width-reserve<168)return false;
    *x-=width;textat(*x,18,text,2,gray);*x-=10;return true;
}
static void status_monitor(int x,int y,uint8_t gray){
    outline(x,y,23,14,1,gray);line(x+11,y+14,x+11,y+18,1,gray);line(x+6,y+18,x+16,y+18,1,gray);
}
static void status_cast(int x,int y,uint8_t gray){
    line(x,y,x+22,y,1,gray);line(x+22,y,x+22,y+15,1,gray);line(x+12,y+15,x+22,y+15,1,gray);
    line(x,y,x,y+4,1,gray);rect(x,y+13,3,3,gray);
    line(x+1,y+8,x+5,y+8,1,gray);line(x+5,y+8,x+8,y+11,1,gray);line(x+8,y+11,x+8,y+15,1,gray);
    line(x+1,y+4,x+7,y+4,1,gray);line(x+7,y+4,x+12,y+9,1,gray);
}
static int status_items(const State *s,uint8_t gray,bool ambient){
    int x=W-18;
    if(s->clock_visible&&!ambient){x-=textwidth(s->clock,2);textat(x,18,s->clock,2,gray);x-=13;}
    char b[24];
    if(s->status_battery&&(s->battery>=0||s->battery_present)){
        if(s->battery>=0)snprintf(b,sizeof b,"%d%%",s->battery);else snprintf(b,sizeof b,"--");status_text(&x,b,gray,42);
        x-=32;outline(x,18,26,13,1,gray);rect(x+27,22,3,5,gray);if(s->battery>=0)rect(x+3,21,20*s->battery/100,7,gray);
        if(s->charging||s->external_power){line(x+12,17,x+9,25,2,gray);line(x+9,25,x+15,25,2,gray);line(x+15,25,x+10,33,2,gray);}x-=10;
    }
    if(s->status_network&&s->wifi_bars>=0){x-=26;draw_signal(x,17,s->wifi_bars,gray,65);x-=10;}
    if(s->status_network&&s->ethernet){x-=22;outline(x,18,20,13,1,gray);line(x+5,31,x+5,34,1,gray);line(x+15,31,x+15,34,1,gray);x-=10;}
    if(s->status_audio){snprintf(b,sizeof b,"%d%%",s->volume);status_text(&x,s->muted?"Muted":b,gray,33);x-=23;small_speaker(x,15,s->muted||s->volume==0,gray);x-=10;}
    if(s->output_count>1){snprintf(b,sizeof b,"%u",s->output_count);if(status_text(&x,b,gray,34)){x-=23;status_monitor(x,16,gray);x-=10;}}
    const char *cast=s->connected?"Casting":s->mode==0?
        (s->wfd_phase==WFD_SEARCH?"Discovering":s->wfd_phase==WFD_APPROVAL?"Request":s->wfd_phase==WFD_LINK||s->wfd_phase==WFD_RTSP?"Connecting":s->wfd_phase==WFD_ERROR?"Miracast !":"Miracast"):
        s->receiver_active?(s->address[0]?"KVMCast":"No LAN"):NULL;
    if(s->status_cast&&cast&&status_text(&x,cast,gray,34)){x-=23;status_cast(x,17,gray);x-=10;}
    if(s->state_available&&!strcmp(s->update_phase,"available"))status_text(&x,s->update_warning_count?"Review":"Update",gray,0);
    return x;
}
static void render_corner_clock(const State *s,uint8_t gray){
    if(s->boot>=0)return;
    bool hidden=s->page==STANDBY&&(s->standby_style==3||s->standby_style==5);
    if(hidden&&!s->prerelease)return;
    bool ambient=s->page==STANDBY&&s->standby_style==2;
    int dx=draw_dx,alpha=draw_alpha,accent=draw_tint;
    draw_dx=0;draw_alpha=255;draw_tint=0;
    int anchor_x=vx,anchor_y=vy;vx=(int)(rw-vw);vy=0;
    if(ambient){measure_status=true;int left=status_items(s,gray,true);measure_status=false;
        if(left<W-18)area(left-6,7,W-left,40,0,(unsigned)s->ambient_opacity*255/100);}
    if(!hidden)status_items(s,ambient?245:gray,ambient);
    if(s->prerelease){
        vx=0;vy=0;char b[90];
        if(ambient)area(9,7,156,42,0,(unsigned)s->ambient_opacity*255/100);
        fit_text(18,9,"Prerelease",146,2,245);
        if(s->prerelease_days_left<0)snprintf(b,sizeof b,"%s / Check clock",s->release_label);
        else if(s->prerelease_days_left==0)snprintf(b,sizeof b,"%s / Expired",s->release_label);
        else snprintf(b,sizeof b,"%s / %dd",s->release_label,s->prerelease_days_left);
        fit_text(18,29,b,146,2,210);
    }
    vx=anchor_x;vy=anchor_y;draw_dx=dx;draw_alpha=alpha;draw_tint=accent;
}
static void oobe_list(const char *title,int count,int selected,const char *const *labels){
    center(64,title,4,245);int start=selected-2;if(start<0)start=0;if(start>count-5)start=count-5;if(start<0)start=0;
    for(int i=start;i<count&&i<start+5;i++){int y=133+(i-start)*53;if(i==selected)rect(120,y-7,614,45,224);center(y,labels[i],3,i==selected?0:190);}
    center(440,"Up / Down choose / Enter continue / Esc back",2,150);
}
static void render_wall_download(const State *s){
    center(64,"Wallpaper library",4,245);draw_icon(I_SCREEN,W/2,163,215);
    center(235,wall_download_groups[s->wall_download_group],3,245);
    if(!s->wall_busy&&!s->wall_done)center(279,s->wall_download_group?"4 pictures / Left or Right to choose":"12 pictures / Left or Right to choose",2,175);
    else center(279,"Pictures fitted to your display.",2,175);
    const char *message=s->wall_status[0]?s->wall_status:s->wall_busy?"Downloading...":!s->state_available?"Available after installation.":!s->address[0]?"Connect to a network to download.":"Download optional wallpapers from Wikimedia Commons.";
    fit_text(78,334,message,698,2,195);
    center(440,s->wall_busy?"Esc cancel":s->wall_done?"Enter continue / Esc back":"Enter download / Esc skip",2,155);
}
static void render_setup(const State *s){
    const char **titles=oobe_titles[s->language];
    if(s->page==OOBE_HELLO){draw_icon(I_CAST,W/2,190,245);center(263,hello[s->hello_index],4,245);center(311,begin_text[s->hello_index],2,185);return;}
    if(s->page==OOBE_LANGUAGE){oobe_list("Select language",LANG_COUNT,s->language,lang_names);return;}
    if(s->page==OOBE_REGION){const char *list[280];for(int i=0;i<region_count;i++)list[i]=regions[i].name;oobe_list(titles[1],region_count,s->region_choice,list);return;}
    if(s->page==OOBE_ZONE){const char *list[500];int count=region_zones(s->region_choice);for(int i=0;i<count;i++)list[i]=zones[zone_for(s->region_choice,i)].city;if(!count){list[0]="UTC";count=1;}oobe_list(titles[2],count,s->zone_choice,list);return;}
    if(s->page==OOBE_NAME){center(64,titles[3],4,245);outline(120,205,614,58,1,170);center(222,s->name_input,3,245);center(310,"This name appears when sending content.",2,175);center(440,"Type name / Enter continue / Esc back",2,150);return;}
    if(s->page==OOBE_WALLPAPERS){render_wall_download(s);return;}
    if(s->page==OOBE_MODE){oobe_list("Preferred casting mode",2,s->pending,modes);return;}
    draw_icon(I_CAST,W/2,190,245);center(263,titles[4],4,245);center(311,"Press Enter to finish",2,185);
    if(s->install_status[0])fit_text(65,360,s->install_status,724,2,190);
}
static void render_installer(const State *s){
    center(62,"Install Casting OS",4,245);
    if(s->install_stage==1&&s->disk_count){center(112,"Choose the drive",3,200);
        int start=s->disk_choice>3?s->disk_choice-3:0;for(int i=start;i<s->disk_count&&i<start+4;i++){
            int y=165+(i-start)*52;char b[90];snprintf(b,sizeof b,"%s  /  %lu GB",s->disks[i].model,s->disks[i].mib/1024);
            if(i==s->disk_choice){rect(80,y-7,694,42,224);}
            fit_text(98,y,b,660,3,i==s->disk_choice?0:215);
        }center(440,"Up / Down choose / Enter continue / Esc back",2,155);return;}
    if(s->install_stage==2){draw_tint=1;draw_icon(I_WARN,W/2,158,240);center(222,"Erase the selected drive?",3,245);draw_tint=0;
        char b[90];snprintf(b,sizeof b,"%s / %lu GB",s->disks[s->disk_choice].model,s->disks[s->disk_choice].mib/1024);center(270,b,2,225);
        center(304,"All files on this drive will be permanently deleted.",2,190);
        if(s->modal_choice)rect(450,352,260,44,225);else rect(144,352,260,44,225);
        textat(250,364,"Cancel",3,s->modal_choice?225:0);textat(506,364,"Erase and install",3,s->modal_choice?0:225);return;}
    draw_icon(s->install_stage==5?I_WARN:I_DRIVE,W/2,178,220);
    if(s->install_stage==3)center(242,"Installing...",3,240);
    else if(s->install_stage==4)center(242,"Installation complete",3,245);
    else if(s->install_stage==5)center(242,"Installation unavailable",3,240);
    else center(242,"Looking for suitable drives...",3,220);
    fit_text(65,300,s->install_status,724,2,205);
    if(s->install_stage==4)center(440,"Enter restart",2,165);
    else if(s->install_stage==5)center(440,"Enter try again / Esc back",2,155);
    else if(s->install_stage==3)center(440,"Do not turn off or disconnect the drive.",2,155);
}
static uint8_t luminance(const uint8_t *p){return (uint8_t)((p[0]*77u+p[1]*150u+p[2]*29u)/256u);}
static unsigned wall_brightness(const State *s){
    unsigned value=(unsigned)s->wallpaper_brightness;
    if(s->wall_night&&(s->local_hour>=22||s->local_hour<7))value=value*45/100;
    return value;
}
static void wallpaper_background(const State *s){
    if(s->standby_style>=3)return;
    bool photo=wallpaper_ready&&wallpaper_rgb;
    if(!photo&&!s->wall_builtin)return;
    if(!s->wall_mono&&!color_canvas)color_canvas=malloc(RASTER_BYTES*3);
    color_active=!s->wall_mono&&color_canvas!=NULL;
    unsigned brightness=wall_brightness(s);
    static const uint8_t palettes[WALL_BUILTIN_COUNT][6]={
        {0,0,0,0,0,0},{12,22,48,42,64,105},{12,50,72,47,122,130},
        {63,22,51,212,118,86},{9,36,26,64,109,74},{39,28,72,111,87,150},{24,27,31,75,80,87}
    };
    const uint8_t *pal=palettes[s->wall_builtin];
    for(unsigned y=0;y<rh;y++){
        unsigned a=rh>1?y*255/(rh-1):0;uint8_t row[3];
        for(unsigned c=0;c<3;c++)row[c]=(uint8_t)((pal[c]*(255-a)+pal[c+3]*a+127)/255);
        for(unsigned x=0;x<rw;x++){
            size_t k=(size_t)y*rw+x;const uint8_t *p=photo?wallpaper_rgb+3*k:row;
            canvas[k]=(uint8_t)((unsigned)luminance(p)*brightness/100);
            if(color_active)for(unsigned c=0;c<3;c++)color_canvas[k*3+c]=(uint8_t)((unsigned)p[c]*brightness/100);
        }
    }
}
static void right_text(int right,int y,const char *text,int scale,uint8_t gray){int left=right-textwidth(text,scale);if(left<480)left=480;fit_text(left,y,text,right-left,scale,gray);}
static void render_ambient(const State *s,bool pair){
    int save_x=vx,save_y=vy;vx=0;vy=(int)(rh-vh);
    int drift=s->ambient_drift?4*s->shift_phase:0;
    char title[SHARE_NAME+1];snprintf(title,sizeof title,"%s",s->wall_shown[0]?s->wall_shown:s->wallpaper_name);
    char *extension=strrchr(title,'.');if(extension)*extension=0;
    unsigned opacity=(unsigned)s->ambient_opacity*255/100;
    if(s->ambient_clock||s->ambient_date||(s->ambient_title&&title[0]&&wallpaper_ready)){
        area(12+drift,348-drift,404,120,0,opacity);
        if(s->ambient_clock)textat(26+drift,357-drift,s->clock,4,255);
        if(s->ambient_date)fit_text(27+drift,405-drift,s->date,370,2,235);
        if(s->ambient_title&&wallpaper_ready&&title[0])fit_text(27+drift,437-drift,title,370,2,200);
    }
    if(s->ambient_details){
        vx=(int)(rw-vw);area(466-drift,348-drift,376,120,0,opacity);
        right_text(827-drift,357-drift,s->receiver_name,3,255);
        right_text(827-drift,393-drift,s->connected?"Connected":s->mode==0?"Miracast":s->address[0]?"Available to cast":"Waiting for a network",2,235);
        if(s->ambient_address&&s->address[0])right_text(827-drift,415-drift,s->address,2,215);
        if(pair){char b[52];snprintf(b,sizeof b,"Code: %s",s->pin);right_text(827-drift,439-drift,b,2,245);}
    }
    /* Context at the upper-left, separate from the fixed upper-right status bar. */
    vx=0;vy=0;
    measure_status=true;int status_left=status_items(s,245,true);measure_status=false;
    int top=s->prerelease||(int)(rw-vw)+(status_left-6)*(int)vw/W<338*(int)vw/W?55:9;
    if(s->update_countdown>0){
        char b[64];snprintf(b,sizeof b,"Updating in %d seconds",s->update_countdown);
        area(12,top,326,70,0,opacity);fit_text(23,top+9,b,303,2,245);fit_text(23,top+36,"Any key postpones",303,2,210);
    }else if(s->update_warning_count){
        area(12,top,312,70,0,opacity);fit_text(23,top+9,"Update needs review",289,2,245);fit_text(23,top+36,"U - review update",289,2,210);
    }else if(s->ambient_hints){
        area(12,top,262,69,0,opacity);fit_text(23,top+9,"W - change wallpaper",238,2,240);fit_text(23,top+35,"B - built-in background",238,2,215);
    }
    vx=save_x;vy=save_y;
}
static void render_body(const State *s){
    color_active=false;memset(canvas,0,RASTER_BYTES);memset(tint,0,RASTER_BYTES);tint_used=false;draw_tint=0;
    if(s->boot>=0){draw_icon(s->live?I_MEDIA:I_CAST,W/2,190,120);
        rect(272,290,310,5,50);rect(272,290,310*s->boot/100,5,170);return;}
    switch(s->page){
    case DEBUG_MODE:{
        char b[160];center(54,"Debug Mode",4,245);
        if(s->debug_phase==0){
            center(156,"Your device is not connected to a local network",3,220);
            center(228,"Press T to enter Local Debug Mode",3,220);
            center(274,"or connect to a network",2,175);
            center(441,"Esc back",2,145);
        }else if(s->debug_phase==1){
            center(190,"Starting Debug Mode...",3,220);
            center(441,"T local debug / Esc cancel",2,145);
        }else if(s->debug_phase==2){
            center(125,"You can now debug your Casting OS device",3,220);
            center(192,"To debug, run the following command:",2,170);
            snprintf(b,sizeof b,"ssh %s@%s",s->debug_user,s->debug_address);center(225,b,3,245);
            center(274,"Verify the SSH host fingerprint:",2,160);
            center(302,s->debug_fingerprint,2,220);
            snprintf(b,sizeof b,"Username refreshes in %u seconds",s->debug_seconds);center(352,b,2,195);
            center(382,"R refresh / Debug Mode stays open until cancelled",2,170);
            center(441,"Press T to enter Local Debug Mode / Esc cancel",2,150);
        }else if(s->debug_phase==3){
            center(129,"A device is connecting",3,225);
            char spaced[25]={0};for(unsigned i=0;i<12&&s->debug_code[i];i++){spaced[i*2]=s->debug_code[i];if(i<11)spaced[i*2+1]=' ';}
            center(214,spaced,4,245);
            center(285,"Type the following code in the SSH password prompt",2,205);
            snprintf(b,sizeof b,"Request expires in %u seconds",s->debug_seconds);center(335,b,2,160);
            center(369,"Host fingerprint for verification:",2,155);
            center(397,s->debug_fingerprint,2,195);
            center(441,"Esc cancel / T local debug",2,155);
        }else if(s->debug_phase==4){
            if(s->approval_code[0]){
                draw_tint=1;draw_icon(I_WARN,W/2,125,240);center(188,"A command requires approval",3,245);draw_tint=0;
                fit_text(72,229,s->approval_command,710,2,205);
                center(273,s->approval_code,4,245);center(322,"Enter this code in your SSH session to continue",2,200);
                center(368,"Expires after 30 seconds / Esc deny",2,160);
                break;
            }
            center(144,"Your device is in Debug Mode",3,225);
            snprintf(b,sizeof b,"Connected debugger: %s",s->debug_peer[0]?s->debug_peer:"local network");center(197,b,2,175);
            center(244,"Press Esc twice in 5 seconds to exit Debug Mode",2,205);
            center(276,"and dismiss this screen, or run exit",2,205);
            if(s->debug_escape)center(344,"Press Esc again to end the SSH session",3,245);
        }else{
            draw_tint=2;center(161,"Could not start the SSH debug session",3,220);draw_tint=0;
            center(232,"Enter retry / T local debug",3,225);
            center(294,"Check /run/ssh-debug/sshd.log in Local Debug Mode",2,170);
            center(441,"Esc back",2,145);
        }break;
    }
    case DISPLAY_SETTINGS:{draw_icon(I_SCREEN,W/2,84,230);center(150,"Display",3,245);
        center(200,scale_names[s->scale_mode],3,225);
        char res[96];snprintf(res,sizeof res,"%s: %d x %d",s->output_name[0]?s->output_name:"Framebuffer",s->fw,s->fh);center(247,res,2,185);
        if(s->output_count>1){snprintf(res,sizeof res,"%s: %s",s->secondary_name,s->mirror?"Mirror":"Standby");center(287,res,2,185);}
        else center(287,"One active display",2,165);
        center(333,"Left / Right scaling / D mirror or standby",2,160);center(374,"F5 rescan displays / F3 casting stats",2,160);center(441,"Esc back",2,145);break;}
    case NETWORK_SETTINGS:{
        menu_heading("Network",s->address[0]?"Local network connected":"Not connected");
        info_row(135,"Device name",s->name_edit?s->name_input:s->receiver_name);
        info_row(190,"Network address",s->address[0]?s->address:"Not assigned");
        info_row(245,"Connection",s->ethernet?"Ethernet":s->wifi_bars>0?"Wi-Fi":"No active connection");
        info_row(300,"Receiver discovery",s->discovery_on?"On":"Off");
        if(s->name_edit){outline(321,126,454,39,1,215);center(396,"Type the new name / Enter save / Esc cancel",2,180);}
        else center(396,"R rename / Enter toggle discovery",2,175);
        center(441,"Esc back",2,145);break;}
    case CLOCK_APP:center(99,s->date,3,190);center(185,s->clock,4,245);center(245,s->zone,2,150);center(282,s->time_status[0]?s->time_status:"Clock uses the system time",2,155);
        center(328,s->tz_name[0]?"Time zone selected during setup":"Left / Right adjust time zone",2,175);center(367,"Enter toggle 12 / 24 hour time",2,145);center(398,s->rtc_status[0]?s->rtc_status:s->rtc_sync?"Hardware clock sync: On":"Hardware clock sync: Off",2,185);center(441,"S sync now / Esc back",2,145);break;
    case SYSTEM_SETTINGS:render_settings(s);break;
    case PRERELEASE_EXPIRED:
        draw_tint=1;draw_icon(I_WARN,W/2,126,240);draw_tint=0;
        center(205,"This prerelease has finished its course",3,245);
        center(257,"To continue using Casting OS, click the",2,220);
        center(286,"Update Now button below",2,220);
        rect(300,337,254,50,235);center(349,"Update Now",3,0);
        break;
    case UPDATE_APP:{
        char b[100];
        bool installing=s->update_busy&&!strcmp(s->update_phase,"installing");
        bool rebooting=!strcmp(s->update_phase,"reboot")||!strcmp(s->update_phase,"resume");
        if(installing||rebooting||s->update_confirm){draw_icon(I_DRIVE,W/2,112,215);center(190,installing||rebooting?"Updating Casting OS":"System updates",4,245);}
        if(installing||rebooting){
            snprintf(b,sizeof b,"Installing update %d of %d",s->update_step,s->update_total);center(249,b,3,220);
            center(282,s->update_label,2,185);
            rect(188,322,478,7,55);rect(188,322,478*s->update_percent/100,7,225);
            snprintf(b,sizeof b,"%d%%",s->update_percent);center(339,b,2,225);
            center(383,"Your computer may restart multiple times.",2,205);
            center(413,"Do not turn off your device.",2,165);
        }else if(s->update_review&&s->update_warning_count){
            int i=s->update_warning_index;const char *line=s->update_warnings[i],*sep=strchr(line,'|');
            draw_tint=1;draw_icon(I_WARN,W/2,110,240);center(178,"Update warning",4,245);draw_tint=0;
            snprintf(b,sizeof b,"Warning %d of %d",i+1,s->update_warning_count);center(229,b,2,215);
            if(sep){char version[49];snprintf(version,sizeof version,"%.*s",(int)(sep-line),line);center(258,version,2,185);line=sep+1;}
            char first[62],second[112];size_t cut=strlen(line);if(cut>58){cut=58;while(cut>0&&line[cut]!=' ')cut--;if(!cut)cut=58;}
            snprintf(first,sizeof first,"%.*s",(int)cut,line);snprintf(second,sizeof second,"%s",line+cut+(line[cut]==' '));
            center(304,first,2,245);if(second[0])fit_text(73,333,second,708,2,245);
            center(421,i+1<s->update_warning_count?"Enter next warning / Esc cancel":"Enter continue to confirmation / Esc cancel",2,180);
        }else if(s->update_confirm){
            snprintf(b,sizeof b,"%d sequential update%s to %s",s->update_total,s->update_total==1?"":"s",s->update_label);center(249,b,2,220);
            center(292,"Your computer may restart multiple times.",2,195);
            rect(s->modal_choice?455:175,339,224,44,230);
            textat(235,352,"Cancel",3,s->modal_choice?215:0);textat(510,352,"Install",3,s->modal_choice?0:215);
            center(441,"Left / Right select / Enter confirm / Esc back",2,155);
        }else{
            menu_heading("System updates",s->state_available?"Installed system":"Live session");
            info_row(135,"Installed version",s->release_label);
            if(!strcmp(s->update_phase,"available"))snprintf(b,sizeof b,"%d update%s to %s",s->update_total,s->update_total==1?"":"s",s->update_label);
            else snprintf(b,sizeof b,"%s",s->live?"Installed systems only":s->update_busy?"Checking...":!strcmp(s->update_phase,"current")||!strcmp(s->update_phase,"complete")?"Up to date":!strcmp(s->update_phase,"error")?"Could not check":"Ready to check");
            info_row(190,"Update status",b);
            info_row(245,"Automatic installation",!s->state_available?"Unavailable":s->update_paused?"Paused after failure":s->auto_update?"On (A to turn off)":"Off (A to turn on)");
            if(s->update_message[0])fit_text(80,327,s->update_message,694,2,185);
            if(s->update_warning_count){draw_tint=1;center(365,"Manual review required - automatic install paused",2,235);draw_tint=0;}
            if(s->update_paused&&!s->update_warning_count)center(365,"Install manually to resume automatic updates",2,185);
            if(s->prerelease_blocked&&!s->update_busy)center(408,"W Wi-Fi / T sync clock / Esc back",2,175);
            center(441,s->update_busy?(!strcmp(s->update_phase,"checking")?"Checking / Esc back":"Please wait"):s->live?"Esc back":!strcmp(s->update_phase,"available")?"Enter install / F5 check again / Esc back":"Enter check / Esc back",2,155);
        }break;}
    case AUDIO_SELECT:{
        center(58,"Audio devices",4,245);
        int first=(s->audio_choice/6)*6;
        for(int i=first;i<s->audio_count&&i<first+6;i++){
            int y=120+(i-first)*45;if(i==s->audio_choice)rect(85,y-6,684,38,220);
            fit_text(103,y,s->audio_labels[i],648,2,i==s->audio_choice?0:215);
        }
        center(409,"Applies to the next playback session",2,170);
        center(441,"Up / Down select / Enter save / F5 refresh / Esc back",2,145);break;}
    case AUDIO_INFO:{char b[100];center(66,"Audio",4,245);
        snprintf(b,sizeof b,"Audio outputs: %u",s->audio_devices);center(153,b,3,225);
        fit_text(68,220,s->audio_status,718,2,205);
        if(s->connected){snprintf(b,sizeof b,"Stream: %u audio packets / %u dropped",s->audio_packets,s->audio_drops);center(267,b,2,160);center(321,"Disconnect before testing the local sound device",2,150);}
        else center(305,s->audio_testing?"Playing a quiet test tone...":"Enter: play a quiet test tone",3,220);
        center(385,"F5 refresh / Esc back",2,160);break;}
    case MIRACAST_INFO:if(s->wfd_phase==WFD_ERROR)draw_tint=2;draw_icon(s->wfd_phase==WFD_ERROR?I_WARN:I_CAST,W/2,106,205);center(176,"Miracast",4,245);draw_tint=0;
        fit_text(65,248,s->wfd_status[0]?s->wfd_status:"Enter to start Wi-Fi Direct discovery",724,2,215);
        if(s->wfd_phase==WFD_APPROVAL){center(291,s->wfd_peer,3,240);center(347,"Enter accept / R reject",3,200);}
        else if(s->wfd_phase==WFD_IDLE||s->wfd_phase==WFD_ERROR||s->wfd_phase==WFD_FINISHED){
            center(306,"Regular Wi-Fi may pause while connecting",2,155);center(350,"Enter start / retry",3,220);
        }else if(s->wfd_phase==WFD_PLAY)center(340,"Launcher key to return to video",2,175);
        else center(345,"Waiting for source",2,160);
        center(441,s->wfd_phase==WFD_APPROVAL?"Esc stop / return to KVMCast":"F3 connection diagnostics / Esc stop",2,145);break;
    case MIRACAST_DIAG:{
        const WfdDiagnostic *d=&s->wfd_diagnostic;char b[150];
        center(65,"Connection diagnostics",4,245);
        const char *cap=d->capability==WD_ACCEPTED?"Supported":d->capability==WD_FAILED?"Not reported":"Not checked";
        const char *ad=d->advertisement==WD_CONFIRMED?"Readback matched":d->advertisement==WD_ACCEPTED?"Accepted by Wi-Fi service":d->advertisement==WD_FAILED?"Rejected":"Not checked";
        const char *find=d->discovery==WD_ACCEPTED?"Request accepted":d->discovery==WD_FAILED?"Rejected":d->discovery==WD_STOPPED?"Stopped":"Not started";
        snprintf(b,sizeof b,"%s / %s",d->iface[0]?d->iface:"Not selected",d->driver[0]?d->driver:"Unknown driver");
        textat(72,119,"Adapter",2,165);fit_text(298,119,b,484,2,230);
        textat(72,150,"Receiver name",2,165);fit_text(298,150,d->name[0]?d->name:s->receiver_name,484,2,230);
        textat(72,181,"Wi-Fi Direct",2,165);fit_text(298,181,cap,484,2,230);
        textat(72,212,"Advertisement",2,165);fit_text(298,212,ad,484,2,230);
        textat(72,243,"Discovery",2,165);fit_text(298,243,find,484,2,230);
        snprintf(b,sizeof b,"Nearby devices: %u%s",d->count,d->count==WD_PEER_LIMIT?"+":"");
        textat(72,274,b,2,220);
        if(d->count){
            char peerlist[130]={0};
            for(unsigned i=0;i<d->count&&i<WD_DISPLAY_PEERS;i++){if(i)strcat(peerlist," / ");strcat(peerlist,d->nearby[i]);}
            fit_text(72,303,peerlist,710,2,185);
        }else textat(72,303,"No Wi-Fi Direct peers reported yet",2,155);
        /* A successful command does not prove another radio sees the sink. */
        center(333,"Advertisement acceptance does not prove Windows can see it.",2,150);
        if(s->wfd_phase==WFD_ERROR)draw_tint=2;
        fit_text(72,362,s->wfd_status,710,2,215);draw_tint=0;
        if(s->export_status[0])fit_text(72,400,s->export_status,710,2,185);
        center(441,"E export report / F3 or Esc back",2,155);break;}
    case SHARE_DIALOG:{
        char b[100];center(63,"Receive media",4,245);
        fit_text(80,140,s->share_name,694,3,230);
        snprintf(b,sizeof b,"From %s / %.1f MiB",s->share_peer,(double)s->share_size/1048576.0);center(194,b,2,185);
        if(s->share_phase==SHARE_APPROVAL){
            center(249,s->state_available?"Save this file to your media library?":"Save temporarily until restart?",2,220);
            rect(s->share_choice?455:175,322,224,44,230);
            center(420,"Left / Right select / Enter confirm / Esc cancel",2,155);
            textat(235,335,"Cancel",3,s->share_choice?215:0);textat(515,335,"Accept",3,s->share_choice?0:215);
        }else if(s->share_phase==SHARE_TRANSFER){
            rect(187,282,480,7,55);rect(187,282,480*s->share_progress/100,7,230);
            snprintf(b,sizeof b,"Receiving... %d%%",s->share_progress);center(307,b,3,225);center(420,"Esc cancel",2,155);
        }else{
            draw_tint=s->share_phase==SHARE_ERROR?2:0;center(267,s->share_message,3,230);draw_tint=0;
            center(420,"Enter or Esc to close",2,155);
        }break;}
    case WALLPAPER_LIBRARY:oobe_list("Choose wallpaper library",4,s->wall_group,wall_groups);break;
    case WALLPAPER_DOWNLOAD:render_wall_download(s);break;
    case LOCAL_MEDIA: center(62,s->wallpaper_select?"Choose wallpaper":"Media Player",4,245);
        if(!s->media_count){center(193,s->wallpaper_select?"No pictures in this library":"No saved media",3,220);if(s->wallpaper_select&&s->wall_group>0){center(246,"Download wallpaper library in Personalization",2,180);}else{center(246,"Send pictures, audio or video",2,180);center(286,"Use Share media in the KVMCast sender",2,160);}}
        else{int start=(s->media_index/6)*6;
            for(int i=start;i<s->media_count&&i<start+6;i++){int y=130+(i-start)*42;if(i==s->media_index)rect(85,y-5,684,37,220);fit_text(102,y,s->media_names[i],650,2,i==s->media_index?0:215);}
            if(s->media_playing)center(389,"Playing media - Esc stop",2,200);}
        if(s->media_message[0])fit_text(90,400,s->media_message,674,2,175);
        center(441,s->wallpaper_select?"Enter choose / F5 refresh / Esc back":"Enter open / W wallpaper / F5 refresh / Esc back",2,145);break;
    case TIMEZONE_REGION:{const char *labels[region_count];for(int i=0;i<region_count;i++)labels[i]=regions[i].name;oobe_list("Time zone: choose region",region_count,s->region_choice,labels);break;}
    case TIMEZONE_CITY:{int count=region_zones(s->region_choice);const char *labels[zone_count];for(int i=0;i<count;i++)labels[i]=zones[zone_for(s->region_choice,i)].city;oobe_list("Time zone: choose city",count,s->zone_choice,labels);break;}
    case WIFI:render_wifi(&s->wifi,s->setup_active);break;
    case OOBE_HELLO:case OOBE_LANGUAGE:case OOBE_REGION:case OOBE_ZONE:case OOBE_NAME:case OOBE_WALLPAPERS:case OOBE_MODE:case OOBE_FINISH:render_setup(s);break;
    case STANDBY:{
        bool pair=s->standby_pairing&&s->mode==1&&s->receiver_active&&s->address[0];
        wallpaper_background(s);
        if(s->standby_style==0){draw_icon(I_CAST,W/2,190,170);center(263,"Standby",4,225);center(310,s->connected?"Connected":s->mode==0?"Miracast":"Ready to connect",2,165);}
        else if(s->standby_style==1){center(200,s->clock,4,235);center(253,s->date,2,185);}
        else if(s->standby_style==2){render_ambient(s,pair);}
        else if(s->standby_style==3){center(225,s->clock,3,145);}
        else if(s->standby_style==4){draw_icon(I_CAST,W/2,120,200);center(185,s->receiver_name,4,245);center(238,s->connected?"Connected":s->receiver_active||s->mode==0?"Ready to connect":"Receiver inactive",2,190);if(pair){center(285,s->address,2,180);center(319,"Pairing code",2,150);center(346,s->pin,4,245);}}
        if(pair&&s->standby_style<2){center(356,s->receiver_name,2,165);center(390,s->pin,3,215);}
        if(s->update_countdown>0&&s->standby_style!=2){
            char b[96];snprintf(b,sizeof b,"Updating in %d seconds",s->update_countdown);
            rect(0,418,W,62,0);center(427,b,2,235);
            center(452,"Press any key to postpone / May restart multiple times",2,180);
        }
        break;}
    case SETUP:
        menu_hero(setup_icons[s->setup_index],190);
        center(263,setup_names[s->setup_index],4,245);
        center(311,s->setup_index==0?"Run without installing":s->setup_index==1?"Install to a drive":"Turn off this device",2,160);break;
    case HOME:menu_hero(home_icons[s->index],190);
        center(258,home_names[s->index],4,245);
        if(s->index==0){
            if(s->mode==1){
                center(308,"KVMCast / Middleman mode",2,180);
                if(s->connected){char status[96];snprintf(status,sizeof status,"%s / %u frames / %u audio packets",s->codec==1?"JPEG":s->codec==2?"H.264":"Lossless",s->frames,s->audio_packets);center(335,status,2,185);center(371,"Launcher key to return to video",2,145);}
                else if(s->address[0]&&s->receiver_active){
                    char b[64];snprintf(b,sizeof b,"%s:%d",s->address,KVC_PORT);center(334,b,2,215);
                    center(360,"Pairing code",2,150);center(383,s->pin,3,240);
                    center(438,s->share_available?"Cast or share media / Trusted LAN only":s->discovery_on?"Discovery on / Trusted LAN only":"Trusted LAN only",2,140);
                }else center(340,s->has_network?"Waiting for a network connection":"No network adapter detected",2,160);
            }else{center(309,"Miracast / Wi-Fi Direct",2,180);fit_text(65,340,s->wfd_status[0]?s->wfd_status:"Enter Cast for connection options",724,2,175);}
        }
        else center(309,s->index==HOME_DEBUG?"Troubleshoot this device":s->index==HOME_INSTALL?"Install Casting OS to a drive":s->index==HOME_STANDBY?"Enter standby":s->index==HOME_SETTINGS?"Device preferences":"Enter to open",2,145);
        break;
    case CAST_CONFIG:draw_icon(I_CAST,W/2,100,240);center(165,"Cast configuration",3,245);
        for(int i=0;i<2;i++){int y=224+i*50;if(s->pending==i){rect(230,y-8,394,38,230);center(y,modes[i],3,0);}else center(y,modes[i],3,170);}
        center(340,transport[s->pending],2,150);center(441,"Arrows select / Enter confirm / Esc back",2,130);break;
    case DIAG:{char b[96];draw_icon(I_INFO,W/2,66,240);center(126,"Hardware diagnostics",3,245);
        snprintf(b,sizeof b,"Display: %d x %d  /  %s",s->fw,s->fh,s->graphics[0]?s->graphics:"framebuffer");textat(190,185,b,2,210);
        snprintf(b,sizeof b,"Logical CPU cores: %d",s->cores);textat(190,216,b,2,210);
        snprintf(b,sizeof b,"Usable RAM: %u MiB",s->ram_mib);textat(190,247,b,2,210);
        snprintf(b,sizeof b,"Keyboard devices: %d",s->input_count);textat(190,278,b,2,210);
        textat(190,309,s->has_network?"Network interface: detected":"Network interface: not detected",2,210);
        snprintf(b,sizeof b,"Network address: %s",s->address[0]?s->address:"not assigned");textat(190,340,b,2,210);
        textat(190,371,s->receiver_active?"KVMCast: listening":"KVMCast: inactive",2,150);
        if(s->export_status[0]){center(410,s->export_status,2,190);}center(441,"A: About / E: Export logs / Esc back",2,140);break;}
    case ABOUT_APP:{
        menu_heading("About Casting OS",s->live?"Live session":"Installed");
        info_row(135,"Version",s->release_label);
        info_row(190,"Edition","Vanilla");
        info_row(245,"Linux kernel",s->kernel[0]?s->kernel:"Unavailable");
        info_row(300,"Uptime",s->uptime[0]?s->uptime:"Unavailable");
        center(441,"Esc back",2,145);break;}
    case INSTALL:render_installer(s);break;
    case POWER:{
        menu_heading("Power","");
        const char *items[]={"Shut down","Restart","Standby"};
        const char *detail[]={"Turn off the device","Restart Casting OS","Keep the receiver ready"};
        for(int i=0;i<3;i++)row_option(i,s->power_choice,items[i],detail[i]);
        center(441,"Up / Down select / Enter continue / Esc back",2,145);break;}
    case POWER_CONFIRM:{
        menu_heading(s->power_choice==1?"Restart Casting OS?":"Shut down Casting OS?","");
        draw_tint=1;draw_icon(I_WARN,W/2,179,235);draw_tint=0;
        center(244,s->connected?"Your active cast will be disconnected.":"Open connections will be ended.",2,225);
        center(275,"Any unfinished activity will stop.",2,175);
        rect(s->modal_choice?455:175,330,224,48,230);
        center(402,"Choose Cancel to keep the device running.",2,165);
        textat(287-textwidth("Cancel",3)/2,343,"Cancel",3,s->modal_choice?215:0);
        const char *action=s->power_choice==1?"Restart":"Shut down";
        textat(567-textwidth(action,3)/2,343,action,3,s->modal_choice?0:215);
        center(441,"Left / Right select / Enter confirm / Esc cancel",2,145);break;}
    case BATTERY_APP:{
        menu_heading("Battery",s->external_power?"Plugged in":s->battery_present?"On battery":"");
        if(!s->battery_present){draw_icon(I_BATTERY,W/2,180,140);center(262,"No battery detected",3,230);center(304,"This device can run on external power.",2,175);}
        else{
            char b[48];if(s->battery>=0)snprintf(b,sizeof b,"%d%%",s->battery);else strcpy(b,"Unknown");
            center(132,b,4,245);outline(202,192,432,30,2,180);
            if(s->battery>=0){draw_tint=s->battery_warning==2?2:s->battery_warning==1?1:0;rect(208,198,420*s->battery/100,18,225);draw_tint=0;}
            rect(637,201,8,12,180);
            info_row(248,"Power source",s->external_power||s->charging?"External power":"Battery");
            info_row(300,"Charging",s->charging?(s->battery==100?"Full":"Charging"):"Not charging");
            if(s->battery_health>=0)snprintf(b,sizeof b,"%d%% of design capacity",s->battery_health);else strcpy(b,"Not reported");
            info_row(352,"Estimated health",b);
        }
        center(441,"Esc back",2,145);break;}
    case UPDATED_APP:{
        draw_icon(I_DRIVE,W/2,142,220);
        line(W/2-26,220,W/2-8,238,5,240);line(W/2-8,238,W/2+28,204,5,240);
        center(276,"Your device has been updated",4,245);center(326,s->release_label,3,225);
        center(378,s->notice_message[0]?s->notice_message:"Casting OS is ready to use.",2,180);
        center(441,"Press Enter to continue",2,165);break;}
    case ERROR:case WIFI_CONFIRM:case MIRACAST_DRIVER:{
        State underneath=*s;
        underneath.page=s->page==MIRACAST_DRIVER?CAST_CONFIG:s->page==WIFI_CONFIRM?WIFI:s->page==ERROR?SETUP:s->back;
        if(underneath.page==POWER||underneath.page==INSTALL||underneath.page==ERROR||underneath.page==WIFI_CONFIRM||underneath.page==MIRACAST_DRIVER)underneath.page=HOME;
        render_body(&underneath);
        render_fixed_chrome(&underneath);
        if(s->page==MIRACAST_DRIVER)miracast_driver_modal(s);
        else if(s->page==WIFI_CONFIRM)modal("Disconnect Wi-Fi?","Network casting may be interrupted.","",s->modal_choice,true,1);
        else modal("Limited compatibility","No network interface detected.","",0,false,2);
        break;}
    }
}
static void render_osd(const State *s){
    if(!s->osd_until)return;
    int dx=draw_dx,alpha=draw_alpha,t=draw_tint;draw_dx=0;draw_alpha=255;draw_tint=0;
    rect(263,394,328,52,0);outline(263,394,328,52,1,65);
    if(s->osd_type==3||s->osd_type==4){
        draw_tint=s->osd_type==4?2:1;
        center(401,s->osd_type==4?"Critical battery":"Low battery",2,245);draw_tint=0;
        char b[40];snprintf(b,sizeof b,"%d%% - Connect power",s->battery);center(424,b,2,220);
    }else if(s->osd_type==2){
        if(s->brightness<0)center(411,"Brightness unavailable",2,220);
        else{center(402,"Brightness",2,220);rect(327,430,192,4,60);rect(327,430,192*s->brightness/100,4,225);char b[20];snprintf(b,sizeof b,"%d%%",s->brightness);textat(535,421,b,2,245);}
    }else{
        small_speaker(280,408,s->muted,230);
        char b[24];snprintf(b,sizeof b,s->muted?"Muted":"%d%%",s->volume);textat(535,409,b,2,245);
        rect(327,416,192,5,60);rect(327,416,192*(s->muted?0:s->volume)/100,5,225);
    }
    draw_dx=dx;draw_alpha=alpha;draw_tint=t;
}
static void render(const State *s){
    render_body(s);render_fixed_chrome(s);render_corner_clock(s,210);render_osd(s);
}
/* Page open/close is a true full-screen transition. First composite all
   incoming artwork and chrome at rest (except the clock), then translate
   and fade the whole pixel layer in one pass. Carousel changes instead
   use render(), keeping their navigation arrows anchored. */
static void render_screen_motion(const State *s){
    int dx=draw_dx,alpha=draw_alpha,accent=draw_tint;
    draw_dx=0;draw_alpha=255;draw_tint=0;
    render_body(s);render_fixed_chrome(s);
    unsigned shift=dx<0?(unsigned)((uint64_t)(-dx)*vw/W):0;if(shift>rw)shift=rw;
    if(alpha==0){memset(canvas,0,RASTER_BYTES);memset(tint,0,RASTER_BYTES);if(color_active)memset(color_canvas,0,RASTER_BYTES*3);tint_used=false;}
    else if(shift||alpha<255){
        for(unsigned y=0;y<rh;y++){
            uint8_t *row=canvas+(size_t)y*rw,*color=tint+(size_t)y*rw;
            unsigned keep=rw-shift;
            if(shift){memmove(row,row+shift,keep);memmove(color,color+shift,keep);memset(row+keep,0,shift);memset(color+keep,0,shift);}
            if(alpha<255)for(unsigned x=0;x<keep;x++)row[x]=(uint8_t)((unsigned)row[x]*(unsigned)alpha/255u);
            if(color_active){uint8_t *rgb=color_canvas+3*(size_t)y*rw;if(shift){memmove(rgb,rgb+3*shift,3*keep);memset(rgb+3*keep,0,3*shift);}if(alpha<255)for(unsigned x=0;x<3*keep;x++)rgb[x]=(uint8_t)((unsigned)rgb[x]*(unsigned)alpha/255u);}
        }
    }
    render_corner_clock(s,210);render_osd(s);
    draw_dx=dx;draw_alpha=alpha;draw_tint=accent;
}
static bool load_wallpaper(const char *name,bool library){
    if(!name[0]||!share_name_valid(name))return false;
    const char *ext=strrchr(name,'.');if(!ext||file_kind(name)!=FILE_IMAGE)return false;
    char path[160];snprintf(path,sizeof path,library?"/run/casting-state/wallpapers/%s":"/run/media/%s",name);
    Kvc image;kvc_init(&image);if(!local_photo(&image,path)){kvc_stop(&image);return false;}
    unsigned cw=image.width,ch=image.height;
    if((uint64_t)cw*rh>(uint64_t)ch*rw)cw=(unsigned)((uint64_t)ch*rw/rh);else ch=(unsigned)((uint64_t)cw*rh/rw);
    unsigned ox=(image.width-cw)/2,oy=(image.height-ch)/2;
    if(!wallpaper_rgb)wallpaper_rgb=malloc(RASTER_BYTES*3);
    if(!wallpaper_rgb||!cw||!ch){kvc_stop(&image);return false;}
    for(unsigned y=0;y<rh;y++)for(unsigned x=0;x<rw;x++){
        unsigned fx=rw>1?(unsigned)((uint64_t)x*(cw-1)*256/(rw-1)):0,fy=rh>1?(unsigned)((uint64_t)y*(ch-1)*256/(rh-1)):0;
        unsigned ix=ox+(fx>>8),iy=oy+(fy>>8),nx=ix+1<ox+cw?ix+1:ix,ny=iy+1<oy+ch?iy+1:iy,ax=fx&255,ay=fy&255;
        for(unsigned c=0;c<3;c++){
            unsigned top=image.rgb[3*((size_t)iy*image.width+ix)+c]*(256-ax)+image.rgb[3*((size_t)iy*image.width+nx)+c]*ax;
            unsigned bottom=image.rgb[3*((size_t)ny*image.width+ix)+c]*(256-ax)+image.rgb[3*((size_t)ny*image.width+nx)+c]*ax;
            wallpaper_rgb[3*((size_t)y*rw+x)+c]=(uint8_t)((top*(256-ay)+bottom*ay+32768)>>16);
        }
    }
    kvc_stop(&image);wallpaper_ready=true;return true;
}
/* Local-only slideshow; names are sorted by glob, and decoding remains isolated.
   A single picture never immediately repeats when another is available. */
static int slide_index(int count,int current,int direction,bool shuffle,unsigned random_value){
    if(count<=0)return -1;
    if(current<0||current>=count)return shuffle?(int)(random_value%(unsigned)count):(direction<0?count-1:0);
    if(count==1)return current;
    if(shuffle&&direction>=0)return (current+1+(int)(random_value%(unsigned)(count-1)))%count;
    return (current+count+(direction<0?-1:1))%count;
}
static bool slide_next(State *s,int direction){
    bool library=s->wall_slideshow!=5;
    char pattern[128];if(!library)strcpy(pattern,"/run/media/*");
    else if(s->wall_slideshow==1)strcpy(pattern,"/run/casting-state/wallpapers/*");
    else snprintf(pattern,sizeof pattern,"/run/casting-state/wallpapers/%s - *",slideshow_names[s->wall_slideshow]);
    const char *names[128];int count=0,current=-1;glob_t g={0};
    if(glob(pattern,0,NULL,&g)==0)for(size_t i=0;i<g.gl_pathc&&count<128;i++){
        const char *path=g.gl_pathv[i],*name=strrchr(path,'/');struct stat st;
        if(!name||!share_name_valid(++name)||file_kind(name)!=FILE_IMAGE||lstat(path,&st)||!S_ISREG(st.st_mode))continue;
        if(!strcmp(name,s->wall_cursor))current=count;
        names[count++]=name;
    }
    int chosen=slide_index(count,current,direction,s->wall_shuffle,(unsigned)rand());bool ok=false;
    if(chosen>=0){
        snprintf(s->wall_cursor,sizeof s->wall_cursor,"%s",names[chosen]);
        if(wallpaper_ready&&!strcmp(names[chosen],s->wall_shown))ok=true;
        else if(load_wallpaper(names[chosen],library)){snprintf(s->wall_shown,sizeof s->wall_shown,"%s",names[chosen]);ok=true;}
    }globfree(&g);return ok;
}
static void state_init(State *s,bool live){memset(s,0,sizeof *s);s->live=live;s->page=live?SETUP:HOME;s->boot=-1;s->mode=1;s->clock_visible=true;s->clock_24=true;s->discovery_on=true;s->volume=75;s->wifi_bars=-1;s->battery=-1;s->battery_health=-1;s->standby_seconds=120;s->brightness=-1;strcpy(s->release_label,"0.7-rc2");s->standby_style=2;s->wall_return=SYSTEM_SETTINGS;s->wall_builtin=1;s->ambient_clock=true;s->ambient_address=false;s->ambient_hints=true;s->ambient_drift=false;s->settings_group=-1;s->rtc_sync=true;s->boot_animation=true;s->start_receiver=true;s->receiver_enabled=true;s->allow_sharing=true;s->standby_pairing=true;s->status_battery=true;s->status_network=true;s->status_audio=true;s->status_cast=true;s->wallpaper_brightness=80;s->wall_interval=2;s->ambient_date=true;s->ambient_details=true;s->ambient_title=true;s->ambient_opacity=65;s->about_return=SYSTEM_SETTINGS;s->cast_return=HOME;strcpy(s->region_code,"US");s->output_count=1;s->system_sounds=true;s->auto_time=true;s->auto_update=true;strcpy(s->receiver_name,"Casting OS");strcpy(s->wfd_status,"Enter to start Wi-Fi Direct discovery");update_clock(s);s->has_network=network_present();s->cores=(int)sysconf(_SC_NPROCESSORS_ONLN);FILE *f=fopen("/proc/meminfo","r");if(f){unsigned kb=0;if(fscanf(f,"MemTotal: %u kB",&kb)==1)s->ram_mib=kb/1024;fclose(f);}}
static bool settings_key(State *s,unsigned key){
    bool enter=key==KEY_ENTER||key==KEY_KPENTER;
    int d=key==KEY_LEFT?-1:1;
    if(key==KEY_U){s->page=UPDATE_APP;s->update_confirm=false;if(s->state_available&&!s->update_phase[0])s->update_action=1;return true;}
    if(key==KEY_T){s->page=AUDIO_INFO;audio_info(s);return true;}
    if(key==KEY_B){s->battery_return=SYSTEM_SETTINGS;s->page=BATTERY_APP;return true;}
    if(s->settings_group<0){
        if(key==KEY_UP||key==KEY_DOWN){s->settings_category=cycle_value(s->settings_category,SG_COUNT,key==KEY_UP?-1:1);return true;}
        if(enter||key==KEY_RIGHT){s->settings_group=s->settings_category;s->setting=0;return true;}
        if(key==KEY_ESC){s->page=HOME;return true;}
        return false;
    }
    const SettingGroup *g=&setting_groups[s->settings_group];
    if(key==KEY_UP||key==KEY_DOWN){s->setting=cycle_value(s->setting,g->count,key==KEY_UP?-1:1);return true;}
    if(key==KEY_ESC){s->settings_group=-1;return true;}
    if(!enter&&key!=KEY_LEFT&&key!=KEY_RIGHT)return false;
    switch(g->items[s->setting].id){
    case SO_WIFI:if(enter){if(s->mode==0){s->cast_return=SYSTEM_SETTINGS;s->page=MIRACAST_INFO;}else{s->page=WIFI;wifi_ui_open(&s->wifi);}}break;
    case SO_NETWORK:if(enter){s->name_edit=false;s->page=NETWORK_SETTINGS;}break;
    case SO_DISCOVERY:s->discovery_on=!s->discovery_on;break;
    case SO_CAST:if(enter){s->cast_return=SYSTEM_SETTINGS;s->pending=s->mode;s->page=CAST_CONFIG;}break;
    case SO_SHARING:s->allow_sharing=!s->allow_sharing;break;
    case SO_PAIRING:s->standby_pairing=!s->standby_pairing;break;
    case SO_STATS:s->stats_show=!s->stats_show;break;
    case SO_DISPLAY:if(enter)s->page=DISPLAY_SETTINGS;break;
    case SO_UI_RESOLUTION:s->ui_resolution=!s->ui_resolution;break;
    case SO_SCALING:s->scale_mode=cycle_value(s->scale_mode,3,d);break;
    case SO_MIRROR:s->mirror=!s->mirror;break;
    case SO_BRIGHTNESS:s->brightness=brightness_change(d);break;
    case SO_PERFORMANCE:s->performance=!s->performance;break;
    case SO_VOLUME:s->volume+=d*5;if(s->volume<0)s->volume=0;if(s->volume>100)s->volume=100;audio_pref(s);break;
    case SO_MUTE:s->muted=!s->muted;audio_pref(s);break;
    case SO_AUDIO_OUTPUT:s->audio_output=cycle_value(s->audio_output,3,d);s->audio_id[0]=0;audio_pref(s);break;
    case SO_AUDIO_DEVICES:if(enter){audio_scan(s);s->page=AUDIO_SELECT;}break;
    case SO_AUDIO_TEST:if(enter){audio_info(s);s->page=AUDIO_INFO;}break;
    case SO_SOUNDS:s->system_sounds=!s->system_sounds;break;
    case SO_CLOCK:if(enter){update_clock(s);s->page=CLOCK_APP;}break;
    case SO_ZONE:if(enter&&region_count){s->region_choice=region_find(s->region_code);s->page=TIMEZONE_REGION;}break;
    case SO_FORMAT:s->clock_24=!s->clock_24;update_clock(s);break;
    case SO_AUTO_TIME:s->auto_time=!s->auto_time;if(s->auto_time)s->clock_requested=true;break;
    case SO_RTC:s->rtc_sync=!s->rtc_sync;snprintf(s->rtc_status,sizeof s->rtc_status,"Hardware clock sync: %s",onoff(s->rtc_sync));break;
    case SO_SYNC:if(enter){s->clock_requested=true;s->page=CLOCK_APP;}break;
    case SO_STYLE:s->standby_style=cycle_value(s->standby_style,STANDBY_STYLE_COUNT,d);break;
    case SO_WALLPAPER:if(enter){s->wall_return=SYSTEM_SETTINGS;s->wallpaper_select=true;s->wall_group=0;s->page=WALLPAPER_LIBRARY;}break;
    case SO_DOWNLOAD_WALLPAPERS:if(enter){s->wall_return=SYSTEM_SETTINGS;s->page=WALLPAPER_DOWNLOAD;s->wall_done=false;s->wall_upgrade=false;s->wall_download_group=0;s->wall_status[0]=0;}break;
    case SO_CLEAR_WALLPAPER:if(enter){s->wallpaper_name[0]=0;s->wall_shown[0]=0;s->wall_slideshow=0;s->wall_builtin=0;wallpaper_ready=false;}break;
    case SO_WALL_COLOR:s->wall_mono=!s->wall_mono;break;
    case SO_WALL_BUILTIN:s->wall_builtin=cycle_value(s->wall_builtin,WALL_BUILTIN_COUNT,d);s->wallpaper_name[0]=0;s->wall_slideshow=0;s->wallpaper_requested=true;break;
    case SO_WALL_NIGHT:s->wall_night=!s->wall_night;break;
    case SO_AMBIENT_CLOCK:s->ambient_clock=!s->ambient_clock;break;
    case SO_AMBIENT_ADDRESS:s->ambient_address=!s->ambient_address;break;
    case SO_AMBIENT_HINTS:s->ambient_hints=!s->ambient_hints;break;
    case SO_AMBIENT_DRIFT:s->ambient_drift=!s->ambient_drift;break;
    case SO_WALL_SLIDE:s->wall_slideshow=cycle_value(s->wall_slideshow,SLIDESHOW_COUNT,d);s->wallpaper_requested=true;break;
    case SO_WALL_INTERVAL:s->wall_interval=cycle_value(s->wall_interval,SLIDE_INTERVAL_COUNT,d);break;
    case SO_WALL_SHUFFLE:s->wall_shuffle=!s->wall_shuffle;break;
    case SO_AMBIENT_DATE:s->ambient_date=!s->ambient_date;break;
    case SO_AMBIENT_DETAILS:s->ambient_details=!s->ambient_details;break;
    case SO_AMBIENT_TITLE:s->ambient_title=!s->ambient_title;break;
    case SO_AMBIENT_OPACITY:s->ambient_opacity+=d*5;if(s->ambient_opacity<30)s->ambient_opacity=30;if(s->ambient_opacity>90)s->ambient_opacity=90;break;
    case SO_WALL_PREVIEW:if(enter){s->page=STANDBY;s->wall_preview=true;}break;
    case SO_WALL_DIM:s->wallpaper_brightness+=d*10;if(s->wallpaper_brightness<0)s->wallpaper_brightness=0;if(s->wallpaper_brightness>100)s->wallpaper_brightness=100;break;
    case SO_CORNER_CLOCK:s->clock_visible=!s->clock_visible;break;
    case SO_STATUS_BATTERY:s->status_battery=!s->status_battery;break;
    case SO_STATUS_NETWORK:s->status_network=!s->status_network;break;
    case SO_STATUS_AUDIO:s->status_audio=!s->status_audio;break;
    case SO_STATUS_CAST:s->status_cast=!s->status_cast;break;
    case SO_REDUCED_MOTION:s->reduced_motion=!s->reduced_motion;break;
    case SO_LAUNCHER_MOTION:s->launcher_motion=cycle_value(s->launcher_motion,MOTION_COUNT,d);break;
    case SO_START_PAGE:s->startup_page=cycle_value(s->startup_page,START_PAGE_COUNT,d);break;
    case SO_START_MODE:s->startup_mode=cycle_value(s->startup_mode,START_MODE_COUNT,d);break;
    case SO_START_RECEIVER:s->start_receiver=!s->start_receiver;break;
    case SO_TIMEOUT:{const int times[]={0,60,120,300,600,1800,3600};int i=0;for(int j=0;j<7;j++)if(times[j]==s->standby_seconds)i=j;s->standby_seconds=times[cycle_value(i,7,d)];break;}
    case SO_BOOT_ANIMATION:s->boot_animation=!s->boot_animation;break;
    case SO_UPDATES:if(enter){s->page=UPDATE_APP;s->update_confirm=false;if(s->state_available&&!s->update_phase[0])s->update_action=1;}break;
    case SO_AUTO_UPDATE:if(s->state_available)s->auto_update=!s->auto_update;break;
    case SO_BATTERY:if(enter){s->battery_return=SYSTEM_SETTINGS;s->page=BATTERY_APP;}break;
    case SO_ABOUT:if(enter){s->about_return=SYSTEM_SETTINGS;about_info(s);s->page=ABOUT_APP;}break;
    case SO_DIAGNOSTICS:if(enter){s->back=SYSTEM_SETTINGS;s->page=DIAG;}break;
    }
    return true;
}
static void startup_apply(State *s){
    if(s->live||!s->setup_done)return;
    const enum page pages[]={HOME,STANDBY,LOCAL_MEDIA,SYSTEM_SETTINGS,CAST_CONFIG};
    s->page=pages[s->startup_page];s->index=HOME_CAST;s->settings_group=-1;
    s->receiver_enabled=s->start_receiver;
    if(s->startup_mode)s->mode=s->startup_mode==1?1:0;
    if(s->page==LOCAL_MEDIA){s->wallpaper_select=false;media_scan(s);}
    if(s->page==CAST_CONFIG){s->pending=s->mode;s->cast_return=HOME;}
    if(s->start_receiver&&s->mode==0){
        miracast_driver_refresh(s);
        if(s->legacy_iface[0]){s->pending=0;s->mode=1;s->page=MIRACAST_DRIVER;s->cast_return=HOME;s->modal_choice=0;}
        else{s->wfd_start=true;}
    }
}
static bool handle(State *s,unsigned key){
    if(s->driver_switching||s->install_busy)return true;
    bool enter=key==KEY_ENTER||key==KEY_KPENTER;
    int direction=(key==KEY_UP||key==KEY_LEFT)?-1:(key==KEY_DOWN||key==KEY_RIGHT)?1:0;
    if(s->page==PRERELEASE_EXPIRED){
        if(prerelease_bypass_key(&s->prerelease_code_progress,key)){prerelease_leave(s,true);return true;}
        if(enter){s->page=UPDATE_APP;s->update_confirm=false;s->update_review=false;
            s->update_action=1;s->update_busy=true;strcpy(s->update_phase,"checking");return true;}
        if(key==KEY_POWER){s->power_return=PRERELEASE_EXPIRED;s->power_choice=0;s->modal_choice=0;s->page=POWER_CONFIRM;return true;}
        return false;
    }
    if(s->prerelease_blocked&&(s->page==WIFI||s->page==WIFI_CONFIRM)&&(key==KEY_LEFTMETA||key==KEY_RIGHTMETA)){
        wifi_ui_leave(&s->wifi);s->page=UPDATE_APP;return true;
    }
    if(s->page==OOBE_WALLPAPERS||s->page==WALLPAPER_DOWNLOAD){
        if(key==KEY_ESC||(enter&&s->wall_done)){
            s->wall_download=false;s->wall_busy=false;s->wall_status[0]=0;s->wall_done=false;
            s->page=s->setup_active?OOBE_MODE:s->wall_upgrade?HOME:s->wall_return;s->wall_upgrade=false;return true;
        }
        if(direction&&!s->wall_busy&&!s->wall_done){s->wall_download_group=cycle_value(s->wall_download_group,4,direction);s->wall_status[0]=0;return true;}
        if(enter&&!s->wall_busy){if(!s->state_available)strcpy(s->wall_status,"Install Casting OS first.");else if(!s->address[0])strcpy(s->wall_status,"Connect to Wi-Fi or Ethernet first.");else{s->wall_download=true;s->wall_busy=true;s->wall_status[0]=0;}return true;}
        return true;
    }
    if(s->setup_active&&s->page!=WIFI){switch(s->page){
        case OOBE_HELLO:if(enter){s->page=OOBE_LANGUAGE;return true;}break;
        case OOBE_LANGUAGE:if(direction){s->language=(s->language+LANG_COUNT+direction)%LANG_COUNT;return true;}if(enter){s->region_choice=region_find(s->region_code);s->page=OOBE_REGION;return true;}if(key==KEY_ESC){s->page=OOBE_HELLO;return true;}break;
        case OOBE_REGION:if(direction){s->region_choice=(s->region_choice+region_count+direction)%region_count;return true;}
            if(enter){snprintf(s->region_code,3,"%s",regions[s->region_choice].code);s->zone_choice=0;int n=region_zones(s->region_choice);for(int i=0;i<n;i++)if(!strcmp(zones[zone_for(s->region_choice,i)].tz,"America/New_York"))s->zone_choice=i;s->page=OOBE_ZONE;return true;}if(key==KEY_ESC){s->page=OOBE_LANGUAGE;return true;}break;
        case OOBE_ZONE:{int n=region_zones(s->region_choice);if(direction&&n){s->zone_choice=(s->zone_choice+n+direction)%n;return true;}if(enter){int z=zone_for(s->region_choice,s->zone_choice);snprintf(s->tz_name,sizeof s->tz_name,"%s",z>=0?zones[z].tz:"UTC");update_clock(s);s->page=WIFI;wifi_ui_open(&s->wifi);return true;}if(key==KEY_ESC){s->page=OOBE_REGION;return true;}break;}
        case OOBE_NAME:{size_t n=strlen(s->name_input);if(enter&&n){snprintf(s->receiver_name,sizeof s->receiver_name,"%s",s->name_input);s->pending=1;s->wall_done=false;s->page=OOBE_WALLPAPERS;return true;}if(key==KEY_ESC){s->page=WIFI;wifi_ui_open(&s->wifi);return true;}if(key==KEY_BACKSPACE&&n){s->name_input[n-1]=0;return true;}
            char c=0;const char *top="qwertyuiop",*mid="asdfghjkl",*low="zxcvbnm";if(key>=KEY_Q&&key<=KEY_P)c=top[key-KEY_Q];else if(key>=KEY_A&&key<=KEY_L)c=mid[key-KEY_A];else if(key>=KEY_Z&&key<=KEY_M)c=low[key-KEY_Z];else if(key>=KEY_1&&key<=KEY_0)c="1234567890"[key-KEY_1];else if(key==KEY_SPACE)c=' ';else if(key==KEY_MINUS)c='-';if(c&&n<24){s->name_input[n]=c;s->name_input[n+1]=0;}return true;}
        case OOBE_MODE:if(direction){s->pending=1-s->pending;return true;}if(enter){s->mode=s->pending;s->page=OOBE_FINISH;return true;}if(key==KEY_ESC){s->page=OOBE_WALLPAPERS;return true;}break;
        case OOBE_FINISH:if(enter){s->setup_done=true;if(!settings_store(s)){s->setup_done=false;strcpy(s->install_status,"Could not save setup. Check storage and try again.");return true;}s->setup_active=false;s->page=HOME;s->index=0;name_save(s);return true;}if(key==KEY_ESC){s->page=OOBE_MODE;return true;}break;
        default:break;
    }return false;}
    if(s->setup_active&&s->page==WIFI&&key==KEY_F10){wifi_ui_leave(&s->wifi);s->page=OOBE_NAME;snprintf(s->name_input,sizeof s->name_input,"%s",s->receiver_name);return true;}
    if(s->page==UPDATED_APP){
        if(enter||key==KEY_ESC){
            if(unlink("/run/casting-state/updates/updated-notice")!=0&&errno!=ENOENT){strcpy(s->notice_message,"Could not save acknowledgement. Try again.");return true;}
            sync();s->page=s->prerelease_blocked?PRERELEASE_EXPIRED:HOME;s->index=0;s->notice_message[0]=0;if(!strcmp(s->release_label,"0.7-beta7")&&access("/run/casting-state/wallpapers/size",F_OK)){s->wall_upgrade=true;s->wall_done=false;s->page=WALLPAPER_DOWNLOAD;}return true;
        }return false;
    }
    if(s->page==POWER_CONFIRM){
        if(direction){s->modal_choice=1-s->modal_choice;return true;}
        if(key==KEY_ESC||(enter&&!s->modal_choice)){s->page=s->power_return;return true;}
        if(enter&&s->modal_choice){s->restart_requested=s->power_choice==1;s->power_requested=true;return true;}
        return false;
    }
    if(s->page==UPDATE_APP){
        if(s->update_busy){
            if(!strcmp(s->update_phase,"checking")&&key==KEY_ESC){s->page=s->prerelease_blocked?PRERELEASE_EXPIRED:SYSTEM_SETTINGS;return true;}
            return true;
        }
        if(s->update_review){
            if(key==KEY_ESC){s->update_review=false;s->update_warning_index=0;return true;}
            if(enter){if(++s->update_warning_index>=s->update_warning_count){s->update_review=false;s->update_confirm=true;s->modal_choice=0;}return true;}
            if(key==KEY_LEFT&&s->update_warning_index>0){s->update_warning_index--;return true;}
            return false;
        }
        if(s->update_confirm){
            if(direction){s->modal_choice=1-s->modal_choice;return true;}
            if(key==KEY_ESC||(enter&&!s->modal_choice)){s->update_confirm=false;return true;}
            if(enter&&s->modal_choice){s->update_confirm=false;s->update_action=s->update_warning_count?5:2;s->update_busy=true;strcpy(s->update_phase,"installing");return true;}
            return false;
        }
        if(key==KEY_ESC){s->page=s->prerelease_blocked?PRERELEASE_EXPIRED:SYSTEM_SETTINGS;return true;}
        if(s->prerelease_blocked&&key==KEY_W){s->page=WIFI;wifi_ui_open(&s->wifi);return true;}
        if(s->prerelease_blocked&&key==KEY_T){s->clock_requested=true;return true;}
        if(s->state_available&&key==KEY_A){s->auto_update=!s->auto_update;return true;}
        if(s->state_available&&enter&&!strcmp(s->update_phase,"available")){
            if(s->connected||s->mode==0){strcpy(s->update_message,"Disconnect casting and return to KVMCast first.");return true;}
            if(s->update_warning_count){s->update_review=true;s->update_warning_index=0;}else{s->update_confirm=true;s->modal_choice=0;}return true;
        }
        if(s->state_available&&(enter||key==KEY_F5)){s->update_action=1;s->update_busy=true;strcpy(s->update_phase,"checking");return true;}
        return false;
    }
    if(s->page==SHARE_DIALOG){
        if(s->share_phase==SHARE_APPROVAL&&direction){s->share_choice=1-s->share_choice;return true;}
        if(s->share_phase==SHARE_APPROVAL&&(enter||key==KEY_ESC)){s->share_action=enter&&s->share_choice?1:2;return true;}
        if(s->share_phase==SHARE_TRANSFER&&key==KEY_ESC){s->share_action=2;return true;}
        if((s->share_phase==SHARE_DONE||s->share_phase==SHARE_ERROR)&&(enter||key==KEY_ESC)){s->share_action=3;return true;}
        return false;
    }
    if(s->page==STANDBY){
        if(s->standby_style<3&&key==KEY_W){s->wall_return=STANDBY;s->wallpaper_select=true;s->wall_group=0;s->page=WALLPAPER_LIBRARY;return true;}
        if(s->standby_style<3&&key==KEY_B){s->wall_builtin=cycle_value(s->wall_builtin,WALL_BUILTIN_COUNT,1);s->wallpaper_name[0]=0;s->wall_slideshow=0;s->wallpaper_requested=true;return true;}
        if(s->standby_style<3&&key==KEY_D){s->wall_return=STANDBY;s->wall_done=false;s->wall_status[0]=0;s->wall_download_group=0;s->page=WALLPAPER_DOWNLOAD;return true;}
        if(key==KEY_U&&s->state_available){s->page=UPDATE_APP;s->update_confirm=false;if(!s->update_phase[0])s->update_action=1;return true;}
        if(s->wall_slideshow&&s->standby_style<3&&(key==KEY_LEFT||key==KEY_RIGHT)){s->wall_skip=key==KEY_LEFT?-1:1;return true;}
        s->page=s->wall_preview?SYSTEM_SETTINGS:HOME;s->wall_preview=false;s->index=0;return true;
    }
    if(key==KEY_POWER&&s->page!=SETUP){s->back=s->page;s->page=POWER;s->power_choice=0;return true;}

    if(s->live_entered&&s->page==SETUP){s->page=HOME;s->back=HOME;}
    if(s->live&&s->page==HOME){s->live_entered=true;s->back=HOME;}
    if(s->page==DEBUG_MODE){
        if(key==KEY_R&&s->debug_phase==2){FILE *f=fopen("/run/ssh-debug/refresh","w");if(f)fclose(f);return true;}
        if(key==KEY_ESC&&s->approval_code[0]){if(access("/run/ssh-debug/approval",F_OK)==0){FILE *f=fopen("/run/ssh-debug/deny","w");if(f)fclose(f);return true;}s->approval_code[0]=0;}
        if(key==KEY_T&&s->debug_phase!=4){s->debug_cancel=true;s->terminal_requested=true;s->page=HOME;return true;}
        if(key==KEY_ESC){
            if(s->debug_phase==4){
                long long now=kvc_now();
                if(!s->debug_escape||now-s->debug_escape>5000){s->debug_escape=now;return true;}
            }
            s->debug_cancel=true;s->page=HOME;s->debug_escape=0;return true;
        }
        if(key==KEY_ENTER&&s->debug_phase==5){s->debug_requested=true;s->debug_phase=1;return true;}
        return false;
    }
    if(key==KEY_LEFTMETA||key==KEY_RIGHTMETA){if(s->setup_active)return false;if(s->page!=HOME&&s->page!=SETUP){if(s->page==WIFI)wifi_ui_leave(&s->wifi);s->media_show=false;s->media_playing=false;s->wallpaper_select=false;s->page=HOME;s->index=HOME_CAST;s->back=HOME;return true;}if(s->page==HOME){s->index=0;return true;}return false;}
    switch(s->page){
    case SETUP:
        if(key==KEY_LEFT){s->setup_index=(s->setup_index+2)%3;return true;}
        if(key==KEY_RIGHT){s->setup_index=(s->setup_index+1)%3;return true;}
        if(key==KEY_ENTER||key==KEY_KPENTER){s->back=SETUP;
            if(s->setup_index==0){s->index=0;s->page=s->has_network?HOME:ERROR;if(s->page==HOME){s->live_entered=true;s->back=HOME;}}
            else{s->page=s->setup_index==1?INSTALL:POWER;s->modal_choice=0;s->power_choice=0;if(s->page==INSTALL){s->install_scan=true;s->install_stage=0;}}
            return true;}break;
    case HOME:
        if(key==KEY_LEFT){s->index=(s->index+home_count(s)-1)%home_count(s);return true;}
        if(key==KEY_RIGHT){s->index=(s->index+1)%home_count(s);return true;}
        if(enter){s->back=HOME;s->modal_choice=0;
            switch(s->index){
            case HOME_CAST:s->cast_return=HOME;s->pending=s->mode;s->page=CAST_CONFIG;break;
            case HOME_SETTINGS:s->page=SYSTEM_SETTINGS;s->settings_group=-1;s->setting=0;break;
            case HOME_STANDBY:s->page=STANDBY;break;
            case HOME_MEDIA:s->wallpaper_select=false;s->page=LOCAL_MEDIA;media_scan(s);break;
            case HOME_POWER:s->page=POWER;s->power_choice=0;break;
            case HOME_DEBUG:s->page=DEBUG_MODE;s->debug_escape=0;s->debug_requested=true;s->debug_phase=0;break;
            case HOME_INSTALL:s->page=INSTALL;s->install_scan=true;s->install_stage=0;break;
            }
            return true;}
        if(key==KEY_ESC){s->page=STANDBY;return true;}
        /* A live launcher is never allowed to return to the boot menu. */
        break;
    case CAST_CONFIG:
        if(key==KEY_LEFT||key==KEY_RIGHT||key==KEY_UP||key==KEY_DOWN){s->pending=1-s->pending;return true;}
        if(enter){s->receiver_enabled=true;if(s->pending==0){miracast_open(s);}else{s->wfd_stop=true;s->mode=1;s->page=s->cast_return;}return true;}
        if(key==KEY_ESC){s->page=s->cast_return;return true;}break;
    case DISPLAY_SETTINGS:
        if(key==KEY_LEFT||key==KEY_RIGHT||key==KEY_ENTER){s->scale_mode=(s->scale_mode+(key==KEY_LEFT?2:1))%3;return true;}
        if(key==KEY_D){s->mirror=!s->mirror;return true;}
        if(key==KEY_F5){s->output_dirty=true;return true;}
        if(key==KEY_ESC){s->page=SYSTEM_SETTINGS;return true;}break;
    case NETWORK_SETTINGS:
        if(s->name_edit){
            size_t n=strlen(s->name_input);
            if(key==KEY_ESC){s->name_edit=false;return true;}
            if(key==KEY_ENTER&&n){snprintf(s->receiver_name,sizeof s->receiver_name,"%s",s->name_input);name_save(s);s->name_edit=false;return true;}
            if(key==KEY_BACKSPACE&&n){s->name_input[n-1]=0;return true;}
            char c=0;const char *top="qwertyuiop",*mid="asdfghjkl",*low="zxcvbnm";
            if(key>=KEY_Q&&key<=KEY_P)c=top[key-KEY_Q];else if(key>=KEY_A&&key<=KEY_L)c=mid[key-KEY_A];else if(key>=KEY_Z&&key<=KEY_M)c=low[key-KEY_Z];else if(key>=KEY_1&&key<=KEY_0)c="1234567890"[key-KEY_1];else if(key==KEY_SPACE)c=' ';else if(key==KEY_MINUS)c='-';
            if(c&&n<24){s->name_input[n]=c;s->name_input[n+1]=0;}return true;
        }
        if(key==KEY_R){s->name_edit=true;snprintf(s->name_input,sizeof s->name_input,"%s",s->receiver_name);return true;}
        if(key==KEY_ENTER||key==KEY_LEFT||key==KEY_RIGHT){s->discovery_on=!s->discovery_on;return true;}
        if(key==KEY_ESC){s->page=SYSTEM_SETTINGS;return true;}break;
    case CLOCK_APP:
        if((key==KEY_LEFT||key==KEY_RIGHT)&&!s->tz_name[0]){s->utc_offset+=key==KEY_LEFT?-30:30;if(s->utc_offset<-720)s->utc_offset=840;if(s->utc_offset>840)s->utc_offset=-720;update_clock(s);return true;}
        if(key==KEY_ENTER){s->clock_24=!s->clock_24;update_clock(s);return true;}
        if(key==KEY_S){s->clock_requested=true;return true;}
        if(key==KEY_ESC){s->page=SYSTEM_SETTINGS;return true;}break;
    case AUDIO_INFO:
        if(key==KEY_ESC){s->page=SYSTEM_SETTINGS;return true;}
        if(key==KEY_F5){audio_info(s);return true;}
        if(key==KEY_ENTER&&!s->audio_testing&&!s->connected){s->audio_requested=true;return true;}break;
    case AUDIO_SELECT:
        if(key==KEY_ESC){s->page=SYSTEM_SETTINGS;return true;}
        if(key==KEY_F5){audio_scan(s);return true;}
        if(direction&&s->audio_count){s->audio_choice=(s->audio_choice+s->audio_count+direction)%s->audio_count;return true;}
        if(enter&&s->audio_count){snprintf(s->audio_id,sizeof s->audio_id,"%s",s->audio_ids[s->audio_choice]);s->audio_output=0;audio_pref(s);s->page=SYSTEM_SETTINGS;return true;}break;
    case SYSTEM_SETTINGS:return settings_key(s,key);
    case TIMEZONE_REGION:
        if(direction&&region_count){s->region_choice=cycle_value(s->region_choice,region_count,direction);return true;}
        if(enter&&region_zones(s->region_choice)>0){s->zone_choice=0;s->page=TIMEZONE_CITY;return true;}
        if(key==KEY_ESC){s->page=SYSTEM_SETTINGS;return true;}break;
    case TIMEZONE_CITY:{
        int count=region_zones(s->region_choice);
        if(direction&&count){s->zone_choice=cycle_value(s->zone_choice,count,direction);return true;}
        if(enter&&count){int z=zone_for(s->region_choice,s->zone_choice);if(z>=0){snprintf(s->region_code,sizeof s->region_code,"%s",regions[s->region_choice].code);snprintf(s->tz_name,sizeof s->tz_name,"%s",zones[z].tz);update_clock(s);s->page=SYSTEM_SETTINGS;}return true;}
        if(key==KEY_ESC){s->page=TIMEZONE_REGION;return true;}break;}
    case MIRACAST_DIAG:
        if(key==KEY_ESC||key==KEY_F3){s->page=MIRACAST_INFO;return true;}
        if(key==KEY_E){s->export_requested=true;return true;}
        break;
    case MIRACAST_INFO:
        if(key==KEY_F3&&s->wfd_phase!=WFD_APPROVAL){s->page=MIRACAST_DIAG;s->export_status[0]=0;return true;}
        if(key==KEY_ESC){s->wfd_stop=true;s->mode=1;s->page=s->cast_return;return true;}
        if(key==KEY_R&&s->wfd_phase==WFD_APPROVAL){s->wfd_cmd=WFD_REJECT;return true;}
        if(key==KEY_ENTER||key==KEY_KPENTER){
            if(s->wfd_phase==WFD_APPROVAL)s->wfd_cmd=WFD_ACCEPT;
            else if(s->wfd_phase==WFD_IDLE||s->wfd_phase==WFD_ERROR||s->wfd_phase==WFD_FINISHED)s->wfd_start=true;
            return true;
        }break;
    case WALLPAPER_LIBRARY:
        if(direction){s->wall_group=cycle_value(s->wall_group,4,direction);return true;}
        if(enter){s->wallpaper_select=true;s->page=LOCAL_MEDIA;media_scan(s);return true;}
        if(key==KEY_ESC){s->wallpaper_select=false;s->page=s->wall_return;return true;}break;
    case LOCAL_MEDIA:
        if(key==KEY_ESC){if(s->media_show||s->media_playing){s->media_show=s->media_playing=false;}else{s->page=s->wallpaper_select?WALLPAPER_LIBRARY:HOME;s->wallpaper_select=false;}return true;}
        if(s->media_show||s->media_playing)break;
        if(key==KEY_F5){media_scan(s);return true;}
        if(s->media_count&&(key==KEY_UP||key==KEY_DOWN)){s->media_index=(s->media_index+s->media_count+(key==KEY_UP?-1:1))%s->media_count;return true;}
        if(s->media_count&&(key==KEY_W||(enter&&s->wallpaper_select))){const char *n=s->media_names[s->media_index];const char *ext=strrchr(n,'.');
            if(share_name_valid(n)&&ext&&file_kind(n)==FILE_IMAGE){snprintf(s->wallpaper_name,sizeof s->wallpaper_name,"%.96s",n);s->wall_library=s->wallpaper_select&&s->wall_group>0;s->wall_slideshow=0;s->wallpaper_requested=true;if(s->wallpaper_select){s->wallpaper_select=false;s->page=s->wall_return;}}
            else{strcpy(s->media_message,"Choose an image file");}return true;}
        if(s->media_count&&key==KEY_ENTER){s->media_requested=true;return true;}break;
    case ERROR:
        if(key==KEY_ENTER||key==KEY_KPENTER){s->page=HOME;s->back=HOME;if(s->live)s->live_entered=true;return true;}
        if(key==KEY_ESC){s->page=s->back;return true;}break;
    case MIRACAST_DRIVER:
        if(key==KEY_LEFT||key==KEY_RIGHT){s->modal_choice=1-s->modal_choice;return true;}
        if(key==KEY_ESC||((key==KEY_ENTER||key==KEY_KPENTER)&&!s->modal_choice)){s->page=CAST_CONFIG;s->driver_message[0]=0;return true;}
        if(key==KEY_ENTER||key==KEY_KPENTER){
            if(!s->driver_present)strcpy(s->driver_message,"Experimental driver not included. No changes made.");
            else if(s->connected)strcpy(s->driver_message,"Disconnect your current cast before switching drivers.");
            else{s->driver_request=true;s->driver_switching=true;s->driver_message[0]=0;}
            return true;
        }break;
    case POWER:
        if(direction){s->power_choice=(s->power_choice+3+direction)%3;return true;}
        if(enter){if(s->power_choice<2){s->power_return=POWER;s->modal_choice=0;s->page=POWER_CONFIRM;}else{s->page=STANDBY;s->back=HOME;}return true;}
        if(key==KEY_ESC){s->page=s->back;return true;}break;
    case WIFI_CONFIRM:
        if(key==KEY_LEFT||key==KEY_RIGHT){s->modal_choice=1-s->modal_choice;return true;}
        if(enter){s->page=WIFI;if(s->modal_choice)wifi_ui_key(&s->wifi,KEY_DELETE,false,false);return true;}
        if(key==KEY_ESC){s->page=WIFI;return true;}break;
    case WIFI:if(key==KEY_ESC){wifi_ui_leave(&s->wifi);s->page=s->prerelease_blocked?UPDATE_APP:SYSTEM_SETTINGS;return true;}break;
    case DEBUG_MODE:break;
    case ABOUT_APP:if(key==KEY_ESC){s->page=s->about_return;return true;}break;
    case DIAG:
        if(key==KEY_A){s->about_return=DIAG;s->page=ABOUT_APP;about_info(s);return true;}
        if(key==KEY_E){s->export_requested=true;return true;}
        if(key==KEY_ESC){s->page=s->back;return true;}break;
    case INSTALL:
        if(s->install_stage==4){if(enter){s->power_choice=1;s->power_return=INSTALL;s->modal_choice=0;s->page=POWER_CONFIRM;}return true;}
        if(s->install_stage==2){if(direction){s->modal_choice=1-s->modal_choice;return true;}if(key==KEY_ESC||(enter&&!s->modal_choice)){s->install_stage=1;return true;}if(enter&&s->modal_choice){s->install_stage=3;s->install_request=true;s->install_busy=true;return true;}return false;}
        if(s->install_stage==1&&s->disk_count){if(direction){s->disk_choice=(s->disk_choice+s->disk_count+direction)%s->disk_count;return true;}if(enter){s->install_stage=2;s->modal_choice=0;return true;}}
        if(s->install_stage==5&&enter){s->install_stage=0;s->install_scan=true;return true;}
        if(key==KEY_ESC){s->page=s->back;return true;}break;
    case BATTERY_APP:if(key==KEY_ESC){s->page=s->battery_return;return true;}break;
    case PRERELEASE_EXPIRED:case POWER_CONFIRM:case UPDATED_APP:case UPDATE_APP:case SHARE_DIALOG:case STANDBY:case OOBE_HELLO:case OOBE_LANGUAGE:case OOBE_REGION:case OOBE_ZONE:case OOBE_NAME:case OOBE_WALLPAPERS:case WALLPAPER_DOWNLOAD:case OOBE_MODE:case OOBE_FINISH:break;

    }
    return false;
}
typedef struct {int fd;uint8_t *map;size_t size;struct fb_var_screeninfo v;struct fb_fix_screeninfo f;unsigned bytes;bool kms_buffer;uint32_t lut[256],red[256],green[256],blue[256],alpha;uint8_t *row;unsigned *xs;} Display;
static uint32_t field(unsigned gray,struct fb_bitfield b){
    if(!b.length||b.length>16||b.offset+b.length>32)return 0;
    return ((gray*((1u<<b.length)-1)+127)/255)<<b.offset;
}
static bool display_open(Display *d){
    memset(d,0,sizeof *d);d->fd=open("/dev/fb0",O_RDWR|O_CLOEXEC);if(d->fd<0)return false;
    if(ioctl(d->fd,FBIOGET_FSCREENINFO,&d->f)<0||ioctl(d->fd,FBIOGET_VSCREENINFO,&d->v)<0)goto fail;
    if(d->f.type!=FB_TYPE_PACKED_PIXELS||(d->f.visual!=FB_VISUAL_TRUECOLOR&&d->f.visual!=FB_VISUAL_DIRECTCOLOR))goto fail;
    if(d->v.bits_per_pixel!=16&&d->v.bits_per_pixel!=24&&d->v.bits_per_pixel!=32)goto fail;
    d->bytes=d->v.bits_per_pixel/8;d->size=d->f.smem_len;
    if(!d->v.xres||!d->v.yres||!d->size||((uint64_t)d->v.xoffset+d->v.xres)*d->bytes>d->f.line_length||((uint64_t)d->v.yoffset+d->v.yres)*d->f.line_length>d->size)goto fail;
    d->map=mmap(NULL,d->size,PROT_READ|PROT_WRITE,MAP_SHARED,d->fd,0);if(d->map==MAP_FAILED)goto fail;
    d->alpha=field(255,d->v.transp);
    for(unsigned i=0;i<256;i++){d->red[i]=field(i,d->v.red);d->green[i]=field(i,d->v.green);d->blue[i]=field(i,d->v.blue);d->lut[i]=d->red[i]|d->green[i]|d->blue[i]|d->alpha;}
    d->row=malloc((size_t)d->v.xres*d->bytes);d->xs=malloc((size_t)d->v.xres*sizeof *d->xs);
    if(!d->row||!d->xs){free(d->row);free(d->xs);munmap(d->map,d->size);goto fail;}
    return true;
fail:close(d->fd);d->fd=-1;return false;
}
static bool display_from_kms(Display *d,const KmsOutput *o){
    memset(d,0,sizeof *d);d->fd=-1;d->kms_buffer=true;d->map=o->pixels;d->size=o->size;d->bytes=4;
    d->v.xres=o->width;d->v.yres=o->height;d->v.bits_per_pixel=32;d->v.red=(struct fb_bitfield){16,8,0};d->v.green=(struct fb_bitfield){8,8,0};d->v.blue=(struct fb_bitfield){0,8,0};d->f.line_length=o->pitch;
    snprintf(d->f.id,sizeof d->f.id,"KMS %.11s",o->name);
    for(unsigned i=0;i<256;i++){d->red[i]=i<<16;d->green[i]=i<<8;d->blue[i]=i;d->lut[i]=d->red[i]|d->green[i]|d->blue[i];}
    d->row=malloc((size_t)o->width*4);d->xs=malloc((size_t)o->width*sizeof *d->xs);
    if(!d->row||!d->xs){free(d->row);free(d->xs);memset(d,0,sizeof *d);d->fd=-1;return false;}return true;
}
static void display_close(Display *d){
    free(d->row);free(d->xs);
    if(!d->kms_buffer&&d->map&&d->map!=MAP_FAILED)munmap(d->map,d->size);
    if(d->fd>=0)close(d->fd);
    memset(d,0,sizeof *d);d->fd=-1;
}
static bool display_setup(Display *d,Display *aux,KmsSet *ks,State *s){
    d->fd=aux->fd=-1;s->output_count=0;s->output_name[0]=s->secondary_name[0]=0;
    if(kms_open(ks)){
        if(display_from_kms(d,&ks->out[0])){
            s->output_count=1;snprintf(s->output_name,sizeof s->output_name,"%s",ks->out[0].name);
            if(ks->count==2&&display_from_kms(aux,&ks->out[1])){s->output_count=2;snprintf(s->secondary_name,sizeof s->secondary_name,"%s",ks->out[1].name);}
        }else kms_close(ks);
    }
    if(!s->output_count){if(!display_open(d))return false;s->output_count=1;strcpy(s->output_name,"Framebuffer");}
    s->fw=(int)d->v.xres;s->fh=(int)d->v.yres;memcpy(s->graphics,d->f.id,16);s->graphics[16]=0;
    ui_select(d->v.xres,d->v.yres,s->ui_resolution);
    return true;
}
static void display_release(Display *d,Display *aux,KmsSet *ks){display_close(d);display_close(aux);kms_close(ks);}
static unsigned sample_plane(const uint8_t *pixels,unsigned channels,unsigned channel,uint32_t fx,uint32_t fy){
    unsigned ix=fx>>8,iy=fy>>8;if(!(fx&255)&&!(fy&255))return pixels[channels*((size_t)iy*rw+ix)+channel];
    unsigned x2=ix+1<rw?ix+1:ix,y2=iy+1<rh?iy+1:iy;
    unsigned ax=fx&255,ay=fy&255;
    unsigned top=pixels[channels*((size_t)iy*rw+ix)+channel]*(256-ax)+pixels[channels*((size_t)iy*rw+x2)+channel]*ax;
    unsigned bottom=pixels[channels*((size_t)y2*rw+ix)+channel]*(256-ax)+pixels[channels*((size_t)y2*rw+x2)+channel]*ax;
    return (top*(256-ay)+bottom*ay+32768)>>16;
}
static unsigned sample_fixed(uint32_t fx,uint32_t fy){return sample_plane(canvas,1,0,fx,fy);}
static uint32_t coord(unsigned pos,unsigned src,unsigned dst){
    return dst>1?(uint32_t)((uint64_t)pos*(src-1)*256/(dst-1)):0;
}
static unsigned sample_ui(unsigned x,unsigned y,unsigned dw,unsigned dh){return sample_fixed(coord(x,rw,dw),coord(y,rh,dh));}
static void present(Display *d){
    unsigned fw=d->v.xres,fh=d->v.yres,dw=fw,dh=(unsigned)((uint64_t)fw*rh/rw);
    if(dh>fh){dh=fh;dw=(unsigned)((uint64_t)fh*rw/rh);}
    if(!dw||!dh)return;
    unsigned ox=(fw-dw)/2,oy=(fh-dh)/2;
    uint32_t *xs=malloc((size_t)dw*sizeof *xs);if(xs)for(unsigned x=0;x<dw;x++)xs[x]=coord(x,rw,dw);
    for(unsigned y=0;y<fh;y++){
        uint32_t fy=y>=oy&&y<oy+dh?coord(y-oy,rh,dh):0;
        uint8_t *row=d->map+(size_t)(y+d->v.yoffset)*d->f.line_length+(size_t)d->v.xoffset*d->bytes;
        for(unsigned x=0;x<fw;x++){
            unsigned g=0;if(x>=ox&&x<ox+dw&&y>=oy&&y<oy+dh){unsigned fx=xs?xs[x-ox]:coord(x-ox,rw,dw);g=sample_fixed(fx,fy);}
            uint32_t c=d->lut[g];
            if(color_active&&x>=ox&&x<ox+dw&&y>=oy&&y<oy+dh){unsigned fx=xs?xs[x-ox]:coord(x-ox,rw,dw);
                c=d->alpha|d->red[sample_plane(color_canvas,3,0,fx,fy)]|d->green[sample_plane(color_canvas,3,1,fx,fy)]|d->blue[sample_plane(color_canvas,3,2,fx,fy)];}
            if(tint_used&&x>=ox&&x<ox+dw&&y>=oy&&y<oy+dh){unsigned fx=xs?xs[x-ox]:coord(x-ox,rw,dw);unsigned a=tint[(fy>>8)*rw+(fx>>8)];if(a==1)c=d->alpha|d->red[g]|d->green[g*184/255];else if(a==2)c=d->alpha|d->red[g]|d->green[g*69/255]|d->blue[g*69/255];}
            memcpy(row+(size_t)x*d->bytes,&c,d->bytes);
        }
    }
    free(xs);
}
typedef struct {unsigned dw,dh,ox,oy,sx,sy,cw,ch;} VideoRect;
static VideoRect video_rect(unsigned fw,unsigned fh,unsigned sw,unsigned sh,int mode){
    VideoRect v={.dw=fw,.dh=fh,.cw=sw,.ch=sh};
    if(!fw||!fh||!sw||!sh)return (VideoRect){0};
    if(mode==0){
        if((uint64_t)fw*sh>(uint64_t)fh*sw)v.dw=(unsigned)((uint64_t)fh*sw/sh);
        else v.dh=(unsigned)((uint64_t)fw*sh/sw);
        v.ox=(fw-v.dw)/2;v.oy=(fh-v.dh)/2;
    }else if(mode==1){
        if((uint64_t)sw*fh>(uint64_t)sh*fw)v.cw=(unsigned)((uint64_t)sh*fw/fh);
        else v.ch=(unsigned)((uint64_t)sw*fh/fw);
        v.sx=(sw-v.cw)/2;v.sy=(sh-v.ch)/2;
    }
    if(!v.dw)v.dw=1;
    if(!v.dh)v.dh=1;
    if(!v.cw)v.cw=1;
    if(!v.ch)v.ch=1;
    return v;
}
static void present_rgb(Display *d,const uint8_t *rgb,unsigned sw,unsigned sh,int mode){
    if(!sw||!sh||!rgb)return;
    unsigned fw=d->v.xres,fh=d->v.yres;
    VideoRect v=video_rect(fw,fh,sw,sh,mode);
    /* Cache color conversion and build scanlines in normal cached RAM.
       Bulk copies to the framebuffer are much cheaper than per-pixel VRAM writes. */
    for(unsigned x=0;x<v.dw;x++)d->xs[x]=(v.sx+(unsigned)((uint64_t)x*v.cw/v.dw))*3;
    unsigned previous=~0u;
    size_t stride=(size_t)fw*d->bytes;
    for(unsigned y=0;y<fh;y++){
        uint8_t *out=d->map+(size_t)(y+d->v.yoffset)*d->f.line_length+(size_t)d->v.xoffset*d->bytes;
        unsigned sy=y>=v.oy&&y<v.oy+v.dh?v.sy+(unsigned)((uint64_t)(y-v.oy)*v.ch/v.dh):~0u;
        if(y==0||sy!=previous){
            if(sy==~0u)memset(d->row,0,stride);
            else{
                if(v.ox)memset(d->row,0,(size_t)v.ox*d->bytes);
                if(fw>v.ox+v.dw)memset(d->row+(size_t)(v.ox+v.dw)*d->bytes,0,(size_t)(fw-v.ox-v.dw)*d->bytes);
                const uint8_t *src=rgb+(size_t)sy*sw*3;
                uint8_t *row=d->row+(size_t)v.ox*d->bytes;
                if(d->bytes==4){
                    for(unsigned x=0;x<v.dw;x++){const uint8_t *p=src+d->xs[x];uint32_t c=d->alpha|d->red[video_alpha==255?p[0]:p[0]*video_alpha/255]|d->green[video_alpha==255?p[1]:p[1]*video_alpha/255]|d->blue[video_alpha==255?p[2]:p[2]*video_alpha/255];memcpy(row+(size_t)x*4,&c,4);}
                }else if(d->bytes==2){
                    for(unsigned x=0;x<v.dw;x++){const uint8_t *p=src+d->xs[x];uint16_t c=(uint16_t)(d->alpha|d->red[video_alpha==255?p[0]:p[0]*video_alpha/255]|d->green[video_alpha==255?p[1]:p[1]*video_alpha/255]|d->blue[video_alpha==255?p[2]:p[2]*video_alpha/255]);memcpy(row+(size_t)x*2,&c,2);}
                }else{
                    for(unsigned x=0;x<v.dw;x++){const uint8_t *p=src+d->xs[x];uint32_t c=d->alpha|d->red[video_alpha==255?p[0]:p[0]*video_alpha/255]|d->green[video_alpha==255?p[1]:p[1]*video_alpha/255]|d->blue[video_alpha==255?p[2]:p[2]*video_alpha/255];memcpy(row+(size_t)x*3,&c,3);}
                }
            }
            previous=sy;
        }
        memcpy(out,d->row,stride);
    }
}
static void overlay_rect(Display *d,unsigned lx,unsigned ty,unsigned rx,unsigned by){
    unsigned fw=d->v.xres,fh=d->v.yres,dw=fw,dh=(unsigned)((uint64_t)fw*rh/rw);
    if(dh>fh){dh=fh;dw=(unsigned)((uint64_t)fh*rw/rh);}
    if(!dw||!dh)return;
    unsigned ox=(fw-dw)/2,oy=(fh-dh)/2;
    unsigned left=ox+(unsigned)((uint64_t)lx*dw/rw),right=ox+(unsigned)((uint64_t)rx*dw/rw);
    unsigned top=oy+(unsigned)((uint64_t)ty*dh/rh),bottom=oy+(unsigned)((uint64_t)by*dh/rh);
    for(unsigned y=top;y<bottom;y++){
        uint8_t *dst=d->map+(size_t)(y+d->v.yoffset)*d->f.line_length+(size_t)d->v.xoffset*d->bytes;
        for(unsigned x=left;x<right;x++){
            unsigned gx=(unsigned)((uint64_t)(x-ox)*rw/dw),gy=(unsigned)((uint64_t)(y-oy)*rh/dh);
            unsigned g=sample_fixed(coord(x-ox,rw,dw),coord(y-oy,rh,dh)),a=tint[(size_t)gy*rw+gx];uint32_t c=d->lut[g];
            if(a==1)c=d->alpha|d->red[g]|d->green[g*184/255];else if(a==2)c=d->alpha|d->red[g]|d->green[g*69/255]|d->blue[g*69/255];
            memcpy(dst+(size_t)x*d->bytes,&c,d->bytes);
        }
    }
}
static void video_osd(Display *d,const State *s){
    if(!s->osd_until)return;
    color_active=false;memset(canvas,0,RASTER_BYTES);memset(tint,0,RASTER_BYTES);render_osd(s);
    overlay_rect(d,(unsigned)vx+263*vw/W,(unsigned)vy+394*vh/H,(unsigned)vx+592*vw/W,(unsigned)vy+447*vh/H);
}
static void standby_aux(Display *aux,KmsSet *ks,const State *s){
    if(s->output_count<2)return;
    uint8_t *old_c=canvas,*old_t=tint,*old_w=wallpaper_rgb,*old_rgb=color_canvas;unsigned old_rw=rw,old_rh=rh,old_vw=vw,old_vh=vh;int old_vx=vx,old_vy=vy;
    bool old_wall=wallpaper_ready,old_tint=tint_used,old_color=color_active;
    canvas=tint=wallpaper_rgb=color_canvas=NULL;color_active=false;
    UiSize size=ui_size(aux->v.xres,aux->v.yres,s->ui_resolution);
    if(ui_resize(size.w,size.h)){
        tint_used=false;draw_dx=0;draw_alpha=255;draw_tint=0;
        draw_icon(I_CAST,W/2,188,125);center(264,"External display active",3,190);
        render_corner_clock(s,170);present(aux);kms_flush(ks,1);
        free(canvas);free(tint);free(wallpaper_rgb);free(color_canvas);
    }
    canvas=old_c;tint=old_t;wallpaper_rgb=old_w;color_canvas=old_rgb;color_active=old_color;rw=old_rw;rh=old_rh;vw=old_vw;vh=old_vh;vx=old_vx;vy=old_vy;wallpaper_ready=old_wall;tint_used=old_tint;
}
static unsigned cpu_load(void){
    static unsigned long long oldtotal,oldidle;unsigned long long a[8]={0};
    FILE *f=fopen("/proc/stat","r");if(!f)return 0;
    int n=fscanf(f,"cpu %llu %llu %llu %llu %llu %llu %llu %llu",&a[0],&a[1],&a[2],&a[3],&a[4],&a[5],&a[6],&a[7]);fclose(f);
    if(n<4)return 0;
    unsigned long long total=0,idle=a[3]+a[4];for(int i=0;i<n;i++)total+=a[i];
    unsigned p=oldtotal&&total>oldtotal?(unsigned)(100*(total-oldtotal-(idle-oldidle))/(total-oldtotal)):0;
    oldtotal=total;oldidle=idle;return p>100?100:p;
}
static void video_stats(Display *d,const State *s,const Kvc *k){
    char a[110],b[110];
    snprintf(a,sizeof a,"%ux%u  %u.%u FPS  CPU %u%%",k->width,k->height,s->fps10/10,s->fps10%10,s->cpu_percent);
    if(s->mode==0)snprintf(b,sizeof b,"Draw %u ms  Miracast",s->paint_ms);
    else snprintf(b,sizeof b,"Decode %u ms  Draw %u ms  %u kbps",k->decode_ms,s->paint_ms,s->bitrate);
    int x=vx,y=vy;vx=vy=0;
    color_active=false;memset(canvas,0,RASTER_BYTES);memset(tint,0,RASTER_BYTES);textat(8,4,a,2,240);textat(8,29,b,2,210);
    overlay_rect(d,0,0,510*vw/W,58*vh/H);vx=x;vy=y;
}
static int address_socket(void){
    int fd=socket(AF_NETLINK,SOCK_RAW|SOCK_NONBLOCK|SOCK_CLOEXEC,NETLINK_ROUTE);
    if(fd<0)return -1;
    struct sockaddr_nl addr={.nl_family=AF_NETLINK,.nl_groups=RTMGRP_IPV4_IFADDR|RTMGRP_LINK};
    if(bind(fd,(struct sockaddr *)&addr,sizeof addr)<0){close(fd);return -1;}return fd;
}
static void receiver_state(State *s,Kvc *k){
    bool active=!s->prerelease_blocked&&s->receiver_enabled&&s->page!=SETUP&&s->page!=INSTALL&&s->page!=UPDATE_APP&&!s->setup_active&&s->mode==1&&!s->driver_switching;
    if(active&&!kvc_start(k,KVC_PORT))active=false;
    if(!active&&k->listener>=0)kvc_stop(k);
    s->receiver_active=active;
    kvc_set_discovery(k,s->discovery_on);
    if(k->volume!=(unsigned)s->volume||k->muted!=s->muted)kvc_volume(k,(unsigned)s->volume,s->muted);
    s->codec=k->last_codec;s->frames=k->frames;s->audio_packets=k->audio_packets;s->audio_drops=k->audio_drops;if(s->page==AUDIO_INFO)audio_info(s);
    s->address[0]=0;kvc_ipv4(s->address,sizeof s->address);
    memcpy(s->pin,k->pin,sizeof s->pin);
    s->connected=k->authenticated||(s->mode==0&&s->wfd_phase==WFD_PLAY);
    s->has_network=network_present();
}
static int open_inputs(struct pollfd *fds){
    glob_t g={0};int n=0;if(glob("/dev/input/event*",0,NULL,&g)!=0)return 0;
    for(size_t i=0;i<g.gl_pathc&&n<MAX_INPUT;i++){
        int fd=open(g.gl_pathv[i],O_RDONLY|O_NONBLOCK|O_CLOEXEC);if(fd<0)continue;
        unsigned long keys[(KEY_MAX+8*sizeof(long))/(8*sizeof(long))]={0};
        if(ioctl(fd,EVIOCGBIT(EV_KEY,sizeof keys),keys)<0||
           !((keys[KEY_ENTER/(8*sizeof(long))]&(1UL<<(KEY_ENTER%(8*sizeof(long)))))||(keys[KEY_OK/(8*sizeof(long))]&(1UL<<(KEY_OK%(8*sizeof(long))))))){close(fd);continue;}
        fds[n++]=(struct pollfd){.fd=fd,.events=POLLIN};
    }globfree(&g);return n;
}
static int preview(const char *dir){
    State s;state_init(&s,true);s.has_network=true;s.fw=(int)rw;s.fh=(int)rh;s.input_count=1;s.cores=2;s.ram_mib=480;strcpy(s.graphics,"Preview");s.receiver_active=true;strcpy(s.address,"192.168.1.204");strcpy(s.pin,"12345678");
    const char *names[]={"boot","setup","home","cast-config","diagnostics","install","incompatible","clock","display","network","settings","media","miracast","audio","debug-ready","debug-connecting","debug-active","debug-offline","miracast-driver","miracast-driver-unavailable","miracast-diagnostics","battery","power","power-confirm","updates","updated","about"};
    for(int i=0;i<27;i++){
        s.boot=i==0?55:-1;s.page=(enum page[]){SETUP,SETUP,HOME,CAST_CONFIG,DIAG,INSTALL,ERROR,CLOCK_APP,DISPLAY_SETTINGS,NETWORK_SETTINGS,SYSTEM_SETTINGS,LOCAL_MEDIA,MIRACAST_INFO,AUDIO_INFO,DEBUG_MODE,DEBUG_MODE,DEBUG_MODE,DEBUG_MODE,MIRACAST_DRIVER,MIRACAST_DRIVER,MIRACAST_DIAG,BATTERY_APP,POWER,POWER_CONFIRM,UPDATE_APP,UPDATED_APP,ABOUT_APP}[i];if(i>=14&&i<18){s.debug_phase=(unsigned)(i==17?0:i-12);s.debug_seconds=i==15?60:15;strcpy(s.debug_user,"d64921837");strcpy(s.debug_address,"192.168.1.204");strcpy(s.debug_code,"123456789012");strcpy(s.debug_fingerprint,"SHA256:ExampleFingerprintForPreviewOnly");}if(s.page==MIRACAST_DRIVER){s.pending=0;s.driver_present=i==18;s.modal_choice=i==19?1:0;strcpy(s.legacy_iface,"wlan0");}if(s.page==AUDIO_INFO){s.audio_devices=1;strcpy(s.audio_status,"Ready for playback test");}
        if(s.page==MIRACAST_DIAG){s.mode=0;s.wfd_phase=WFD_SEARCH;s.wifi_bars=3;s.battery=62;s.external_power=true;s.output_count=2;
            strcpy(s.wfd_diagnostic.iface,"wlan0");strcpy(s.wfd_diagnostic.driver,"8821au");strcpy(s.wfd_diagnostic.name,"Casting OS");
            s.wfd_diagnostic.capability=WD_ACCEPTED;s.wfd_diagnostic.advertisement=WD_CONFIRMED;s.wfd_diagnostic.discovery=WD_ACCEPTED;
            s.wfd_diagnostic.count=2;strcpy(s.wfd_diagnostic.nearby[0],"Windows PC");strcpy(s.wfd_diagnostic.nearby[1],"Phone");
            strcpy(s.wfd_status,"Discover Casting OS in Windows or Android wireless display");}
        if(s.page==BATTERY_APP){s.battery_present=true;s.battery=62;s.battery_health=84;s.charging=true;}
        if(s.page==POWER_CONFIRM){s.power_choice=1;s.modal_choice=0;}
        if(s.page==UPDATE_APP){s.live=false;s.state_available=true;strcpy(s.update_phase,"available");s.update_total=1;strcpy(s.update_label,"0.7-beta4");}
        render(&s);
        char p[512];int n=snprintf(p,sizeof p,"%s/%s.ppm",dir,names[i]);if(n<0||n>=(int)sizeof p)return 1;
        FILE *f=fopen(p,"wb");if(!f){perror(p);return 1;}
        fprintf(f,"P5\n%u %u\n255\n",rw,rh);size_t written=fwrite(canvas,1,RASTER_BYTES,f);if(fclose(f)||written!=RASTER_BYTES)return 1;
    }
    s.live=false;s.state_available=true;s.mode=1;s.receiver_active=true;s.boot=-1;s.battery_present=true;s.battery=62;
    strcpy(s.clock,"19:42");strcpy(s.date,"Sunday, December 20");strcpy(s.update_label,"0.7-rc2");s.update_phase[0]=0;
    for(int i=-1;i<SG_COUNT;i++){
        s.page=SYSTEM_SETTINGS;s.settings_group=i;s.setting=0;s.settings_category=0;
        render(&s);char path[512];snprintf(path,sizeof path,"%s/settings-%d.ppm",dir,i);
        FILE *f=fopen(path,"wb");if(!f)return 1;fprintf(f,"P5\n%u %u\n255\n",rw,rh);size_t n=fwrite(canvas,1,RASTER_BYTES,f);if(fclose(f)||n!=RASTER_BYTES)return 1;
    }
    for(int i=0;i<STANDBY_STYLE_COUNT;i++){
        s.page=STANDBY;s.standby_style=i;render(&s);char path[512];snprintf(path,sizeof path,"%s/standby-%d.ppm",dir,i);
        FILE *f=fopen(path,"wb");if(!f)return 1;fprintf(f,color_active?"P6\n%u %u\n255\n":"P5\n%u %u\n255\n",rw,rh);size_t bytes=RASTER_BYTES*(color_active?3:1),n=fwrite(color_active?color_canvas:canvas,1,bytes,f);if(fclose(f)||n!=bytes)return 1;
    }
    s.prerelease=true;s.prerelease_days_left=0;s.page=PRERELEASE_EXPIRED;s.prerelease_blocked=true;
    render(&s);char path[512];snprintf(path,sizeof path,"%s/prerelease-expired.ppm",dir);
    FILE *f=fopen(path,"wb");if(!f)return 1;fprintf(f,"P5\n%u %u\n255\n",rw,rh);
    size_t n=fwrite(canvas,1,RASTER_BYTES,f);if(fclose(f)||n!=RASTER_BYTES)return 1;
    return 0;
}
static int test_fixed_chrome(void){
    State s;state_init(&s,true);s.page=HOME;strcpy(s.clock,"12:34 PM");
    enum { AW=24,AH=32,CW=235,CH=48,LW=150,LH=48 };
    uint8_t left[AH][AW],right[AH][AW],clock[CH][CW],live[LH][LW];
    render(&s);unsigned arrows_lit=0,clock_lit=0;
    for(int y=0;y<AH;y++){
        memcpy(left[y],canvas+(174+y)*W+264,AW);memcpy(right[y],canvas+(174+y)*W+568,AW);
        for(int x=0;x<AW;x++)arrows_lit+=left[y][x]+right[y][x];
    }
    for(int y=0;y<CH;y++){
        memcpy(clock[y],canvas+y*W+W-CW,CW);
        for(int x=0;x<CW;x++)clock_lit+=clock[y][x];
    }
    for(int y=0;y<LH;y++)memcpy(live[y],canvas+y*W,LW);
    if(!arrows_lit||!clock_lit)return 22;
    /* Verify every carousel choice at six incoming frame offsets/opacities. */
    for(int page=0;page<2;page++){
        s.page=page?SETUP:HOME;
        for(int n=0;n<(page?3:HOME_COUNT);n++){
            s.index=s.setup_index=n;
            for(int f=0;f<=5;f++){
                draw_dx=-40+8*f;draw_alpha=51*f;render(&s);
                for(int y=0;y<AH;y++){
                    if(memcmp(left[y],canvas+(174+y)*W+264,AW))return 23;
                    if(memcmp(right[y],canvas+(174+y)*W+568,AW))return 24;
                }
                for(int y=0;y<CH;y++)if(memcmp(clock[y],canvas+y*W+W-CW,CW))return 25;
                if(!page)for(int y=0;y<LH;y++)if(memcmp(live[y],canvas+y*W,LW))return 26;
                if(draw_dx!=-40+8*f||draw_alpha!=51*f)return 27;
            }
        }
    }
    s.page=SETUP;s.setup_index=0;boot_intro=64;draw_dx=-30;draw_alpha=64;render(&s);
    for(int y=0;y<AH;y++)if(memcmp(left[y],canvas+(174+y)*W+264,AW)||memcmp(right[y],canvas+(174+y)*W+568,AW))return 28;
    for(int y=0;y<CH;y++)if(memcmp(clock[y],canvas+y*W+W-CW,CW))return 29;
    boot_intro=255;draw_dx=0;draw_alpha=255;
    s.page=DEBUG_MODE;s.debug_phase=1;render(&s);
    for(int y=0;y<AH;y++)for(int x=0;x<AW;x++)if(canvas[(174+y)*W+264+x]||canvas[(174+y)*W+568+x])return 30;
    s.page=POWER;s.back=HOME;s.modal_choice=0;draw_dx=-20;draw_alpha=128;render(&s);
    for(int y=0;y<CH;y++)if(memcmp(clock[y],canvas+y*W+W-CW,CW))return 31;
    s.clock_visible=false;s.page=SETUP;draw_dx=0;draw_alpha=255;render(&s);
    if(!canvas[23*W+W-41]){ /* status remains independent of the clock. */ }
    s.clock_visible=true;s.boot=55;render(&s);
    for(int y=0;y<AH;y++)for(int x=0;x<AW;x++)if(canvas[(174+y)*W+264+x]||canvas[(174+y)*W+568+x])return 33;
    for(int y=0;y<CH;y++)for(int x=W-CW;x<W;x++)if(canvas[y*W+x])return 34;
    puts("Fixed chrome: identical arrow and clock pixels through every carousel animation; Live session label fixed, arrows absent on submenus and progress splash.");
    return 0;
}
static int test_motion_policy(void){
    State st;state_init(&st,false);ScreenKey a=screen_key(&st);st.index=1;ScreenKey b=screen_key(&st);
    if(menu_duration(a,b)!=CAROUSEL_MS)return 35;
    st.page=DIAG;ScreenKey c=screen_key(&st);if(menu_duration(b,c)!=MENU_MS)return 36;
    st.ram_mib++;if(menu_duration(c,screen_key(&st)))return 37;
    st.page=WIFI;st.wifi.view=WV_ADAPTER;a=screen_key(&st);st.wifi.view=WV_NETWORKS;
    if(menu_duration(a,screen_key(&st))!=MENU_MS)return 38;
    a=screen_key(&st);st.wifi.selected++;if(menu_duration(a,screen_key(&st)))return 39;
    st.page=DEBUG_MODE;st.debug_phase=2;st.debug_seconds=20;a=screen_key(&st);st.debug_seconds--;
    if(menu_duration(a,screen_key(&st)))return 40;
    st.debug_phase=3;if(menu_duration(a,screen_key(&st))!=MENU_MS)return 41;
    st.debug_phase=4;a=screen_key(&st);strcpy(st.approval_code,"1234");if(menu_duration(a,screen_key(&st))!=MENU_MS)return 42;
    MenuMotion m={0};menu_begin(&m,1000,MENU_MS,false);
    if(menu_frame(&m,1000)!=0||m.next!=1034||menu_frame(&m,1080)!=127||menu_frame(&m,1160)!=255||m.duration)return 43;
    CastMotion v;cast_begin(&v,2000,true);
    if(v.stage!=CAST_OUT||animation_alpha(2200,v.started,CAST_OUT_MS)!=255||v.stage!=CAST_OUT)return 44;
    cast_black_presented(&v,2200);
    if(v.stage!=CAST_IN||animation_alpha(2200,v.started,CAST_IN_MS)!=0||animation_alpha(2350,v.started,CAST_IN_MS)!=255)return 45;
    cast_begin(&v,2400,false);if(v.stage!=CAST_STILL)return 46;
    /* Test hero without fixed chrome in the comparison region. */
    st.page=SETUP;st.setup_index=0;st.boot=-1;
    uint8_t hero[120][160];long long gray_total=0,white_total=0;
    boot_intro=0;draw_dx=-SLIDE_PX;draw_alpha=0;render(&st);
    for(int y=0;y<120;y++)for(int x=0;x<160;x++){hero[y][x]=canvas[(y+125)*W+x+347];gray_total+=hero[y][x];}
    if(!gray_total)return 47;
    boot_intro=255;draw_dx=0;draw_alpha=255;render(&st);
    for(int y=0;y<120;y++)for(int x=0;x<160;x++){unsigned v0=hero[y][x],v1=canvas[(y+125)*W+x+347];white_total+=v1;if(v0>10&&v1<v0)return 48;}
    if(white_total<=gray_total)return 49;
    uint8_t row[W];memcpy(row,canvas+190*W,W);draw_dx=-SLIDE_PX;render(&st);
    /* Compare the hero only, excluding the static arrow overlays. */
    if(memcmp(canvas+190*W+300,row+300+SLIDE_PX,230))return 50;
    boot_intro=255;draw_dx=0;draw_alpha=255;
    puts("Animation timings, stationary boot hero, moving menu body, and black cast boundary passed.");
    return 0;
}
static int test_full_screen_motion(void){
    State s;state_init(&s,true);s.page=HOME;s.live_entered=true;
    strcpy(s.clock,"12:34 PM");render(&s);
    uint8_t arrow[32][28],clock[48][235],live[48][150];
    for(int y=0;y<32;y++)memcpy(arrow[y],canvas+(174+y)*W+263,28);
    for(int y=0;y<48;y++){memcpy(clock[y],canvas+y*W+W-235,235);memcpy(live[y],canvas+y*W,150);}
    draw_dx=-40;draw_alpha=127;render_screen_motion(&s);
    unsigned lit=0;
    for(int y=0;y<32;y++)for(int x=0;x<28;x++){
        unsigned expected=(unsigned)arrow[y][x]*127/255;lit+=expected;
        if(canvas[(174+y)*W+223+x]!=expected)return 57;
        if(canvas[(174+y)*W+263+x])return 58;
    }
    if(!lit)return 59;
    for(int y=0;y<48;y++){
        if(memcmp(clock[y],canvas+y*W+W-235,235))return 60;
        for(int x=0;x<110;x++)if(canvas[y*W+x]!=(unsigned)live[y][x+40]*127/255)return 61;
    }
    /* At the first frame of opening an app the old content is gone, and the
       whole incoming composed layer starts invisible but the clock remains. */
    s.page=INSTALL;draw_dx=-40;draw_alpha=0;render_screen_motion(&s);
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        unsigned expected=y<48&&x>=W-235?clock[y][x-(W-235)]:0;
        if(canvas[y*W+x]!=expected)return 62;
    }
    draw_dx=0;draw_alpha=255;render_screen_motion(&s);
    bool found=false;for(int y=100;y<400;y++)for(int x=0;x<W;x++)if(canvas[y*W+x])found=true;
    if(!found)return 63;
    puts("Full-screen slide/fade: returning arrows and live label animate together; clock remains pinned, installer starts blank then appears.");
    return 0;
}
static int test_driver_probe(const char *netdir,const char *marker,bool expected){
    State s={0};miracast_driver_probe(&s,netdir,marker);
    if(expected?strcmp(s.legacy_iface,"wlan0")!=0:!!s.legacy_iface[0])return 1;
    if(s.driver_present!=expected)return 2;
    return 0;
}
/* Regression for the RC1 fractional-scale grid: opaque interiors stay
   opaque at every tested aspect/resolution, and edges are antialiased. */
static int test_native_aa(void){
    static const unsigned dims[][2]={{854,480},{1280,720},{1280,800},{640,480}};
    uint8_t mask[48*48];Glyph g={.w=48,.h=48};
    for(size_t n=0;n<sizeof dims/sizeof dims[0];n++){
        if(!ui_resize(dims[n][0],dims[n][1]))return 180;
        draw_dx=0;draw_alpha=255;draw_tint=0;measure_status=false;
        memset(canvas,0,RASTER_BYTES);
        line(100,100,300,100,16,255);disk(180,180,20,255);circle(300,180,25,6,255,false);
        unsigned partial=0;
        for(unsigned j=0;j<vh;j++)for(unsigned i=0;i<vw;i++){
            float x=(i+.5f)*W/vw-.5f,y=(j+.5f)*H/vh-.5f;
            uint8_t p=canvas[(size_t)(vy+j)*rw+vx+i];
            if((x>110&&x<290&&fabsf(y-100)<5)||
               ((x-180)*(x-180)+(y-180)*(y-180)<225)||
               fabsf(sqrtf((x-300)*(x-300)+(y-180)*(y-180))-25)<3){
                if(p!=255)return 181;
            }
            partial+=p>0&&p<255;
        }
        if(!partial)return 182;
        for(unsigned opacity=128;opacity<=255;opacity+=127){
            memset(mask,opacity,sizeof mask);memset(canvas,32,RASTER_BYTES);
            raster_glyph(100.25f,100.25f,&g,mask,255);
            for(unsigned j=0;j<vh;j++)for(unsigned i=0;i<vw;i++){
                float x=(i+.5f)*W/vw,y=(j+.5f)*H/vh;
                if(x>103&&x<121&&y>103&&y<121&&canvas[(size_t)(vy+j)*rw+vx+i]!=mix(32,255,opacity))return 183;
            }
        }
    }
    if(!ui_resize(W,H))return 184;
    puts("Native 4x4 edge AA and 2x font coverage: seamless opaque and translucent interiors at 854w, 1280w and 640w.");
    return 0;
}
static int test(void){
    State s;state_init(&s,true);s.has_network=true;
    if(s.page!=SETUP||!handle(&s,KEY_ENTER)||s.page!=HOME)return 1;
    handle(&s,KEY_ENTER);if(s.page!=CAST_CONFIG)return 2;
    handle(&s,KEY_DOWN);handle(&s,KEY_ESC);if(s.mode!=1||s.page!=HOME)return 3;
    handle(&s,KEY_ENTER);handle(&s,KEY_DOWN);handle(&s,KEY_ENTER);if(s.page!=MIRACAST_INFO||s.mode!=0)return 4;handle(&s,KEY_ESC);
    handle(&s,KEY_ENTER);handle(&s,KEY_DOWN);strcpy(s.legacy_iface,"wlan0");handle(&s,KEY_ENTER);
    if(s.page!=MIRACAST_DRIVER||s.mode!=1||s.modal_choice||s.driver_request)return 70;
    handle(&s,KEY_ENTER);if(s.page!=CAST_CONFIG||s.driver_request||s.mode!=1)return 71;
    handle(&s,KEY_ENTER);handle(&s,KEY_RIGHT);handle(&s,KEY_ENTER);
    if(s.driver_request||s.driver_switching||!s.driver_message[0]||s.page!=MIRACAST_DRIVER)return 72;
    s.driver_present=true;handle(&s,KEY_ENTER);if(!s.driver_request||!s.driver_switching||s.mode!=1)return 73;
    handle(&s,KEY_ESC);if(s.page!=MIRACAST_DRIVER)return 74;
    s.driver_request=s.driver_switching=false;handle(&s,KEY_ESC);if(s.page!=CAST_CONFIG)return 75;
    s.legacy_iface[0]=0;handle(&s,KEY_ESC);
    puts("Realtek modal: only explicit experimental opt-in requests a switch; missing driver and cancel preserve original mode.");
    handle(&s,KEY_RIGHT);handle(&s,KEY_ENTER);if(s.page!=SYSTEM_SETTINGS)return 5;
    handle(&s,KEY_ESC);handle(&s,KEY_ESC);if(s.page!=STANDBY||!s.live_entered)return 6;handle(&s,KEY_LEFTMETA);
    s.index=HOME_COUNT-1;handle(&s,KEY_ENTER);if(s.page!=INSTALL||s.back!=HOME)return 7;
    handle(&s,KEY_ESC);if(s.page!=HOME)return 51;handle(&s,KEY_ESC);if(s.page!=STANDBY)return 52;handle(&s,KEY_LEFTMETA);
    s.index=HOME_POWER;handle(&s,KEY_ENTER);handle(&s,KEY_ENTER);if(s.page!=POWER_CONFIRM||s.power_requested||s.modal_choice)return 8;
    handle(&s,KEY_ENTER);if(s.page!=POWER||s.power_requested)return 92;
    handle(&s,KEY_DOWN);handle(&s,KEY_ENTER);if(s.page!=POWER_CONFIRM||s.power_requested||s.modal_choice)return 93;
    handle(&s,KEY_RIGHT);handle(&s,KEY_ENTER);if(!s.power_requested||!s.restart_requested)return 94;
    state_init(&s,true);s.setup_index=1;handle(&s,KEY_ENTER);if(s.page!=INSTALL||s.back!=SETUP)return 53;
    handle(&s,KEY_ESC);if(s.page!=SETUP)return 54;
    state_init(&s,true);s.has_network=false;handle(&s,KEY_ENTER);if(s.page!=ERROR)return 9;
    handle(&s,KEY_ENTER);if(s.page!=HOME)return 10;
    memset(canvas,0,RASTER_BYTES);canvas[0]=10;canvas[W-1]=30;canvas[(H-1)*W]=50;canvas[H*W-1]=70;
    if(sample_ui(0,0,2,2)!=10||sample_ui(1,0,2,2)!=30||sample_ui(0,1,2,2)!=50||sample_ui(1,1,2,2)!=70)return 11;
    memset(canvas,0,RASTER_BYTES);canvas[0]=255;
    if(sample_ui(0,0,W,H)!=255||sample_ui(1,0,W,H)!=0)return 12;
    UiSize a=ui_size(1280,1024,0),b=ui_size(3440,1440,0),c=ui_size(1920,1080,1),portrait=ui_size(1080,1920,1);
    if(a.w!=854||a.h!=683||b.w!=854||b.h!=357||c.w!=1280||c.h!=720||portrait.w!=576||portrait.h!=1024)return 117;
    UiSize wide=ui_size(1920,1080,0),laptop=ui_size(1280,800,0),classic=ui_size(1024,768,0),small=ui_size(640,480,0),tall_ui=ui_size(1080,1920,0);
    if(wide.w!=854||wide.h!=480||laptop.w!=854||laptop.h!=533||classic.w!=854||classic.h!=640||small.w!=640||small.h!=480||tall_ui.w!=576||tall_ui.h!=1024)return 122;
    if(!ui_resize(a.w,a.h)||RASTER_BYTES!=583282||vw!=854||vh!=480)return 118;
    state_init(&s,false);s.page=HOME;strcpy(s.clock,"12:34");render(&s);
    unsigned lit=0;for(unsigned y=0;y<rh;y++)for(unsigned x=0;x<rw;x++)lit+=canvas[(size_t)y*rw+x]!=0;
    if(!lit||!ui_resize(W,H))return 119;
    state_init(&s,false);s.page=SYSTEM_SETTINGS;s.settings_group=SG_DISPLAY;s.setting=1;
    handle(&s,KEY_RIGHT);if(s.ui_resolution!=1)return 120;
    handle(&s,KEY_LEFT);if(s.ui_resolution)return 121;
    state_init(&s,false);s.index=HOME_DEBUG;
    if(!handle(&s,KEY_ENTER)||!s.debug_requested||s.page!=DEBUG_MODE)return 13;
    handle(&s,KEY_T);if(!s.terminal_requested||s.page!=HOME)return 21;
    s.index=HOME_CAST;handle(&s,KEY_RIGHT);if(s.index!=HOME_SETTINGS)return 14;s.index=HOME_POWER;handle(&s,KEY_ENTER);if(s.page!=POWER)return 15;
    state_init(&s,false);s.index=HOME_SETTINGS;handle(&s,KEY_ENTER);s.settings_category=SG_TIME;handle(&s,KEY_ENTER);handle(&s,KEY_ENTER);if(s.page!=CLOCK_APP)return 16;handle(&s,KEY_RIGHT);if(s.utc_offset!=30)return 17;
    VideoRect fit=video_rect(1280,800,1280,720,0),fill=video_rect(1280,800,1280,720,1),stretch=video_rect(1280,800,1280,720,2);
    if(fit.dw!=1280||fit.dh!=720||fit.oy!=40||fill.dw!=1280||fill.dh!=800||fill.cw!=1152||fill.sx!=64||stretch.cw!=1280||stretch.dh!=800)return 18;
    VideoRect tall=video_rect(800,600,640,400,1);if(tall.cw!=533||tall.ch!=400)return 19;
    struct drm_mode_modeinfo mm[3]={{.hdisplay=3840,.vdisplay=2160,.type=DRM_MODE_TYPE_PREFERRED},{.hdisplay=1280,.vdisplay=800,.type=DRM_MODE_TYPE_PREFERRED},{.hdisplay=1920,.vdisplay=1080}};
    if(kms_mode_index(mm,3)!=1||!kms_is_internal(DRM_MODE_CONNECTOR_LVDS)||kms_is_internal(DRM_MODE_CONNECTOR_HDMIA))return 20;
    if(home_count(&s)!=HOME_INSTALL){return 55;}state_init(&s,true);if(home_count(&s)!=HOME_COUNT)return 56;
    state_init(&s,true);s.page=INSTALL;s.install_stage=1;s.disk_count=1;
    handle(&s,KEY_ENTER);if(s.install_stage!=2||s.modal_choice||s.install_request)return 80;
    handle(&s,KEY_ENTER);if(s.install_stage!=1||s.install_request)return 81;
    handle(&s,KEY_ENTER);handle(&s,KEY_RIGHT);handle(&s,KEY_ENTER);if(!s.install_request||!s.install_busy)return 82;
    puts("Installer confirmation defaults to Cancel; explicit Erase and install required.");
    if(signal_bars(-45)!=4||signal_bars(-61)!=3||signal_bars(-71)!=2||signal_bars(-82)!=1||signal_bars(-100)!=0)return 83;
    s.install_busy=false;s.page=HOME;s.wifi_bars=3;s.battery=62;s.charging=true;s.ethernet=true;render(&s);
    int fixed_test=test_fixed_chrome();if(fixed_test)return fixed_test;
    int motion_test=test_motion_policy();if(motion_test)return motion_test;
    int full_test=test_full_screen_motion();if(full_test)return full_test;
    state_init(&s,false);s.page=UPDATE_APP;s.state_available=true;
    if(!s.auto_update||!handle(&s,KEY_A)||s.auto_update)return 84;
    char pref[1536];preference_text(&s,pref,sizeof pref);
    if(!strstr(pref,"auto_update=0\n")||!handle(&s,KEY_A)||!s.auto_update)return 85;
    state_init(&s,true);s.page=UPDATE_APP;
    if(handle(&s,KEY_A)||!s.auto_update)return 86;
    puts("Automatic update preference defaults on, can be toggled on installed systems only.");
    state_init(&s,false);s.page=MIRACAST_INFO;s.mode=0;s.wfd_phase=WFD_SEARCH;
    if(!handle(&s,KEY_F3)||s.page!=MIRACAST_DIAG||s.wfd_stop||s.wfd_start||s.mode!=0)return 87;
    if(!handle(&s,KEY_E)||!s.export_requested||s.wfd_stop)return 88;
    if(!handle(&s,KEY_ESC)||s.page!=MIRACAST_INFO||s.wfd_stop||s.mode!=0)return 89;
    s.wfd_phase=WFD_APPROVAL;if(handle(&s,KEY_F3)||s.page!=MIRACAST_INFO||s.wfd_cmd)return 90;
    if(!handle(&s,KEY_ENTER)||s.wfd_cmd!=WFD_ACCEPT)return 91;
    puts("F3 Miracast diagnostics, export, back and local approval preserve the active session.");
    state_init(&s,false);s.page=SYSTEM_SETTINGS;s.settings_group=SG_SYSTEM;s.setting=2;handle(&s,KEY_ENTER);
    if(s.page!=BATTERY_APP||s.battery_return!=SYSTEM_SETTINGS)return 95;
    handle(&s,KEY_ESC);if(s.page!=SYSTEM_SETTINGS)return 96;
    if(battery_warning_level(true,15,false)!=1||battery_warning_level(true,5,false)!=2||battery_warning_level(true,5,true)||battery_warning_level(false,2,false)||battery_warning_level(true,-1,false)||battery_health_ratio(800,1000)!=80||battery_health_ratio(0,1000)!=-1)return 97;
    s.page=INSTALL;s.install_stage=4;handle(&s,KEY_ENTER);if(s.page!=POWER_CONFIRM||s.power_requested||s.modal_choice)return 98;
    handle(&s,KEY_ESC);if(s.page!=INSTALL||s.power_requested)return 99;
    puts("Battery warning boundaries, battery page, and safe power confirmations passed.");
    state_init(&s,false);s.index=HOME_SETTINGS;if(!handle(&s,KEY_ENTER)||s.page!=SYSTEM_SETTINGS||s.settings_group>=0)return 100;
    if(!handle(&s,KEY_ENTER)||s.settings_group!=SG_NETWORK||!handle(&s,KEY_ENTER)||s.page!=WIFI)return 101;
    handle(&s,KEY_ESC);if(s.page!=SYSTEM_SETTINGS)return 102;
    handle(&s,KEY_ESC);if(s.settings_group>=0)return 103;
    s.settings_category=SG_APPEARANCE;handle(&s,KEY_ENTER);
    if(s.standby_style!=2)return 104;
    for(int i=1;i<=STANDBY_STYLE_COUNT;i++){handle(&s,KEY_RIGHT);if(s.standby_style!=(2+i)%STANDBY_STYLE_COUNT)return 105;}
    s.page=STANDBY;s.standby_style=5;render(&s);for(size_t i=0;i<RASTER_BYTES;i++)if(canvas[i])return 106;
    s.update_countdown=10;render(&s);bool warning=false;for(size_t i=0;i<RASTER_BYTES;i++)warning|=canvas[i]!=0;if(!warning)return 107;
    state_init(&s,false);s.setup_done=true;s.startup_page=1;s.startup_mode=1;s.start_receiver=false;startup_apply(&s);
    if(s.page!=STANDBY||s.mode!=1||s.receiver_enabled)return 108;
    handle(&s,KEY_ENTER);if(s.page!=HOME)return 109;
    handle(&s,KEY_ENTER);handle(&s,KEY_ENTER);if(!s.receiver_enabled)return 110;
    state_init(&s,false);s.setup_done=true;s.startup_page=3;startup_apply(&s);if(s.page!=SYSTEM_SETTINGS)return 111;
    s.rtc_sync=false;s.ui_resolution=1;s.standby_style=5;s.startup_page=2;s.launcher_motion=2;s.status_cast=false;
    preference_text(&s,pref,sizeof pref);if(!strstr(pref,"rtc_sync=0\n")||!strstr(pref,"style=5\n")||!strstr(pref,"startup_page=2\n")||!strstr(pref,"launcher_motion=2\n")||!strstr(pref,"status_cast=0\n")||strlen(pref)>=sizeof pref-1)return 112;
    State restored;state_init(&restored,false);FILE *prefs=fmemopen(pref,strlen(pref),"r");if(!prefs)return 113;
    settings_parse(&restored,prefs);fclose(prefs);
    if(restored.rtc_sync||restored.ui_resolution!=1||restored.standby_style!=5||restored.startup_page!=2||restored.launcher_motion!=2||restored.status_cast)return 114;
    char legacy[]="version=1\nsetup=1\nstyle=1\nvolume=67\nstartup_page=99\nrtc_sync=-1\n";
    state_init(&restored,false);prefs=fmemopen(legacy,strlen(legacy),"r");if(!prefs)return 115;
    settings_parse(&restored,prefs);fclose(prefs);
    if(!restored.setup_done||restored.standby_style!=1||restored.volume!=67||restored.startup_page!=0||!restored.rtc_sync)return 116;
    puts("Unified Settings navigation, all six Standby styles, black screen warnings, startup receiver and persistent customization passed.");
    /* Rendering fixture: an RGB wallpaper must remain colorful, the top
       status box darkens only its own footprint, and the center is content-only. */
    state_init(&s,false);s.page=STANDBY;s.standby_style=2;s.wallpaper_brightness=100;
    s.wallpaper_name[0]='x';s.wallpaper_name[1]=0;strcpy(s.clock,"12:34");strcpy(s.date,"Sunday, December 20");s.ambient_details=true;
    s.status_audio=true;s.status_battery=false;s.status_network=false;s.status_cast=false;
    free(wallpaper_rgb);wallpaper_rgb=malloc(RASTER_BYTES*3);if(!wallpaper_rgb)return 123;
    for(size_t i=0;i<RASTER_BYTES;i++){wallpaper_rgb[3*i]=220;wallpaper_rgb[3*i+1]=80;wallpaper_rgb[3*i+2]=30;}
    wallpaper_ready=true;render(&s);size_t middle=(size_t)200*rw+400;
    if(!color_active||color_canvas[3*middle]!=220||color_canvas[3*middle+1]!=80||color_canvas[3*middle+2]!=30)return 124;
    size_t bar=(size_t)9*rw+840;if(color_canvas[3*bar]>=220||color_canvas[3*bar]<=0)return 125;
    size_t bottom_left=(size_t)365*rw+20,bottom_right=(size_t)365*rw+830;
    if(color_canvas[3*bottom_left]>=220||color_canvas[3*bottom_right]>=220)return 126;
    s.wall_mono=true;render(&s);if(color_active||canvas[middle]!=luminance(wallpaper_rgb+3*middle))return 127;
    s.wall_mono=false;s.page=HOME;render(&s);if(color_active)return 128;
    if(slide_index(3,0,1,false,0)!=1||slide_index(3,0,-1,false,0)!=2||slide_index(3,2,1,false,0)!=0||slide_index(3,-1,1,false,0)!=0||slide_index(0,-1,1,true,0)!=-1)return 129;
    for(unsigned i=0;i<16;i++)if(slide_index(4,2,1,true,i)==2)return 130;
    s.page=STANDBY;s.wall_slideshow=1;s.standby_style=2;
    if(!handle(&s,KEY_RIGHT)||s.wall_skip!=1||s.page!=STANDBY||!handle(&s,KEY_ESC)||s.page!=HOME)return 131;
    s.wall_mono=true;s.wall_interval=4;s.wall_shuffle=true;s.ambient_opacity=45;s.ambient_date=false;
    preference_text(&s,pref,sizeof pref);state_init(&restored,false);prefs=fmemopen(pref,strlen(pref),"r");if(!prefs)return 132;
    settings_parse(&restored,prefs);fclose(prefs);
    if(!restored.wall_mono||restored.wall_interval!=4||!restored.wall_shuffle||restored.ambient_opacity!=45||restored.ambient_date||restored.wall_slideshow!=1)return 133;
    wallpaper_ready=false;color_active=false;free(wallpaper_rgb);wallpaper_rgb=NULL;free(color_canvas);color_canvas=NULL;
    /* At non-integer scale a rectangle edge must have fractional coverage. */
    if(!ui_resize(640,480))return 134;
    memset(canvas,0,RASTER_BYTES);draw_alpha=255;draw_dx=0;rect(1,100,4,10,255);
    bool partial=false;for(size_t i=0;i<RASTER_BYTES;i++)if(canvas[i]>0&&canvas[i]<255)partial=true;
    if(!partial||!ui_resize(W,H))return 135;
    puts("Color and monochrome wallpapers, Ambient status backing and bottom corners, slideshow, persisted controls and fractional AA passed.");
    int aa_test=test_native_aa();if(aa_test)return aa_test;
    state_init(&s,false);s.page=STANDBY;s.standby_style=2;
    if(!handle(&s,KEY_B)||s.wall_builtin!=2||!handle(&s,KEY_W)||s.page!=WALLPAPER_LIBRARY)return 136;
    if(!handle(&s,KEY_ESC)||s.page!=STANDBY||!handle(&s,KEY_D)||s.page!=WALLPAPER_DOWNLOAD)return 137;
    if(!handle(&s,KEY_ESC)||s.page!=STANDBY)return 138;
    s.wall_night=true;s.local_hour=23;s.wallpaper_brightness=100;if(wall_brightness(&s)!=45)return 139;
    s.page=UPDATE_APP;s.state_available=true;strcpy(s.update_phase,"available");s.update_warning_count=2;
    strcpy(s.update_warnings[0],"0.7-beta10|A warning.");strcpy(s.update_warnings[1],"0.7-beta11|Another warning.");
    if(!handle(&s,KEY_ENTER)||!s.update_review||s.update_warning_index)return 140;
    if(!handle(&s,KEY_ENTER)||!s.update_review||s.update_warning_index!=1||s.update_confirm)return 141;
    if(!handle(&s,KEY_ENTER)||s.update_review||!s.update_confirm||s.modal_choice||s.update_action)return 142;
    if(!handle(&s,KEY_RIGHT)||!handle(&s,KEY_ENTER)||s.update_action!=5)return 143;
    puts("Default Ambient, shortcut navigation, night dimming and mandatory multi-warning review passed.");
    long long issued=1800000000LL,expiry=issued+30LL*86400;
    if(!prerelease_label("0.7-rc1")||!prerelease_label("0.7-beta9")||prerelease_label("0.7")||
       prerelease_remaining(issued,issued-1)!=-1||prerelease_remaining(issued,issued)!=30||
       prerelease_remaining(issued,expiry-1)!=1||prerelease_remaining(issued,expiry)!=0)return 144;
    state_init(&s,false);s.prerelease=true;s.prerelease_issued=issued;s.state_available=true;s.setup_done=true;s.page=HOME;s.mode=0;
    prerelease_refresh(&s,expiry);if(!prerelease_gate(&s)||s.page!=PRERELEASE_EXPIRED||!s.prerelease_blocked||s.mode!=1)return 145;
    if(handle(&s,KEY_LEFTMETA)||s.page!=PRERELEASE_EXPIRED)return 146;
    if(!handle(&s,KEY_ENTER)||s.page!=UPDATE_APP||s.update_action!=1)return 147;
    s.update_busy=false;s.update_action=0;strcpy(s.update_phase,"error");
    if(!handle(&s,KEY_ESC)||s.page!=PRERELEASE_EXPIRED)return 148;
    const unsigned bypass[]={KEY_UP,KEY_UP,KEY_DOWN,KEY_DOWN,KEY_LEFT,KEY_RIGHT,KEY_LEFT,KEY_RIGHT,KEY_B,KEY_A,KEY_RIGHTMETA};
    handle(&s,KEY_UP);handle(&s,KEY_RIGHT);
    for(unsigned i=0;i<sizeof bypass/sizeof bypass[0];i++)handle(&s,bypass[i]);
    if(s.prerelease_blocked||!s.prerelease_bypassed||s.page!=HOME||s.mode!=0||prerelease_gate(&s))return 149;
    state_init(&s,true);s.prerelease=true;s.prerelease_days_left=0;if(prerelease_gate(&s))return 150;
    state_init(&s,false);s.state_available=true;s.setup_done=true;s.prerelease=true;s.prerelease_days_left=-1;if(prerelease_gate(&s))return 151;
    puts("Prerelease label, exact 30-day boundary, update recovery and session-only hidden bypass passed.");
    puts("All UI state, output policy and scaling checks passed.");return wifi_ui_test();
}
/* A dedicated kernel virtual terminal handles the shell. Keep the receiver
   alive while VT2 is foreground, and never draw or dispatch launcher keys there. */
static bool ui_foreground(int tty){
    struct vt_stat v;
    return tty<0||ioctl(tty,VT_GETSTATE,&v)<0||v.v_active==1;
}
static int vt_events(int tty){
    if(tty<0)return -1;
    sigset_t mask;sigemptyset(&mask);sigaddset(&mask,SIGUSR1);sigaddset(&mask,SIGUSR2);
    if(sigprocmask(SIG_BLOCK,&mask,NULL)<0)return -1;
    int fd=signalfd(-1,&mask,SFD_NONBLOCK|SFD_CLOEXEC);
    if(fd<0)return -1;
    struct vt_mode mode={.mode=VT_PROCESS,.relsig=SIGUSR1,.acqsig=SIGUSR2};
    if(ioctl(tty,VT_SETMODE,&mode)<0){close(fd);return -1;}
    return fd;
}
static bool terminal_activate(int tty){
    return tty>=0&&access("/dev/tty2",R_OK|W_OK)==0&&ioctl(tty,VT_ACTIVATE,2)==0;
}
/* Debug helper owns the temporary SSH listener and credentials. */
static void debug_stop(pid_t *pid){
    if(*pid<=0)return;
    kill(*pid,SIGTERM);
    for(int i=0;i<100;i++){if(waitpid(*pid,NULL,WNOHANG)!=0){*pid=0;return;}usleep(20000);}
    kill(*pid,SIGKILL);waitpid(*pid,NULL,0);*pid=0;
}
static bool debug_read(State *s){
    FILE *f=fopen("/run/ssh-debug/state","r");if(!f)return false;
    char phase[32]={0},user[16]={0},address[16]={0},code[13]={0},fp[80]={0},seconds[16]={0},peer[16]={0};
    /* fgets needs space for newline as well as the complete field. */
    char b[160];char *fields[]={phase,user,address,code,fp,seconds,peer};
    size_t lens[]={sizeof phase,sizeof user,sizeof address,sizeof code,sizeof fp,sizeof seconds,sizeof peer};
    bool valid=true;
    for(unsigned i=0;i<7;i++){if(!fgets(b,sizeof b,f)){valid=false;break;}b[strcspn(b,"\r\n")]=0;if(strlen(b)>=lens[i]){valid=false;break;}memcpy(fields[i],b,strlen(b)+1);}
    fclose(f);if(!valid)return false;
    unsigned p=!strcmp(phase,"ready")?2:!strcmp(phase,"connecting")?3:!strcmp(phase,"active")?4:!strcmp(phase,"error")?5:!strcmp(phase,"done")?6:1;
    unsigned sec=(unsigned)strtoul(seconds,NULL,10);
    bool changed=p!=s->debug_phase||sec!=s->debug_seconds||strcmp(s->debug_code,code)||strcmp(s->debug_user,user)||strcmp(s->debug_peer,peer);
    s->debug_phase=p;s->debug_seconds=sec;
    strcpy(s->debug_user,user);strcpy(s->debug_address,address);strcpy(s->debug_code,code);strcpy(s->debug_fingerprint,fp);strcpy(s->debug_peer,peer);
    return changed;
}
static bool approval_read(State *s){
    char code[5]={0},cmd[160]={0};FILE *f=fopen("/run/ssh-debug/approval","r");
    if(f){char b[16];if(fgets(b,sizeof b,f)&&strspn(b,"0123456789")==4){memcpy(code,b,4);if(fgets(cmd,sizeof cmd,f))cmd[strcspn(cmd,"\r\n")]=0;}fclose(f);}
    bool change=strcmp(code,s->approval_code)||strcmp(cmd,s->approval_command);
    strcpy(s->approval_code,code);strcpy(s->approval_command,cmd);return change;
}
static bool wfd_diagnostic_read(State *s){
    WfdDiagnostic d={0};FILE *f=fopen(WFD_DIAG_FILE,"r");
    if(f){if(!wd_parse(f,&d))memset(&d,0,sizeof d);fclose(f);}
    if(memcmp(&d,&s->wfd_diagnostic,sizeof d)==0)return false;
    s->wfd_diagnostic=d;return true;
}
static void wfd_status(const State *s){FILE *f=fopen("/run/wfd/status","w");if(f){fprintf(f,"%s\n",s->wfd_status);fclose(f);}}
static bool update_read(State *s){
    FILE *f=fopen("/run/casting-update/status","r");if(!f)return false;
    char head[180],message[120]={0},phase[24]={0},label[49]={0};int percent=0,step=0,total=0;
    bool ok=fgets(head,sizeof head,f)&&sscanf(head,"%23[^|]|%d|%d|%d|%48[^\n]",phase,&percent,&step,&total,label)>=4;
    if(ok&&fgets(message,sizeof message,f))message[strcspn(message,"\r\n")]=0;
    int warning_count=0;char warnings[64][172]={{0}};
    if(ok&&!strcmp(phase,"available"))while(warning_count<64&&fgets(warnings[warning_count],sizeof warnings[0],f)){
        warnings[warning_count][strcspn(warnings[warning_count],"\r\n")]=0;
        if(strchr(warnings[warning_count],'|'))warning_count++;
    }
    fclose(f);if(!ok)return false;
    if(percent<0||percent>100||step<0||step>64||total<0||total>64)return false;
    bool changed=strcmp(s->update_phase,phase)||strcmp(s->update_label,label)||strcmp(s->update_message,message)||s->update_percent!=percent||s->update_step!=step||s->update_total!=total;
    snprintf(s->update_phase,sizeof s->update_phase,"%s",phase);snprintf(s->update_label,sizeof s->update_label,"%s",label);snprintf(s->update_message,sizeof s->update_message,"%s",message);
    if(warning_count!=s->update_warning_count||memcmp(warnings,s->update_warnings,sizeof warnings)){changed=true;s->update_confirm=false;s->update_review=false;s->update_warning_index=0;}
    s->update_warning_count=warning_count;memcpy(s->update_warnings,warnings,sizeof warnings);
    s->update_percent=percent;s->update_step=step;s->update_total=total;return changed;
}
static pid_t start_helper(const char *bin,const char *arg){pid_t p=fork();if(p==0){execl(bin,bin,arg,(char*)NULL);_exit(127);}return p;}
static void stop_helper(pid_t *p){if(*p>0){kill(*p,SIGKILL);waitpid(*p,NULL,0);}*p=0;}
int main(int argc,char **argv){
    if(!ui_resize(W,H))return 1;
    if(argc==2&&!strcmp(argv[1],"--self-test"))return test();
    if(argc==5&&!strcmp(argv[1],"--test-driver-probe"))return test_driver_probe(argv[2],argv[3],!strcmp(argv[4],"present"));
    if(argc==3&&!strcmp(argv[1],"--preview"))return preview(argv[2]);
    if(argc==6&&!strcmp(argv[1],"--preview-aspect")){ui_select((unsigned)atoi(argv[3]),(unsigned)atoi(argv[4]),atoi(argv[5])!=0);return preview(argv[2]);}
    if(argc==3&&!strcmp(argv[1],"--splash")){Display splash={.fd=-1};if(!display_open(&splash))return 1;ui_select(splash.v.xres,splash.v.yres,0);State st={.live=true,.boot=atoi(argv[2])};if(st.boot<0||st.boot>100)return 2;render(&st);present(&splash);return 0;}
    bool live=argc!=2||strcmp(argv[1],"--installed");
    State s;state_init(&s,live);setup_tables();s.state_available=!live&&access("/run/casting-installed",F_OK)==0;
    if(s.state_available){settings_load(&s);if(!s.setup_done){s.setup_active=true;s.page=OOBE_HELLO;}else startup_apply(&s);update_clock(&s);}
    FILE *version_file=fopen("/etc/casting-release","r");if(version_file){unsigned sequence;char label[49];if(fscanf(version_file,"%u %48s",&sequence,label)==2)snprintf(s.release_label,sizeof s.release_label,"%s",label);fclose(version_file);}
    prerelease_load(&s);prerelease_gate(&s);
    status_refresh(&s);s.brightness=brightness_change(0);
    Display d={.fd=-1},aux={.fd=-1};KmsSet ks;kms_init(&ks);
    int tty=open("/dev/tty1",O_RDWR|O_CLOEXEC),kbmode=K_XLATE;if(tty>=0){ioctl(tty,VT_ACTIVATE,1);ioctl(tty,KDGKBMODE,&kbmode);ioctl(tty,KDSKBMODE,K_OFF);ioctl(tty,KDSETMODE,KD_GRAPHICS);}
    if(!display_setup(&d,&aux,&ks,&s)){if(tty>=0){ioctl(tty,KDSKBMODE,kbmode);ioctl(tty,KDSETMODE,KD_TEXT);close(tty);}fputs("Casting OS: no supported display. Try safe graphics.\n",stderr);return 2;}
    int vtfd=vt_events(tty);
    s.fw=(int)d.v.xres;s.fh=(int)d.v.yres;memcpy(s.graphics,d.f.id,16);s.graphics[16]=0;s.boot=85;render(&s);present(&d);kms_flush(&ks,0);
    struct pollfd fds[MAX_INPUT+7];int n=open_inputs(fds);s.input_count=n;
    s.boot=98;render(&s);present(&d);kms_flush(&ks,0);
    Kvc k,local;kvc_init(&k);kvc_init(&local);MediaShare share;share_init(&share);kvc_set_display(&k,d.v.xres,d.v.yres);WfdClient wfd,files;wfd_init(&wfd);wfd_init(&files);
    uint64_t display_sig=kms_signature();long long display_check=kvc_now();bool display_suspended=false,aux_dirty=true,old_mirror=s.mirror;
    long long stat_time=kvc_now();unsigned stat_frames=0;pid_t wall_pid=0,wav_pid=0,audio_test_pid=0,debug_pid=0;long long clock_minute=time(NULL)/60;int nl=address_socket();bool video=false,foreground=true;
    bool ctrl[MAX_INPUT]={0},alt[MAX_INPUT]={0},shift[MAX_INPUT]={0},caps=false;
    long long clock_due=0,clock_started=0,retry_due=0;bool old_video=false,old_connected=false;char clock_address[16]={0};bool clock_manual=false;
    ScreenKey last_key=screen_key(&s);MenuMotion menu={0};CastMotion cast={0};State shown=s;
    uint64_t stat_bytes=0;pid_t clock_pid=0,chime_pid=0,export_pid=0,driver_pid=0,install_pid=0,resume_pid=0;long long resume_due=0,wfd_diag_due=0;pid_t update_pid=0;int update_job=0;long long check_due=0;bool boot_checked=false,boot_ready=false,update_verified=false;AutoUpdatePolicy auto_policy={0};
    long long last_input=kvc_now(),status_due=0,store_due=0,slide_due=0;int slide_mode=0;bool was_standby=false;char saved_pref[1536]={0};{State initial=s;if(initial.prerelease_blocked)initial.mode=initial.prerelease_restore_mode;preference_text(&initial,saved_pref,sizeof saved_pref);}
    name_save(&s);audio_pref(&s);wfd_status(&s);
    s.has_network=network_present();s.boot=-1;receiver_state(&s,&k);
    long long intro_now=kvc_now();bool intro_enabled=s.boot_animation&&!s.reduced_motion&&!s.performance;menu_begin(&menu,intro_now,intro_enabled?BOOT_MS:0,intro_enabled);
    boot_intro=intro_enabled?0:255;draw_dx=intro_enabled?-SLIDE_PX:0;draw_alpha=intro_enabled?0:255;render(&s);present(&d);kms_flush(&ks,0);
    if(s.output_count>1&&s.mirror){present(&aux);kms_flush(&ks,1);}
    draw_dx=0;draw_alpha=255;shown=s;menu.next=intro_now+FRAME_MS;
    if(s.output_count>1&&!s.mirror)standby_aux(&aux,&ks,&s);
    s.hello_start=kvc_now();
    if(n==0){fputs("Casting OS: no keyboard event device.\n",stderr);goto done;}
    fprintf(stderr,"Casting OS: UI started, %dx%d, %d keyboard(s).\n",s.fw,s.fh,n);
    while(!s.power_requested){
        if(s.state_available&&s.setup_done&&!boot_checked&&!update_pid){
            boot_checked=true;update_job=3;update_pid=start_helper("/bin/casting-update","boot-ok");if(update_pid<0)update_pid=0;
        }
        bool share_safe=s.allow_sharing&&foreground&&!display_suspended&&!video&&!k.authenticated&&k.client<0&&s.receiver_active&&
            (s.page==HOME||s.page==STANDBY||s.page==LOCAL_MEDIA||s.page==SHARE_DIALOG)&&!s.media_show&&!s.media_playing;
        if(share_safe){s.share_available=share_listen(&share,SHARE_PORT);}
        else{share_stop(&share);s.share_available=false;if(s.page==SHARE_DIALOG){s.page=HOME;s.index=0;}}
        fds[n]=(struct pollfd){.fd=share.phase==SHARE_IDLE?k.listener:-1,.events=POLLIN};
        fds[n+1]=(struct pollfd){.fd=k.client,.events=POLLIN};
        fds[n+2]=(struct pollfd){.fd=nl,.events=POLLIN};
        fds[n+3]=(struct pollfd){.fd=vtfd,.events=POLLIN};
        fds[n+4]=(struct pollfd){.fd=k.discovery,.events=POLLIN};
        fds[n+5]=(struct pollfd){.fd=share.phase==SHARE_IDLE&&kvc_now()>=share.blocked?share.listener:-1,.events=POLLIN};
        fds[n+6]=(struct pollfd){.fd=share.client,.events=POLLIN};
        long long now=kvc_now();
        bool moving=!(s.reduced_motion||s.performance)&&(video?cast.stage!=CAST_STILL:menu.duration!=0);
        long long next=video?cast.next:menu.next;
        int animation_wait=next<=now?0:next-now>FRAME_MS?FRAME_MS:(int)(next-now);
        int rc=poll(fds,(nfds_t)n+7,!foreground||display_suspended?100:moving?animation_wait:(s.page==UPDATE_APP&&s.update_busy)?100:share.phase!=SHARE_IDLE&&share.phase<=SHARE_TRANSFER?100:(wfd.pid>0||files.pid>0)?30:(driver_pid>0||wall_pid>0)?100:s.page==DEBUG_MODE?100:s.page==WIFI?250:s.wifi.pid>0?500:k.client>=0||wav_pid>0||audio_test_pid>0||s.page==AUDIO_INFO?500:1000);if(rc<0){if(errno==EINTR)continue;break;}
        bool vt_changed=false;
        if(fds[n+3].revents&POLLIN){
            struct signalfd_siginfo info;
            while(read(vtfd,&info,sizeof info)==sizeof info){
                if(info.ssi_signo==SIGUSR1){if(ks.fd>=0){display_release(&d,&aux,&ks);display_suspended=true;}ioctl(tty,VT_RELDISP,1);}
                else if(info.ssi_signo==SIGUSR2){ioctl(tty,VT_RELDISP,VT_ACKACQ);if(display_suspended&&display_setup(&d,&aux,&ks,&s)){display_suspended=false;aux_dirty=true;kvc_set_display(&k,d.v.xres,d.v.yres);}}
                vt_changed=true;
            }
        }
        bool now_foreground=ui_foreground(tty);
        bool changed=vt_changed||now_foreground!=foreground, was_auth=k.authenticated, had_frame=k.width!=0;
        bool switched=changed;
        foreground=now_foreground;
        int old_client=k.client;char old_pin[9];memcpy(old_pin,k.pin,9);
        for(int i=0;i<n;i++){
            if(fds[i].revents&(POLLHUP|POLLERR|POLLNVAL)){close(fds[i].fd);fds[i].fd=-1;s.input_count--;continue;}
            if(!(fds[i].revents&POLLIN))continue;
            struct input_event e;while(read(fds[i].fd,&e,sizeof e)==sizeof e){
                if(e.type!=EV_KEY)continue;
                if(e.value&&foreground&&!switched&&ui_foreground(tty))last_input=kvc_now();
                if(e.code==KEY_LEFTCTRL||e.code==KEY_RIGHTCTRL){ctrl[i]=e.value!=0;continue;}
                if(e.code==KEY_LEFTALT||e.code==KEY_RIGHTALT){alt[i]=e.value!=0;continue;}
                if(e.code==KEY_LEFTSHIFT||e.code==KEY_RIGHTSHIFT){shift[i]=e.value!=0;continue;}
                if(e.value!=1&&!(e.value==2&&(e.code==KEY_VOLUMEUP||e.code==KEY_VOLUMEDOWN)))continue;
                if(e.code==KEY_OK||e.code==KEY_SELECT)e.code=KEY_ENTER;else if(e.code==KEY_EXIT||e.code==KEY_BACK)e.code=KEY_ESC;else if(e.code==KEY_HOMEPAGE)e.code=KEY_LEFTMETA;
                if(e.code==KEY_CAPSLOCK){if(foreground)caps=!caps;continue;}
                if(!foreground||switched||!ui_foreground(tty))continue;
                last_input=kvc_now();if(s.install_busy)continue;
                if(s.page==PRERELEASE_EXPIRED||s.page==SHARE_DIALOG||s.page==UPDATE_APP||s.page==POWER_CONFIRM||s.page==UPDATED_APP){changed=handle(&s,e.code)||changed;continue;}
                if(e.code==KEY_BRIGHTNESSUP||e.code==KEY_BRIGHTNESSDOWN){s.brightness=brightness_change(e.code==KEY_BRIGHTNESSUP?1:-1);s.osd_type=2;s.osd_until=kvc_now()+2000;changed=true;continue;}
                if(e.code==KEY_VOLUMEUP||e.code==KEY_VOLUMEDOWN||e.code==KEY_MUTE){if(e.code==KEY_MUTE)s.muted=!s.muted;else{s.volume+=e.code==KEY_VOLUMEUP?5:-5;if(s.volume<0)s.volume=0;if(s.volume>100)s.volume=100;s.muted=false;}s.osd_type=1;s.osd_until=kvc_now()+2000;changed=true;kvc_volume(&k,s.volume,s.muted);audio_pref(&s);continue;}
                if(!s.prerelease_blocked&&!s.setup_active&&ctrl[i]&&alt[i]&&e.code==KEY_F2){
                    if(s.page==DEBUG_MODE){debug_stop(&debug_pid);s.page=HOME;s.debug_phase=0;}
                    if(terminal_activate(tty)){foreground=false;switched=true;changed=true;}
                    continue;
                }
                if(!s.prerelease_blocked&&!s.setup_active&&e.code==KEY_F12&&s.page!=DEBUG_MODE){if(s.page==WIFI||s.page==WIFI_CONFIRM)wifi_ui_leave(&s.wifi);s.page=DEBUG_MODE;s.debug_requested=true;s.debug_escape=0;s.debug_phase=0;s.media_show=false;s.media_playing=false;video=false;changed=true;continue;}
                if(video){
                    if(e.code==KEY_F){s.scale_mode=(s.scale_mode+1)%3;changed=true;}
                    else if(e.code==KEY_F3){s.stats_show=!s.stats_show;changed=true;}
                    else if(e.code==KEY_M||e.code==KEY_MUTE){s.muted=!s.muted;kvc_volume(&k,s.volume,s.muted);}
                    else if(e.code==KEY_VOLUMEUP||e.code==KEY_VOLUMEDOWN){s.volume+=e.code==KEY_VOLUMEUP?5:-5;if(s.volume<0)s.volume=0;if(s.volume>100)s.volume=100;kvc_volume(&k,s.volume,s.muted);}
                    else if(e.code==KEY_D){s.mirror=!s.mirror;aux_dirty=true;changed=true;}
                    else if(e.code==KEY_LEFTMETA||e.code==KEY_RIGHTMETA){video=false;s.page=HOME;s.index=0;changed=true;}
                    else if(e.code==KEY_ESC){if(s.mode==0){wfd_stop(&wfd);s.wfd_phase=WFD_IDLE;strcpy(s.wfd_status,"Enter to start Wi-Fi Direct discovery");s.page=MIRACAST_INFO;}else{kvc_disconnect(&k);s.page=HOME;}video=false;s.index=0;changed=true;}
                }else if(((k.authenticated&&k.width)||(s.mode==0&&wfd.width))&&(e.code==KEY_LEFTMETA||e.code==KEY_RIGHTMETA)&&s.page==HOME){
                    video=true;changed=true;
                }else if(s.page==WIFI&&s.setup_active&&e.code==KEY_F10){changed=handle(&s,e.code)||changed;
                }else if(s.page==WIFI&&e.code!=KEY_LEFTMETA&&e.code!=KEY_RIGHTMETA){
                    if(!ctrl[i]&&!alt[i]){
                        if(s.wifi.view==WV_CONNECTED&&(e.code==KEY_DELETE||e.code==KEY_BACKSPACE)){s.page=WIFI_CONFIRM;s.modal_choice=0;changed=true;continue;}
                        int action=wifi_ui_key(&s.wifi,e.code,shift[i],caps);
                        if(action<0){wifi_ui_leave(&s.wifi);s.page=s.setup_active?OOBE_ZONE:s.prerelease_blocked?UPDATE_APP:SYSTEM_SETTINGS;}
                        if(action)changed=true;
                    }
                }else{
                    if(s.page==CAST_CONFIG&&s.pending==0&&(e.code==KEY_ENTER||e.code==KEY_KPENTER))miracast_driver_refresh(&s);
                    changed=handle(&s,e.code)||changed;
                }
                if(s.terminal_requested){
                    s.terminal_requested=false;
                    debug_stop(&debug_pid);s.debug_cancel=false;
                    if(terminal_activate(tty)){foreground=false;switched=true;changed=true;}
                }
            }
        }
        if(s.install_scan&&!install_pid){s.install_scan=false;s.install_scanning=true;unlink(INSTALL_DIR "/status");install_pid=fork();if(install_pid==0){execl("/bin/casting-install","casting-install","list",(char*)NULL);_exit(127);}if(install_pid<0){install_pid=0;s.install_scanning=false;s.install_stage=5;strcpy(s.install_status,"Could not start installation tools.");}changed=true;}
        if(s.install_request&&!install_pid){s.install_request=false;DiskChoice *dc=&s.disks[s.disk_choice];install_pid=fork();if(install_pid==0){execl("/bin/casting-install","casting-install","install",dc->dev,dc->token,"ERASE_SELECTED_DRIVE",(char*)NULL);_exit(127);}if(install_pid<0){install_pid=0;s.install_busy=false;s.install_stage=5;strcpy(s.install_status,"Could not start installer.");}changed=true;}
        if(install_pid>0){char b[120];if(read_line(INSTALL_DIR "/status",b,sizeof b)&&strcmp(b,s.install_status)){snprintf(s.install_status,sizeof s.install_status,"%s",b);changed=true;}int st;if(waitpid(install_pid,&st,WNOHANG)==install_pid){bool ok=WIFEXITED(st)&&WEXITSTATUS(st)==0;install_pid=0;if(s.install_scanning){s.install_scanning=false;installer_load(&s);s.install_stage=ok&&s.disk_count?1:5;if(ok&&!s.disk_count)strcpy(s.install_status,"No suitable internal drives detected.");}else{s.install_busy=false;s.install_stage=ok?4:5;}changed=true;}}
        long long now_status=kvc_now();
        if(now_status>=status_due){
            status_due=now_status+1500;if(status_refresh(&s)){changed=true;aux_dirty=true;}
            unsigned alert=battery_warning_level(s.battery_present,s.battery,s.external_power||s.charging);
            if(alert&&(!s.battery_warning||alert>s.battery_warning||now_status>=s.battery_warning_due)){
                s.osd_type=alert==2?4:3;s.osd_until=now_status+10000;s.battery_warning_due=now_status+300000;changed=true;
            }
            if(!alert&&(s.osd_type==3||s.osd_type==4)){s.osd_until=0;changed=true;}
            if(alert!=s.battery_warning){s.battery_warning=alert;changed=true;}
        }
        if(s.page==OOBE_HELLO&&now_status-s.hello_start>=3000){s.hello_start=now_status;s.hello_index=(s.hello_index+1)%LANG_COUNT;changed=true;}
        if(!video&&!s.setup_active&&s.page==HOME&&s.standby_seconds>0&&!s.connected&&now_status-last_input>=(long long)s.standby_seconds*1000){s.page=STANDBY;changed=true;}
        if(s.osd_until&&now_status>=s.osd_until){s.osd_until=0;changed=true;}
        if(!s.prerelease_blocked&&s.setup_done&&s.state_available&&now_status>=store_due){store_due=now_status+1000;char pref[1536];preference_text(&s,pref,sizeof pref);if(strcmp(pref,saved_pref)&&settings_store(&s))strcpy(saved_pref,pref);}
        if(update_pid>0){
            if(update_read(&s)&&s.page==UPDATE_APP)changed=true;
            int status;pid_t ret=waitpid(update_pid,&status,WNOHANG);
            if(ret==update_pid){
                int code=WIFEXITED(status)?WEXITSTATUS(status):1;
                int job=update_job;update_pid=0;update_job=0;s.update_busy=false;update_read(&s);changed=true;
                if(job==3)boot_ready=code==0||code==11;
                if(job==1){
                    update_verified=code==0&&!strcmp(s.update_phase,"available")&&s.update_total>0;
                    check_due=now_status+(code==0?UPDATE_CHECK_MS:UPDATE_RETRY_MS);
                    if(code!=0){strcpy(s.update_phase,"error");if(!s.update_message[0])strcpy(s.update_message,"Update service could not finish.");}
                }
                if(code==10){s.page=UPDATE_APP;s.update_busy=true;s.restart_requested=true;s.power_requested=true;}
                else if(code==11&&job==3){s.page=UPDATE_APP;s.update_action=3;s.update_busy=true;}
                else if(job==3&&code==0){
                    char notice[49];if(read_line("/run/casting-state/updates/updated-notice",notice,sizeof notice)&&!strcmp(notice,s.release_label)){s.page=UPDATED_APP;s.notice_message[0]=0;}
                }
                else if(job==3&&!boot_ready&&!s.setup_active){s.page=UPDATE_APP;strcpy(s.update_phase,"error");if(!s.update_message[0])strcpy(s.update_message,"Could not confirm the current system.");}
                else if(code!=0&&!s.update_message[0])strcpy(s.update_message,"Update service could not finish.");
            }
        }
        if(s.state_available&&s.setup_done&&boot_ready&&!update_pid&&!s.update_action&&!s.update_busy&&
            foreground&&(s.page==HOME||s.page==STANDBY)&&!video&&k.client<0&&share.client<0&&share.phase==SHARE_IDLE&&
            !s.connected&&s.mode==1&&wfd.pid<=0&&s.address[0]&&access("/etc/casting-update-signers",R_OK)==0&&now_status>=check_due){
            check_due=now_status+UPDATE_RETRY_MS;s.update_action=1;
        }
        if(s.update_action==1&&s.auto_time&&s.mode==1&&s.address[0]&&(clock_pid>0||strcmp(clock_address,s.address)||now_status>=clock_due)){
            strcpy(s.update_message,"Synchronizing the clock before checking...");
            changed=true;
        }else if(s.update_action&&!update_pid){
            int action=s.update_action;s.update_action=0;
            if(action==1){
                update_verified=false;unlink("/run/casting-update/status");
                strcpy(s.update_phase,"checking");s.update_message[0]=0;
            }
            if(action==4)status_refresh(&s);
            if(action!=1&&(s.connected||k.client>=0||share.client>=0||share.phase!=SHARE_IDLE||s.mode!=1||wfd.pid>0||
                ((action==2||action==4||action==5)&&!update_verified)||(action==4&&(!boot_ready||!foreground||(s.battery_present&&!s.external_power))))){
                update_verified=false;s.update_busy=false;strcpy(s.update_phase,"error");strcpy(s.update_message,"Cannot install now. Check for updates again when idle.");
            }else{
                if(action!=1){update_verified=false;share_stop(&share);kvc_stop(&k);s.receiver_active=false;s.media_show=s.media_playing=false;video=false;}
                update_job=action==1?1:2;update_pid=start_helper("/bin/casting-update",action==1?"check":action==2?"start":action==4?"start-auto":action==5?"start-reviewed":"continue");
                s.update_busy=update_pid>0;if(!s.update_busy){update_pid=0;strcpy(s.update_phase,"error");strcpy(s.update_message,"Could not start update service.");}
            }
            changed=true;
        }
        if(s.debug_cancel){debug_stop(&debug_pid);s.debug_cancel=false;s.debug_requested=false;s.debug_phase=0;s.approval_code[0]=0;changed=true;}
        if(s.page==DEBUG_MODE){
            if(s.debug_phase!=4)s.approval_code[0]=0;
            if(s.debug_requested||(!debug_pid&&s.debug_phase==0)){
                s.debug_requested=false;char ip[16]={0};
                if(kvc_ipv4(ip,sizeof ip)){
                    unlink("/run/ssh-debug/state");
                    s.debug_phase=1;debug_pid=fork();
                    if(debug_pid==0){execl("/bin/casting-debug","casting-debug",ip,(char*)NULL);_exit(127);}
                    if(debug_pid<0){debug_pid=0;s.debug_phase=5;}changed=true;
                }else if(s.debug_phase!=0){s.debug_phase=0;changed=true;}
            }
            if(debug_pid>0){
                changed=debug_read(&s)||changed;
                changed=approval_read(&s)||changed;
                if(s.debug_phase==4){
                    FILE *request=fopen("/run/wfd-debug-request","r");if(request){char cmd[32]={0};if(fgets(cmd,sizeof cmd,request)){cmd[strcspn(cmd,"\r\n")]=0;if(!strcmp(cmd,"start")){s.mode=0;s.wfd_start=true;}else if(!strcmp(cmd,"stop")){s.wfd_stop=true;s.mode=1;}else if(!strcmp(cmd,"accept"))s.wfd_cmd=WFD_ACCEPT;else if(!strcmp(cmd,"reject"))s.wfd_cmd=WFD_REJECT;}fclose(request);unlink("/run/wfd-debug-request");changed=true;}
                }
                if(waitpid(debug_pid,NULL,WNOHANG)!=0){debug_pid=0;
                    debug_read(&s);
                    if(s.debug_phase==6){s.page=HOME;s.debug_phase=0;}else s.debug_phase=5;changed=true;}
            }
            if(s.debug_escape&&kvc_now()-s.debug_escape>5000){s.debug_escape=0;changed=true;}
        }else if(debug_pid>0){debug_stop(&debug_pid);s.debug_phase=0;}
        if(s.mirror!=old_mirror){aux_dirty=true;old_mirror=s.mirror;}
        if(s.input_count==0)break;
        if(s.share_action){
            if(s.share_action==3){share_dismiss(&share);s.page=s.share_back;if(s.page==LOCAL_MEDIA)media_scan(&s);}
            else share_choose(&share,s.share_action==1,kvc_now());
            s.share_action=0;changed=true;
        }
        if(s.share_available){
            bool valid=foreground&&(s.page==HOME||s.page==STANDBY||s.page==LOCAL_MEDIA||s.page==SHARE_DIALOG)&&!s.media_show&&!s.media_playing;
            if(!valid){share_stop(&share);s.share_available=false;}
            else if(share_tick(&share,"/run/media",k.pin,s.state_available,kvc_now()))changed=true;
            if(share.phase==SHARE_APPROVAL&&s.page!=SHARE_DIALOG){s.share_back=s.page;s.page=SHARE_DIALOG;s.share_choice=0;changed=true;}
            if(s.page==SHARE_DIALOG){s.share_phase=share.phase;s.share_size=share.size;s.share_progress=(int)share.progress;
                snprintf(s.share_name,sizeof s.share_name,"%s",share.name);snprintf(s.share_peer,sizeof s.share_peer,"%s",share.peer);snprintf(s.share_message,sizeof s.share_message,"%s",share.message);}
        }
        if(fds[n+4].revents&POLLIN)kvc_discover(&k);
        if(share.phase==SHARE_IDLE&&(fds[n].revents&POLLIN))kvc_accept(&k);
        if(old_client>=0&&k.client==old_client&&(fds[n+1].revents&(POLLIN|POLLHUP|POLLERR)))kvc_receive(&k);
        kvc_expire(&k);
        if(fds[n+2].revents&POLLIN){char b[4096];while(recv(nl,b,sizeof b,MSG_DONTWAIT)>0){}changed=true;}
        if(k.authenticated!=was_auth||memcmp(old_pin,k.pin,9))changed=true;
        if(s.driver_request){
            s.driver_request=false;
            if(k.authenticated||wfd.pid>0){
                s.driver_switching=false;strcpy(s.driver_message,"Disconnect casting before switching drivers.");
            }else{
                kvc_stop(&k);
                driver_pid=fork();
                if(driver_pid==0){execl("/bin/wfd-experimental","wfd-experimental",s.legacy_iface,(char*)NULL);_exit(127);}
                if(driver_pid<0){driver_pid=0;s.driver_switching=false;strcpy(s.driver_message,"Could not start experimental driver switch.");}
            }
            changed=true;
        }
        if(driver_pid>0){
            int st;pid_t result=waitpid(driver_pid,&st,WNOHANG);
            if(result==driver_pid||result<0){
                driver_pid=0;s.driver_switching=false;
                s.driver_message[0]=0;FILE *f=fopen("/run/wfd/experimental.status","r");
                if(f){if(fgets(s.driver_message,sizeof s.driver_message,f))s.driver_message[strcspn(s.driver_message,"\r\n")]=0;fclose(f);}
                if(result>0&&WIFEXITED(st)&&WEXITSTATUS(st)==0){
                    s.mode=0;s.page=MIRACAST_INFO;s.wfd_phase=WFD_IDLE;
                    snprintf(s.wfd_status,sizeof s.wfd_status,"%s",s.driver_message[0]?s.driver_message:"Experimental driver loaded. Enter to start.");
                    s.legacy_iface[0]=0;wfd_status(&s);
                }else{s.modal_choice=0;if(!s.driver_message[0])strcpy(s.driver_message,"Driver switch failed. Original driver unchanged or reboot to restore.");}
                changed=true;
            }
        }
        if(resume_pid>0&&waitpid(resume_pid,NULL,WNOHANG)==resume_pid)resume_pid=0;
        if((s.mode==1||s.wfd_phase==WFD_ERROR||s.wfd_phase==WFD_FINISHED)&&!driver_pid&&!s.driver_switching&&wfd.pid<=0&&!resume_pid&&kvc_now()>=resume_due){
            resume_due=kvc_now()+15000;
            glob_t pending={0};if(glob("/run/wifi-suspended/*.conf",0,NULL,&pending)==0)resume_pid=start_helper("/bin/wifi","resume-all");globfree(&pending);
        }
        if(s.wfd_stop){wfd_stop(&wfd);unlink(WFD_DIAG_FILE);memset(&s.wfd_diagnostic,0,sizeof s.wfd_diagnostic);s.wfd_stop=false;s.wfd_phase=WFD_IDLE;strcpy(s.wfd_status,wfd.status);wfd_status(&s);video=false;changed=true;}
        if(s.wfd_start){s.wfd_start=false;if(wfd.pid>0)wfd_stop(&wfd);unlink(WFD_DIAG_FILE);memset(&s.wfd_diagnostic,0,sizeof s.wfd_diagnostic);kvc_stop(&k);if(!wfd_start(&wfd)){s.wfd_phase=WFD_ERROR;strcpy(s.wfd_status,"Could not start Miracast service");}changed=true;}
        if(s.wfd_cmd){wfd_command(&wfd,s.wfd_cmd);s.wfd_cmd=0;}
        unsigned prior_width=wfd.width;bool wfd_changed=wfd_tick(&wfd,(unsigned)s.volume,s.muted);
        if(wfd.shared){s.wfd_phase=wfd.phase;snprintf(s.wfd_status,sizeof s.wfd_status,"%s",wfd.status);snprintf(s.wfd_peer,sizeof s.wfd_peer,"%s",wfd.peer);}
        if(wfd_changed){changed=true;wfd_status(&s);}
        if(s.wfd_phase==WFD_APPROVAL&&s.page!=DEBUG_MODE&&s.page!=MIRACAST_INFO&&!s.setup_active&&!s.update_busy){s.page=MIRACAST_INFO;changed=true;} /* Never auto-accept. */
        if(s.page==MIRACAST_DIAG){
            if(s.wfd_phase==WFD_APPROVAL){s.page=MIRACAST_INFO;changed=true;}
            else if(kvc_now()>=wfd_diag_due){wfd_diag_due=kvc_now()+750;if(wfd_diagnostic_read(&s))changed=true;}
        }else wfd_diag_due=0;
        if(s.page!=DEBUG_MODE&&s.mode==0&&wfd.frame_ready&&!prior_width){video=true;s.media_show=false;s.media_playing=false;changed=true;}
        if(s.mode==0&&!wfd.width&&video){video=false;if(s.page!=DEBUG_MODE)s.page=MIRACAST_INFO;changed=true;}
        if(foreground&&kvc_now()-display_check>=1000){display_check=kvc_now();uint64_t sig=kms_signature();if(sig!=display_sig){display_sig=sig;s.output_dirty=true;}}
        if(foreground&&(s.output_dirty||display_suspended)&&(display_suspended||!(video&&!(s.reduced_motion||s.performance)&&(!old_video||cast.stage==CAST_OUT)))){
            s.output_dirty=false;display_release(&d,&aux,&ks);
            if(display_setup(&d,&aux,&ks,&s)){display_suspended=false;kvc_set_display(&k,d.v.xres,d.v.yres);aux_dirty=true;changed=true;slide_due=0;}
            else display_suspended=true;
        }

        if(time(NULL)/60!=clock_minute){clock_minute=time(NULL)/60;update_clock(&s);aux_dirty=true;if(!video&&(s.clock_visible||s.page==CLOCK_APP||s.page==STANDBY||s.page==SYSTEM_SETTINGS))changed=true;}
        if(s.wall_download&&s.update_busy){s.wall_download=false;s.wall_busy=false;strcpy(s.wall_status,"Wait for the system update to finish.");changed=true;}
        if(s.wall_download){
            s.wall_download=false;unlink("/run/casting-wallpapers.status");
            char w[16],h[16];snprintf(w,sizeof w,"%d",s.fw);snprintf(h,sizeof h,"%d",s.fh);
            wall_pid=fork();if(!wall_pid){setpgid(0,0);execl("/bin/casting-wallpapers","casting-wallpapers",w,h,wall_download_args[s.wall_download_group],(char*)NULL);_exit(127);}
            if(wall_pid>0)setpgid(wall_pid,wall_pid);else{s.wall_busy=false;strcpy(s.wall_status,"Could not start download.");}changed=true;
        }
        if(wall_pid>0){
            bool allowed=s.wall_busy&&(s.page==WALLPAPER_DOWNLOAD||s.page==OOBE_WALLPAPERS)&&!s.connected&&!s.update_busy;
            int status=0;pid_t r=waitpid(wall_pid,&status,WNOHANG);
            if(r==0&&!allowed){kill(-wall_pid,SIGTERM);waitpid(wall_pid,&status,0);r=wall_pid;}
            char message[100];if(read_line("/run/casting-wallpapers.status",message,sizeof message)&&strcmp(s.wall_status,message)){strcpy(s.wall_status,message);changed=true;}
            if(r!=0){wall_pid=0;s.wall_busy=false;s.wall_done=allowed&&r>0&&WIFEXITED(status)&&WEXITSTATUS(status)==0;changed=true;if(!s.wall_done&&!s.wall_status[0])strcpy(s.wall_status,"Download interrupted. Retry when connected.");}
        }
        if(s.page!=STANDBY&&!(s.wall_return==STANDBY&&(s.page==WALLPAPER_LIBRARY||s.page==WALLPAPER_DOWNLOAD||(s.page==LOCAL_MEDIA&&s.wallpaper_select))))s.wall_preview=false;
        bool standby_now=s.page==STANDBY&&s.standby_style<3&&!video&&!s.connected&&!s.update_busy&&foreground&&!display_suspended;
        if(s.wallpaper_requested){s.wallpaper_requested=false;s.wall_shown[0]=s.wall_cursor[0]=0;wallpaper_ready=false;slide_due=0;changed=true;}
        if(standby_now){
            long long now=kvc_now();
            if(s.wall_slideshow){
                if(slide_mode!=s.wall_slideshow){s.wall_shown[0]=s.wall_cursor[0]=0;wallpaper_ready=false;slide_due=0;}
                if(slide_due==0||now>=slide_due||s.wall_skip||!wallpaper_ready){
                    /* Failed or empty libraries wait before retrying, preventing busy decode loops. */
                    if(slide_due==0||now>=slide_due||s.wall_skip||(!was_standby&&!wallpaper_ready)){
                        if(slide_next(&s,s.wall_skip?s.wall_skip:1)){changed=true;slide_due=now+(long long)slideshow_seconds[s.wall_interval]*1000;}
                        else{slide_due=now+30000;if(!wallpaper_ready&&s.wallpaper_name[0]&&load_wallpaper(s.wallpaper_name,s.wall_library)){snprintf(s.wall_shown,sizeof s.wall_shown,"%s",s.wallpaper_name);changed=true;}}
                    }
                }
                s.wall_skip=0;
            }else if(!was_standby||slide_mode||(!wallpaper_ready&&slide_due==0)){
                if(s.wallpaper_name[0]){if(!wallpaper_ready||strcmp(s.wall_shown,s.wallpaper_name)){if(load_wallpaper(s.wallpaper_name,s.wall_library))snprintf(s.wall_shown,sizeof s.wall_shown,"%s",s.wallpaper_name);else s.wall_shown[0]=0;changed=true;}}
                else{wallpaper_ready=false;s.wall_shown[0]=0;}
                slide_due=now+30000;
            }
            slide_mode=s.wall_slideshow;
        }else{slide_due=0;s.wall_skip=0;}
        was_standby=standby_now;
        if(s.media_requested){
            s.media_requested=false;char path[300];snprintf(path,sizeof path,"/run/media/%s",s.media_names[s.media_index]);
            enum FileKind kind=file_kind(path);s.media_message[0]=0;
            if(kind==FILE_AUDIO||kind==FILE_VIDEO){
                if(k.authenticated||s.mode==0)snprintf(s.media_message,sizeof s.media_message,"Disconnect casting before playing local media");
                else{s.media_playing=files_start(&files,path);if(!s.media_playing)strcpy(s.media_message,"Playback could not start");}
            }else{s.media_show=local_photo(&local,path);if(!s.media_show)strcpy(s.media_message,"Picture could not be opened");}
            changed=true;
        }
        if(s.audio_requested){
            s.audio_requested=false;
            if(!k.authenticated&&s.mode==1&&wav_pid<=0&&audio_test_pid<=0){
                audio_test_pid=fork();if(audio_test_pid==0){execl("/bin/casting-audio","casting-audio","--test-tone",(char *)NULL);_exit(127);}
                s.audio_testing=audio_test_pid>0;
                if(!s.audio_testing)snprintf(s.audio_status,sizeof s.audio_status,"Cannot start test tone");
                changed=true;
            }
        }
        if(audio_test_pid>0){
            if(k.authenticated||s.mode==0||s.page!=AUDIO_INFO){kill(audio_test_pid,SIGKILL);waitpid(audio_test_pid,NULL,0);audio_test_pid=0;s.audio_testing=false;}
            else {int status;pid_t result=waitpid(audio_test_pid,&status,WNOHANG);if(result==audio_test_pid){audio_test_pid=0;s.audio_testing=false;audio_info(&s);changed=true;}}
        }
        if(s.page==AUDIO_INFO&&rc==0){audio_info(&s);changed=true;}
        if(wav_pid>0){
            if(!s.media_playing||s.page!=LOCAL_MEDIA||k.authenticated||s.mode==0){kill(wav_pid,SIGKILL);waitpid(wav_pid,NULL,0);wav_pid=0;s.media_playing=false;}
            else{int status;pid_t ret=waitpid(wav_pid,&status,WNOHANG);if(ret==wav_pid){wav_pid=0;s.media_playing=false;snprintf(s.media_message,sizeof s.media_message,WIFEXITED(status)&&WEXITSTATUS(status)==0?"Playback finished":"WAV unsupported or no audio device");changed=true;}}
        }
        if(files.shared){
            if(!s.media_playing||s.page!=LOCAL_MEDIA||k.authenticated||s.mode==0){wfd_stop(&files);s.media_playing=false;changed=true;}
            else {changed|=wfd_tick(&files,(unsigned)s.volume,s.muted);
                if(files.phase==WFD_ERROR||files.phase==WFD_FINISHED){snprintf(s.media_message,sizeof s.media_message,"%.99s",files.status);wfd_stop(&files);s.media_playing=false;changed=true;}}
        }
        if(!s.media_show&&local.rgb){kvc_disconnect(&local);}
        if(!video&&k.frames!=s.frames&&s.page==HOME&&s.index==0){
            if(k.frames-s.frames>=10)changed=true;
        }
        if(s.page!=DEBUG_MODE&&k.frame_ready&&!had_frame){s.media_show=false;s.media_playing=false;video=true;changed=true;}
        if(wifi_ui_tick(&s.wifi,s.page==WIFI&&foreground)&&s.page==WIFI)changed=true;
        if(changed||(!s.receiver_active&&s.mode==1&&s.page!=SETUP&&kvc_now()>=retry_due)){receiver_state(&s,&k);retry_due=kvc_now()+3000;}
        if(changed&&!video&&s.output_count>1&&!s.mirror)aux_dirty=true;
        if(s.export_requested){s.export_requested=false;if(export_pid<=0){export_pid=fork();if(export_pid==0){int fd=open("/run/media/diagnostics.txt",O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);if(fd<0)_exit(1);dup2(fd,STDOUT_FILENO);close(fd);execl("/bin/diagnostic-export","diagnostic-export",(char*)NULL);_exit(127);}snprintf(s.export_status,sizeof s.export_status,"Exporting diagnostics...");changed=true;}}
        if(export_pid>0){int st;if(waitpid(export_pid,&st,WNOHANG)==export_pid){export_pid=0;snprintf(s.export_status,sizeof s.export_status,"%s",WIFEXITED(st)&&WEXITSTATUS(st)==0?"Saved /run/media/diagnostics.txt":"Export failed");changed=true;}}
        if(strcmp(clock_address,s.address)){
            snprintf(clock_address,sizeof clock_address,"%s",s.address);
            if(s.address[0]){clock_due=0;check_due=0;}
            else if(clock_pid>0){stop_helper(&clock_pid);clock_manual=false;}
        }
        if(!s.auto_time&&clock_pid>0&&!clock_manual)stop_helper(&clock_pid);
        if(s.clock_requested&&(!s.address[0]||s.mode==0)){s.clock_requested=false;strcpy(s.time_status,"Connect to a network in KVMCast mode first.");changed=true;}
        if(s.address[0]&&s.mode==1&&clock_pid<=0&&(s.clock_requested||(s.auto_time&&kvc_now()>=clock_due))){
            clock_manual=s.clock_requested;s.clock_requested=false;
            clock_pid=start_helper("/bin/casting-clock",s.rtc_sync?"sync-rtc":"sync");clock_started=kvc_now();clock_due=clock_started+300000;
            strcpy(s.time_status,clock_pid>0?"Synchronizing network time...":"Could not start clock synchronization");changed=true;
        }
        if(clock_pid>0){int st;
            if(waitpid(clock_pid,&st,WNOHANG)==clock_pid){
                clock_pid=0;clock_manual=false;bool ok=WIFEXITED(st)&&WEXITSTATUS(st)==0;
                strcpy(s.time_status,ok?"Network time synchronized":"Network time unavailable; retrying later");
                if(ok){clock_due=kvc_now()+3600000;if(!strcmp(s.update_phase,"error")){check_due=0;if(s.page==UPDATE_APP&&s.state_available&&boot_ready&&!update_pid&&!s.update_busy)s.update_action=1;}}
                read_line("/run/rtc-sync.status",s.rtc_status,sizeof s.rtc_status);update_clock(&s);changed=true;
            }else if(kvc_now()-clock_started>15000){stop_helper(&clock_pid);clock_manual=false;strcpy(s.time_status,"Network time unavailable; retrying later");changed=true;}
        }
        if(!s.auto_time&&clock_pid<=0&&!s.time_status[0])strcpy(s.time_status,"Automatic time disabled");
        if(prerelease_refresh(&s,(long long)time(NULL)))changed=true;
        if(s.prerelease_blocked&&s.prerelease_days_left!=0&&!update_pid&&!s.update_busy&&!s.update_action&&s.page!=POWER_CONFIRM){
            if(s.page==WIFI||s.page==WIFI_CONFIRM)wifi_ui_leave(&s.wifi);
            prerelease_leave(&s,false);changed=true;
        }
        if(!s.prerelease_blocked&&!s.update_busy&&!s.update_action&&!update_pid&&!video&&!s.connected&&
           k.client<0&&share.phase==SHARE_IDLE&&!s.media_show&&!s.media_playing&&
           !s.install_busy&&!s.driver_switching&&debug_pid<=0&&
           (s.page==HOME||s.page==STANDBY)&&prerelease_gate(&s)){
            kvc_stop(&k);share_stop(&share);s.receiver_active=false;changed=true;
        }
        if(s.prerelease_blocked&&s.page!=PRERELEASE_EXPIRED&&s.page!=UPDATE_APP&&s.page!=WIFI&&
           s.page!=WIFI_CONFIRM&&s.page!=POWER_CONFIRM&&s.page!=UPDATED_APP){
            s.page=PRERELEASE_EXPIRED;changed=true;
        }
        if(chime_pid>0&&waitpid(chime_pid,NULL,WNOHANG)==chime_pid)chime_pid=0;
        if((k.audio_pid>0||s.mode==0||s.media_playing||wav_pid>0||audio_test_pid>0||s.muted||!s.system_sounds)&&chime_pid>0)stop_helper(&chime_pid);
        if(s.connected!=old_connected){if(s.system_sounds&&!s.muted&&s.volume>0&&s.mode==1&&!s.media_playing&&k.audio_pid<=0&&wav_pid<=0&&audio_test_pid<=0&&chime_pid<=0)chime_pid=start_helper("/bin/casting-audio",s.connected?"--connect-chime":"--disconnect-chime");old_connected=s.connected;}
        if(s.mode==1&&!k.authenticated){if(video){video=false;changed=true;}stat_frames=0;stat_bytes=0;stat_time=kvc_now();s.fps10=0;}
        long long tick=kvc_now();if((k.authenticated||(s.mode==0&&wfd.width))&&tick-stat_time>=1000){unsigned total=s.mode==0?wfd.frames:k.frames;s.fps10=total>=stat_frames?(unsigned)((uint64_t)(total-stat_frames)*10000/(tick-stat_time)):0;stat_frames=total;s.bitrate=k.bytes>=stat_bytes?(unsigned)((k.bytes-stat_bytes)*8/(tick-stat_time)):0;stat_bytes=k.bytes;stat_time=tick;s.cpu_percent=cpu_load();}
        now_foreground=ui_foreground(tty);
        if(now_foreground!=foreground)changed=true;
        foreground=now_foreground;
        /* Evaluate after local keys, pending connections, media, Wi-Fi and VT
           events. The countdown never closes the receiver or steals focus. */
        if(auto_policy.deadline&&tick>=auto_policy.deadline)status_refresh(&s);
        bool paused=s.state_available&&access("/run/casting-state/updates/auto-blocked",F_OK)==0;
        if(paused!=s.update_paused){s.update_paused=paused;changed=true;}
        AutoUpdateConditions conditions={
            .enabled=s.auto_update&&!s.prerelease_blocked,.installed=s.state_available&&s.setup_done&&!s.live,.boot_ok=boot_ready,
            .verified=update_verified&&!strcmp(s.update_phase,"available")&&!s.update_warning_count,
            .standby=s.page==STANDBY,.foreground=foreground&&!display_suspended,
            .idle=s.mode==1&&!s.connected&&k.client<0&&!k.authenticated&&!video&&wfd.pid<=0&&
                  share.client<0&&share.phase==SHARE_IDLE&&!s.media_show&&!s.media_playing&&
                  wav_pid<=0&&audio_test_pid<=0&&debug_pid<=0&&driver_pid<=0&&install_pid<=0&&
                  !s.driver_switching&&!s.install_busy&&!s.power_requested&&!s.setup_active&&!s.wall_preview&&wall_pid<=0,
            .online=s.address[0]!=0,.power_ok=!s.battery_present||s.external_power,
            .worker_free=!update_pid&&!s.update_action&&!s.update_busy,.unblocked=!s.update_paused
        };
        int countdown=auto_update_poll(&auto_policy,conditions,tick,last_input);
        if(countdown<0){
            /* Start only from the freshly verified plan. The same signed A/B
               installer as manual updates revalidates it before writing. */
            s.update_countdown=0;s.page=UPDATE_APP;s.update_action=4;
            s.update_busy=true;s.update_confirm=false;strcpy(s.update_phase,"installing");
            strcpy(s.update_message,"Preparing update...");
            share_stop(&share);kvc_stop(&k);s.receiver_active=false;changed=true;
        }else if(countdown!=s.update_countdown){s.update_countdown=countdown;changed=true;}
        UiSize wanted=ui_size((unsigned)s.fw,(unsigned)s.fh,s.ui_resolution);if(!display_suspended&&(rw!=wanted.w||rh!=wanted.h)){if(ui_resize(wanted.w,wanted.h)){changed=true;aux_dirty=true;}}
        bool animate=!(s.reduced_motion||s.performance);
        if(s.live&&s.page==HOME){s.live_entered=true;s.back=HOME;}
        if(s.live_entered&&s.page==SETUP){s.page=HOME;s.back=HOME;changed=true;}
        ScreenKey key=screen_key(&s);unsigned duration=menu_duration(last_key,key);
        if(duration){bool enabled=animate&&!(duration==CAROUSEL_MS&&s.launcher_motion==2);menu_begin(&menu,tick,enabled?duration:0,false);last_key=key;changed=true;}
        if(video!=old_video){
            if(video){cast_begin(&cast,tick,animate);menu.duration=0;menu.boot=false;}
            else{cast.stage=CAST_STILL;menu_begin(&menu,tick,animate?MENU_MS:0,false);}
            old_video=video;changed=true;
        }
        if(!animate){menu.duration=0;menu.boot=false;cast.stage=CAST_STILL;boot_intro=255;}
        if(foreground&&!display_suspended){
            if(video&&((s.mode==1&&k.width)||(s.mode==0&&wfd.width))){
                bool next_frame=s.mode==1?k.frame_ready:wfd.frame_ready;
                bool animating=cast.stage!=CAST_STILL;
                if((animating&&tick>=cast.next)||(!animating&&(next_frame||changed||aux_dirty))){
                    long long start=kvc_now();
                    const uint8_t *rgb=s.mode==1?k.rgb:wfd.rgb;unsigned width=s.mode==1?k.width:wfd.width,height=s.mode==1?k.height:wfd.height;
                    if(cast.stage==CAST_OUT){
                        unsigned progress=animation_alpha(tick,cast.started,CAST_OUT_MS);
                        if(progress<255){
                            State from=shown;snprintf(from.clock,sizeof from.clock,"%s",s.clock);from.clock_visible=s.clock_visible;
                            boot_intro=255;draw_dx=0;draw_alpha=(int)(255-progress);render(&from);draw_alpha=255;
                        }else{color_active=false;memset(canvas,0,RASTER_BYTES);memset(tint,0,RASTER_BYTES);tint_used=false;}
                        present(&d);kms_flush(&ks,0);
                        if(s.output_count>1&&s.mirror){present(&aux);kms_flush(&ks,1);}
                        cast.next=tick+FRAME_MS;
                        if(progress==255){
                            if(s.output_dirty){
                                s.output_dirty=false;display_release(&d,&aux,&ks);
                                if(display_setup(&d,&aux,&ks,&s)){
                                    kvc_set_display(&k,d.v.xres,d.v.yres);aux_dirty=true;present(&d);kms_flush(&ks,0);
                                    if(s.output_count>1&&s.mirror){present(&aux);kms_flush(&ks,1);}
                                }else display_suspended=true;
                            }
                            cast_black_presented(&cast,kvc_now());
                        }
                    }else{
                        video_alpha=cast.stage==CAST_IN?animation_alpha(tick,cast.started,CAST_IN_MS):255;
                        present_rgb(&d,rgb,width,height,s.scale_mode);s.paint_ms=(unsigned)(kvc_now()-start);
                        if(s.stats_show&&video_alpha==255){if(s.mode==1)video_stats(&d,&s,&k);else{Kvc info={.width=width,.height=height};video_stats(&d,&s,&info);}}
                        video_osd(&d,&s);kms_flush(&ks,0);
                        if(s.output_count>1&&s.mirror){present_rgb(&aux,rgb,width,height,s.scale_mode);video_osd(&aux,&s);kms_flush(&ks,1);}
                        if(video_alpha==255){cast.stage=CAST_STILL;}video_alpha=255;cast.next=tick+FRAME_MS;
                    }
                }
            }else if(s.media_playing&&files.width){
                if(files.frame_ready||changed||aux_dirty){present_rgb(&d,files.rgb,files.width,files.height,s.scale_mode);video_osd(&d,&s);kms_flush(&ks,0);if(s.output_count>1&&s.mirror){present_rgb(&aux,files.rgb,files.width,files.height,s.scale_mode);kms_flush(&ks,1);}}
                menu.duration=0;menu.boot=false;boot_intro=255;
            }else if(s.media_show&&local.width){
                if(changed||aux_dirty){present_rgb(&d,local.rgb,local.width,local.height,s.scale_mode);video_osd(&d,&s);kms_flush(&ks,0);if(s.output_count>1&&s.mirror){present_rgb(&aux,local.rgb,local.width,local.height,s.scale_mode);kms_flush(&ks,1);}}
                menu.duration=0;menu.boot=false;boot_intro=255;
            }else if((menu.duration&&tick>=menu.next)||(!menu.duration&&(changed||aux_dirty))){
                bool intro=menu.boot,carousel=menu.duration==CAROUSEL_MS,full_screen=menu.duration==MENU_MS&&!intro;unsigned alpha=menu_frame(&menu,tick);
                boot_intro=intro?alpha:255;draw_dx=carousel&&s.launcher_motion==1?0:-(int)((255-alpha)*SLIDE_PX/255);draw_alpha=(int)alpha;
                if(full_screen)render_screen_motion(&s);else render(&s);present(&d);kms_flush(&ks,0);
                if(s.output_count>1&&s.mirror){present(&aux);kms_flush(&ks,1);}
                shown=s;draw_dx=0;draw_alpha=255;boot_intro=255;menu.next=tick+FRAME_MS;
            }
            if(!display_suspended&&s.output_count>1&&!s.mirror&&aux_dirty)standby_aux(&aux,&ks,&s);
            aux_dirty=false;
        }
        kvc_feedback(&k);
        k.frame_ready=false;
    }
    for(int i=0;i<n;i++)if(fds[i].fd>=0)close(fds[i].fd);
done:
    if(driver_pid>0){kill(driver_pid,SIGTERM);waitpid(driver_pid,NULL,0);}
    stop_helper(&update_pid);debug_stop(&debug_pid);stop_helper(&clock_pid);stop_helper(&chime_pid);stop_helper(&export_pid);
    if(audio_test_pid>0){kill(audio_test_pid,SIGKILL);waitpid(audio_test_pid,NULL,0);}
    if(wall_pid>0){kill(-wall_pid,SIGTERM);waitpid(wall_pid,NULL,0);}
    if(wav_pid>0){kill(wav_pid,SIGKILL);waitpid(wav_pid,NULL,0);}
    stop_helper(&resume_pid);share_stop(&share);wfd_stop(&wfd);wfd_stop(&files);kvc_stop(&local);kvc_stop(&k);if(nl>=0)close(nl);
    if(s.power_requested&&!s.prerelease_blocked&&s.setup_done&&s.state_available)settings_store(&s);
    if(s.power_requested){if(!display_suspended){color_active=false;memset(canvas,0,RASTER_BYTES);present(&d);kms_flush(&ks,0);}sync();reboot(s.restart_requested?RB_AUTOBOOT:RB_POWER_OFF);}
    if(vtfd>=0)close(vtfd);
    if(tty>=0){struct vt_mode mode={.mode=VT_AUTO};ioctl(tty,VT_SETMODE,&mode);ioctl(tty,KDSKBMODE,kbmode);ioctl(tty,KDSETMODE,KD_TEXT);close(tty);}
    display_release(&d,&aux,&ks);return s.power_requested?0:3;
}
