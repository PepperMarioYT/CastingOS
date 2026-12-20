/* Local media playback, using the existing bounded display and PCM interfaces.
   No remote URI, pipeline text or device path can come from a media file. */
#define _GNU_SOURCE
#include "wfd_shared.h"
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <malloc.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
typedef void Gst;
extern void gst_init(int *,char ***);
extern Gst *gst_element_factory_make(const char *,const char *);
extern Gst *gst_parse_bin_from_description(const char *,int,void **);
extern Gst *gst_bin_get_by_name(Gst *,const char *);
extern int gst_element_set_state(Gst *,int);
extern Gst *gst_element_get_bus(Gst *);
extern Gst *gst_bus_pop_filtered(Gst *,unsigned);
extern int gst_message_has_name(Gst *,const char *);
extern void gst_message_unref(Gst *);
extern void gst_object_unref(Gst *);
extern Gst *gst_app_sink_try_pull_sample(Gst *,uint64_t);
extern Gst *gst_sample_get_buffer(Gst *);
extern void gst_sample_unref(Gst *);
extern size_t gst_buffer_get_size(Gst *);
extern size_t gst_buffer_extract(Gst *,size_t,void *,size_t);
extern void g_object_set(void *,const char *,...);
extern void g_error_free(void *);
extern void g_free(void *);
extern Gst *gst_element_get_factory(Gst *);
extern char *gst_object_get_name(Gst *);
extern unsigned long g_signal_connect_data(void *,const char *,void (*)(Gst *,Gst *,void *),void *,void *,int);
static void configure_decoder(Gst *player,Gst *element,void *data){
    (void)player;(void)data;Gst *factory=gst_element_get_factory(element);if(!factory)return;
    char *name=gst_object_get_name(factory);if(name){if(!strcmp(name,"vp8dec")||!strcmp(name,"vp9dec"))g_object_set(element,"threads",2u,NULL);g_free(name);}
}
#define FILE_W 854u
#define FILE_H 480u
static long long now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000LL+t.tv_nsec/1000000;}
static void report(WfdShared *s,unsigned phase,const char *text){snprintf(s->status,sizeof s->status,"%s",text);atomic_store_explicit(&s->phase,phase,memory_order_release);}
static int start_audio(pid_t *pid){
    int f[2];if(socketpair(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0,f))return -1;
    *pid=fork();if(!*pid){pid_t parent=getppid();if(prctl(PR_SET_PDEATHSIG,SIGTERM)||getppid()!=parent)_exit(126);if(dup2(f[1],0)<0)_exit(126);const char *helper=getenv("WFD_AUDIO_HELPER"),*device=getenv("WFD_AUDIO_DEVICE");if(!helper)helper="/bin/casting-audio";if(device)execl(helper,helper,device,(char *)NULL);else execl(helper,helper,(char *)NULL);_exit(127);}
    close(f[1]);if(*pid<0){close(f[0]);return -1;}return f[0];
}
int main(void){
    WfdShared *s=mmap(NULL,sizeof *s,PROT_READ|PROT_WRITE,MAP_SHARED,3,0);if(s==MAP_FAILED)return 2;
    close(3);struct stat st;if(fstat(4,&st)||!S_ISREG(st.st_mode)||st.st_size<12||st.st_size>512LL*1024*1024){report(s,WFD_ERROR,"Unsupported or oversized file");return 2;}
    pid_t audio_pid=0;int audio=start_audio(&audio_pid);Gst *player=NULL,*video=NULL,*sound=NULL,*vs=NULL,*as=NULL,*bus=NULL;int result=1;
    if(geteuid()==0&&(setgroups(0,NULL)||setgid(65534)||setuid(65534)))goto done;
    struct rlimit memory={512u*1024u*1024u,512u*1024u*1024u},core={0,0};
    if(setrlimit(RLIMIT_AS,&memory)||setrlimit(RLIMIT_CORE,&core)||prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0))goto done;
    if(access("/usr/lib/casting-gst",R_OK)==0){
        setenv("GST_PLUGIN_SYSTEM_PATH_1_0","/usr/lib/casting-gst",1);setenv("GST_PLUGIN_PATH_1_0","",1);
        setenv("GST_PLUGIN_SCANNER_1_0","/bin/gst-plugin-scanner",1);setenv("GST_REGISTRY","/tmp/casting-files-registry.bin",1);
    }
    mallopt(M_ARENA_MAX,2);gst_init(NULL,NULL);void *err=NULL;
    video=gst_parse_bin_from_description("videoconvert ! videoscale add-borders=true ! video/x-raw,format=RGB,width=854,height=480,pixel-aspect-ratio=1/1 ! appsink name=frames sync=true max-buffers=1 drop=true",1,&err);
    if(err){g_error_free(err);goto done;}
    sound=gst_parse_bin_from_description("audioconvert ! audioresample ! audio/x-raw,format=S16LE,rate=48000,channels=2,layout=interleaved ! appsink name=pcm sync=true max-buffers=4 drop=true",1,&err);
    if(err){g_error_free(err);goto done;}
    if(!video||!sound)goto done;
    vs=gst_bin_get_by_name(video,"frames");as=gst_bin_get_by_name(sound,"pcm");
    player=gst_element_factory_make("playbin",NULL);if(!player||!vs||!as)goto done;
    g_signal_connect_data(player,"element-setup",configure_decoder,NULL,NULL,0);
    g_object_set(player,"uri","fd://4","flags",3u,"video-sink",video,"audio-sink",sound,NULL);
    bus=gst_element_get_bus(player);if(!bus||!gst_element_set_state(player,4))goto done;
    report(s,WFD_PLAY,"Playing local media");long long deadline=now()+15000;bool received=false;
    while(atomic_load(&s->command)!=WFD_STOP){bool activity=false;
        Gst *sample=gst_app_sink_try_pull_sample(vs,0);
        if(sample){Gst *b=gst_sample_get_buffer(sample);size_t stride=(FILE_W*3+3)&~3u;if(b&&gst_buffer_get_size(b)>=stride*FILE_H){
            atomic_fetch_add_explicit(&s->sequence,1,memory_order_acq_rel);
            for(unsigned y=0;y<FILE_H;y++)gst_buffer_extract(b,y*stride,s->rgb+(size_t)y*FILE_W*3,FILE_W*3);
            atomic_store(&s->width,FILE_W);atomic_store(&s->height,FILE_H);atomic_fetch_add(&s->frames,1);atomic_fetch_add_explicit(&s->sequence,1,memory_order_release);received=activity=true;
        }gst_sample_unref(sample);}
        for(unsigned i=0;i<6;i++){sample=gst_app_sink_try_pull_sample(as,0);if(!sample)break;Gst *b=gst_sample_get_buffer(sample);size_t n=b?gst_buffer_get_size(b):0;
            if(n&&n<262144&&n%4==0){received=activity=true;uint8_t buf[3840];unsigned volume=atomic_load(&s->muted)?0:atomic_load(&s->volume);if(volume>100)volume=100;
                for(size_t pos=0;pos<n;){size_t z=n-pos;if(z>sizeof buf)z=sizeof buf;if(gst_buffer_extract(b,pos,buf,z)!=z)break;
                    for(size_t j=0;j<z;j+=2){int16_t x=(int16_t)((unsigned)buf[j]|((unsigned)buf[j+1]<<8));int16_t v=(int16_t)((int)x*(int)volume/100);buf[j]=(uint8_t)v;buf[j+1]=(uint8_t)((uint16_t)v>>8);}
                    if(audio>=0&&send(audio,buf,z,MSG_NOSIGNAL|MSG_DONTWAIT)==(ssize_t)z)atomic_fetch_add(&s->audio_packets,1);else atomic_fetch_add(&s->audio_drops,1);pos+=z;
                }
            }gst_sample_unref(sample);}
        Gst *m=gst_bus_pop_filtered(bus,3);if(m){bool error=gst_message_has_name(m,"GstMessageError");gst_message_unref(m);if(error)goto done;result=received?0:1;break;}
        if(activity)deadline=now()+15000;
        if(now()>=deadline)goto done;
        usleep(5000);
    }
    if(atomic_load(&s->command)==WFD_STOP)result=0;
done:
    if(player)gst_element_set_state(player,1);
    if(vs)gst_object_unref(vs);
    if(as)gst_object_unref(as);
    if(bus)gst_object_unref(bus);
    if(player)gst_object_unref(player);
    if(audio>=0)close(audio);
    if(audio_pid>0){if(kill(audio_pid,SIGTERM)==0)waitpid(audio_pid,NULL,0);}
    report(s,result?WFD_ERROR:WFD_FINISHED,result?"Unsupported codec or playback failed":"Playback finished");
    munmap(s,sizeof *s);close(4);return result;
}
