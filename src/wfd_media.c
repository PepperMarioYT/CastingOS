/* Experimental Wi-Fi Display sink: RTSP over TCP + RTP/MPEG-TS over UDP.
   Media decoding occurs in a non-root GStreamer worker restricted to a private
   P2P interface and the selected source IPv4. No HDCP or remote input. */
#define _GNU_SOURCE
#include "wfd_shared.h"
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
/* Opaque GStreamer API types. No private struct layouts are used. */
typedef void Gst;
extern void gst_init(int *,char ***);
extern Gst *gst_parse_launch(const char *,void **);
extern Gst *gst_bin_get_by_name(Gst *,const char *);
extern int gst_element_set_state(Gst *,int);
extern Gst *gst_element_get_bus(Gst *);
extern Gst *gst_bus_pop_filtered(Gst *,unsigned);
extern void gst_message_unref(Gst *);
extern void gst_message_parse_error(Gst *,void **,char **);
extern void gst_object_unref(Gst *);
extern Gst *gst_app_sink_try_pull_sample(Gst *,uint64_t);
extern Gst *gst_sample_get_buffer(Gst *);
extern Gst *gst_sample_get_caps(Gst *);
extern Gst *gst_caps_get_structure(Gst *,unsigned);
extern int gst_structure_get_int(Gst *,const char *,int *);
extern void gst_sample_unref(Gst *);
extern size_t gst_buffer_get_size(Gst *);
extern size_t gst_buffer_extract(Gst *,size_t,void *,size_t);
extern Gst *gst_buffer_new_allocate(void *,size_t,void *);
extern size_t gst_buffer_fill(Gst *,size_t,const void *,size_t);
extern int gst_app_src_push_buffer(Gst *,Gst *);
extern void g_error_free(void *);
extern void g_free(void *);
#define RTSP_MAX 32768
#define RTP_PORT 19000
typedef struct {
    WfdShared *shared;
    int rtsp,rtp,rtcp,audio;
    pid_t audio_pid;
    Gst *pipeline,*input,*video,*sound,*bus;
    unsigned cseq,setup_seq,play_seq;
    bool options,playing,stop;
    char uri[512],session[96],audio_format[12],source[16];
    char buffer[RTSP_MAX+1];size_t have;
    long long last_rtsp,last_frame,last_idr;
} Sink;
static long long now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000LL+t.tv_nsec/1000000;}
static void status(Sink *s,unsigned phase,const char *msg){snprintf(s->shared->status,sizeof s->shared->status,"%s",msg);atomic_store_explicit(&s->shared->phase,phase,memory_order_release);fprintf(stderr,"Casting WFD: %s\n",msg);}
static bool send_text(int fd,const char *msg){size_t size=strlen(msg),off=0;while(off<size){ssize_t n=send(fd,msg+off,size-off,MSG_NOSIGNAL);if(n<0&&errno==EINTR)continue;if(n<=0)return false;off+=(size_t)n;}return true;}
static bool response(Sink *s,unsigned seq,int code,const char *extra,const char *body){
    char out[4096];const char *reason=code==200?"OK":code==405?"Method Not Allowed":"Bad Request";
    int n=snprintf(out,sizeof out,"RTSP/1.0 %d %s\r\nCSeq: %u\r\n%s%sContent-Length: %zu\r\n\r\n%s",code,reason,seq,extra?extra:"",body&&*body?"Content-Type: text/parameters\r\n":"",body?strlen(body):0,body?body:"");
    return n>0&&(size_t)n<sizeof out&&send_text(s->rtsp,out);
}
static bool request(Sink *s,const char *method,const char *uri,const char *headers,unsigned *seq){
    char out[1200];*seq=++s->cseq;int n=snprintf(out,sizeof out,"%s %s RTSP/1.0\r\nCSeq: %u\r\n%s\r\n",method,uri,*seq,headers?headers:"");
    return n>0&&(size_t)n<sizeof out&&send_text(s->rtsp,out);
}
static bool header(const char *msg,const char *key,char *out,size_t max){
    const char *p=strstr(msg,"\r\n");if(!p)return false;p+=2;size_t n=strlen(key);
    while(*p&&strncmp(p,"\r\n",2)){const char *e=strstr(p,"\r\n");if(!e)break;
        if((size_t)(e-p)>n&&!strncasecmp(p,key,n)&&p[n]==':'){p+=n+1;while(p<e&&(*p==' '||*p=='\t'))p++;size_t sz=(size_t)(e-p);if(!sz||sz>=max)return false;memcpy(out,p,sz);out[sz]=0;return true;}p=e+2;
    }return false;
}
static bool number(const char *p,unsigned *value){char *end;errno=0;unsigned long n=strtoul(p,&end,10);if(errno||end==p||*end||n>1000000000UL)return false;*value=(unsigned)n;return true;}
static bool param(const char *body,const char *key,char *out,size_t max){
    size_t n=strlen(key);const char *p=body;
    while(*p){const char *e=strstr(p,"\r\n");if(!e)e=p+strlen(p);
        if((size_t)(e-p)>n&&!strncasecmp(p,key,n)&&p[n]==':'){p+=n+1;while(p<e&&*p==' ')p++;size_t len=(size_t)(e-p);if(!len||len>=max)return false;memcpy(out,p,len);out[len]=0;return true;}
        p=*e?e+2:e;
    }return false;
}
static int socket_for(int type,const char *local,const char *iface,unsigned port){
    int fd=socket(AF_INET,type|SOCK_CLOEXEC,0);if(fd<0)return -1;
    if(iface&&*iface&&strcmp(iface,"-")&&setsockopt(fd,SOL_SOCKET,SO_BINDTODEVICE,iface,(socklen_t)(strlen(iface)+1))<0)goto fail;
    struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons((uint16_t)port)};
    if(inet_pton(AF_INET,local,&a.sin_addr)!=1||bind(fd,(struct sockaddr*)&a,sizeof a)<0)goto fail;
    return fd;
fail:close(fd);return -1;
}
static int connect_rtsp(const char *local,const char *iface,const char *source,unsigned port){
    struct sockaddr_in peer={.sin_family=AF_INET,.sin_port=htons((uint16_t)port)};
    if(inet_pton(AF_INET,source,&peer.sin_addr)!=1)return -1;
    for(int tries=0;tries<12;tries++){
        int fd=socket_for(SOCK_STREAM,local,iface,0);if(fd<0)return -1;
        fcntl(fd,F_SETFL,O_NONBLOCK);
        int r=connect(fd,(struct sockaddr*)&peer,sizeof peer);
        if(r<0&&errno==EINPROGRESS){struct pollfd p={fd,POLLOUT,0};int e=0;socklen_t n=sizeof e;if(poll(&p,1,1000)>0&&getsockopt(fd,SOL_SOCKET,SO_ERROR,&e,&n)==0&&!e)r=0;}
        if(r==0){fcntl(fd,F_SETFL,0);struct timeval timeout={2,0};setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout);return fd;}
        close(fd);usleep(500000);
    }return -1;
}
static bool pipeline_open(Sink *s){
    const char *video="appsrc name=rtpin is-live=true do-timestamp=true format=time max-buffers=128 leaky-type=2 caps=\"application/x-rtp,media=(string)video,clock-rate=(int)90000,encoding-name=(string)MP2T,payload=(int)33\" ! rtpjitterbuffer latency=100 drop-on-latency=false ! rtpmp2tdepay ! tsdemux name=d latency=0 "
    "d. ! video/x-h264 ! queue max-size-buffers=12 max-size-bytes=0 max-size-time=0 ! h264parse ! openh264dec ! videoconvert ! video/x-raw,format=RGB,width=[1,1280],height=[1,720] ! appsink name=video sync=false async=false max-buffers=1 drop=true";
    const char *aac=" d. ! audio/mpeg,mpegversion=(int)4 ! queue max-size-buffers=16 leaky=downstream ! aacparse ! faad ! audioconvert ! audioresample ! audio/x-raw,format=S16LE,rate=48000,channels=2,layout=interleaved ! appsink name=audio sync=false async=false max-buffers=4 drop=true";
    const char *lpcm=" d. ! audio/x-private-ts-lpcm ! queue max-size-buffers=16 leaky=downstream ! dvdlpcmdec ! audioconvert ! audioresample ! audio/x-raw,format=S16LE,rate=48000,channels=2,layout=interleaved ! appsink name=audio sync=false async=false max-buffers=4 drop=true";
    char desc[3000];snprintf(desc,sizeof desc,"%s%s",video,!strcmp(s->audio_format,"AAC")?aac:!strcmp(s->audio_format,"LPCM")?lpcm:"");
    void *error=NULL;s->pipeline=gst_parse_launch(desc,&error);
    if(error){g_error_free(error);return false;}if(!s->pipeline)return false;
    s->input=gst_bin_get_by_name(s->pipeline,"rtpin");s->video=gst_bin_get_by_name(s->pipeline,"video");
    s->sound=gst_bin_get_by_name(s->pipeline,"audio");s->bus=gst_element_get_bus(s->pipeline);
    if(!s->input||!s->video||!s->bus)return false;
    return gst_element_set_state(s->pipeline,4)!=0;
}
static bool parse_message(Sink *s,char *msg){
    char seqbuf[24];unsigned seq;if(!header(msg,"CSeq",seqbuf,sizeof seqbuf)||!number(seqbuf,&seq))return false;
    char *body=strstr(msg,"\r\n\r\n");if(!body)return false;body+=4;
    s->last_rtsp=now();
    if(!strncmp(msg,"RTSP/1.0 ",9)){
        if(strncmp(msg+9,"200",3))return false;
        if(seq==s->setup_seq){
            if(!header(msg,"Session",s->session,sizeof s->session))return false;
            s->session[strcspn(s->session,";")]=0;
            if(!s->session[0]||strspn(s->session,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")!=strlen(s->session))return false;
            char h[160];snprintf(h,sizeof h,"Session: %s\r\n",s->session);return request(s,"PLAY",s->uri,h,&s->play_seq);
        }
        if(seq==s->play_seq){s->playing=true;s->last_frame=now();status(s,WFD_PLAY,"Waiting for video from approved source");}
        return true;
    }
    if(!strncmp(msg,"OPTIONS ",8)){
        if(!response(s,seq,200,"Public: org.wfa.wfd1.0, GET_PARAMETER, SET_PARAMETER, OPTIONS, TEARDOWN\r\n",NULL))return false;
        if(!s->options){s->options=true;unsigned q;return request(s,"OPTIONS","*","Require: org.wfa.wfd1.0\r\n",&q);}
        return true;
    }
    if(!strncmp(msg,"GET_PARAMETER ",14)){
        if(!*body)return response(s,seq,200,NULL,NULL);
        char caps[1200];snprintf(caps,sizeof caps,
            "wfd_video_formats: 28 00 03 02 00000021 00000000 00000000 00 0000 0000 00 none none\r\n"
            "wfd_audio_codecs: LPCM 00000002 00, AAC 00000001 00\r\n"
            "wfd_client_rtp_ports: RTP/AVP/UDP;unicast %u 0 mode=play\r\n"
            "wfd_3d_video_formats: none\r\nwfd_content_protection: none\r\nwfd_coupled_sink: none\r\n"
            "wfd_uibc_capability: none\r\nwfd_standby_resume_capability: none\r\nwfd_connector_type: 05\r\n"
            "wfd_display_edid: none\r\n",RTP_PORT);
        return response(s,seq,200,NULL,caps);
    }
    if(!strncmp(msg,"SET_PARAMETER ",14)){
        char value[600];
        if(param(body,"wfd_presentation_URL",value,sizeof value)){
            value[strcspn(value," ")]=0;
            if(strncmp(value,"rtsp://",7)||strlen(value)>=sizeof s->uri||strpbrk(value,"\r\n\t"))return false;
            strcpy(s->uri,value);
        }
        if(param(body,"wfd_audio_codecs",value,sizeof value)){
            if(!strncmp(value,"AAC ",4))strcpy(s->audio_format,"AAC");
            else if(!strncmp(value,"LPCM ",5))strcpy(s->audio_format,"LPCM");
            else if(!strcmp(value,"none"))s->audio_format[0]=0;else return false;
        }
        if(param(body,"wfd_content_protection",value,sizeof value)&&strcmp(value,"none"))return false;
        bool trigger=param(body,"wfd_trigger_method",value,sizeof value);
        if(!response(s,seq,200,NULL,NULL))return false;
        if(trigger&&!strcmp(value,"SETUP")){
            if(!s->uri[0])snprintf(s->uri,sizeof s->uri,"rtsp://%s/wfd1.0/streamid=0",s->source);
            if(!s->pipeline&&!pipeline_open(s)){status(s,WFD_ERROR,"Media pipeline could not start");return false;}
            char h[160];snprintf(h,sizeof h,"Transport: RTP/AVP/UDP;unicast;client_port=%u-%u\r\n",RTP_PORT,RTP_PORT+1);
            return request(s,"SETUP",s->uri,h,&s->setup_seq);
        }
        if(trigger&&!strcmp(value,"TEARDOWN")){s->stop=true;return true;}
        return true;
    }
    if(!strncmp(msg,"TEARDOWN ",9)){response(s,seq,200,NULL,NULL);s->stop=true;return true;}
    return response(s,seq,405,NULL,NULL);
}
static bool read_rtsp(Sink *s){
    if(s->have==RTSP_MAX)return false;
    ssize_t n=recv(s->rtsp,s->buffer+s->have,RTSP_MAX-s->have,MSG_DONTWAIT);if(n<=0)return n<0&&(errno==EAGAIN||errno==EINTR);
    s->have+=(size_t)n;s->buffer[s->have]=0;
    while(s->have){
        char *end=strstr(s->buffer,"\r\n\r\n");if(!end)return true;
        size_t head=(size_t)(end-s->buffer)+4;char cl[24];unsigned length=0;
        if(header(s->buffer,"Content-Length",cl,sizeof cl)&&!number(cl,&length))return false;
        if(length>RTSP_MAX-head)return false;
        size_t total=head+length;if(s->have<total)return true;
        char after=s->buffer[total];s->buffer[total]=0;
        if(!parse_message(s,s->buffer))return false;
        s->buffer[total]=after;memmove(s->buffer,s->buffer+total,s->have-total);s->have-=total;s->buffer[s->have]=0;
    }return true;
}
static void receive_rtp(Sink *s){
    uint8_t packet[2048];struct sockaddr_in a;socklen_t n=sizeof a;struct in_addr expected;inet_pton(AF_INET,s->source,&expected);
    for(unsigned i=0;i<40;i++){
        ssize_t len=recvfrom(s->rtp,packet,sizeof packet,MSG_DONTWAIT,(struct sockaddr*)&a,&n);
        if(len<0)return;
        if(!s->input||a.sin_addr.s_addr!=expected.s_addr||len<12||packet[0]>>6!=2||(packet[1]&127)!=33)continue;
        Gst *b=gst_buffer_new_allocate(NULL,(size_t)len,NULL);if(b){gst_buffer_fill(b,0,packet,(size_t)len);gst_app_src_push_buffer(s->input,b);}
    }
}
static void pull_media(Sink *s){
    if(!s->pipeline)return;
    Gst *sample=gst_app_sink_try_pull_sample(s->video,0);
    if(sample){
        Gst *caps=gst_sample_get_caps(sample),*info=caps?gst_caps_get_structure(caps,0):NULL,*buf=gst_sample_get_buffer(sample);int w=0,h=0;
        if(info&&buf&&gst_structure_get_int(info,"width",&w)&&gst_structure_get_int(info,"height",&h)&&w>0&&h>0&&(unsigned)w<=WFD_W&&(unsigned)h<=WFD_H){
            size_t stride=((size_t)w*3+3)&~3u,bytes=(size_t)w*h*3;
            if(gst_buffer_get_size(buf)>=stride*(size_t)h){
                atomic_fetch_add_explicit(&s->shared->sequence,1,memory_order_acq_rel);
                if(stride==(size_t)w*3)gst_buffer_extract(buf,0,s->shared->rgb,bytes);
                else for(int y=0;y<h;y++)gst_buffer_extract(buf,(size_t)y*stride,s->shared->rgb+(size_t)y*w*3,(size_t)w*3);
                atomic_store(&s->shared->width,(unsigned)w);atomic_store(&s->shared->height,(unsigned)h);atomic_fetch_add(&s->shared->frames,1);
                atomic_fetch_add_explicit(&s->shared->sequence,1,memory_order_release);
                if(atomic_load(&s->shared->frames)==1)status(s,WFD_PLAY,"Receiving Miracast");
                s->last_frame=now();
            }
        }gst_sample_unref(sample);
    }
    if(s->sound)for(int i=0;i<5;i++){
        sample=gst_app_sink_try_pull_sample(s->sound,0);if(!sample)break;
        Gst *b=gst_sample_get_buffer(sample);size_t size=b?gst_buffer_get_size(b):0;uint8_t data[3840];
        if(size<65536&&size%4==0&&!atomic_load(&s->shared->muted)){
            unsigned volume=atomic_load(&s->shared->volume);if(volume>100)volume=100;
            for(size_t pos=0;pos<size;){size_t len=size-pos;if(len>sizeof data)len=sizeof data;
                if(gst_buffer_extract(b,pos,data,len)!=len)break;
                for(size_t j=0;j<len;j+=2){int16_t x=(int16_t)((unsigned)data[j]|((unsigned)data[j+1]<<8));int16_t y=(int16_t)((int)x*(int)volume/100);data[j]=(uint8_t)y;data[j+1]=(uint8_t)((uint16_t)y>>8);}
                if(s->audio>=0&&send(s->audio,data,len,MSG_DONTWAIT|MSG_NOSIGNAL)==(ssize_t)len)atomic_fetch_add(&s->shared->audio_packets,1);else atomic_fetch_add(&s->shared->audio_drops,1);
                pos+=len;
            }
        }gst_sample_unref(sample);
    }
    if(s->bus){Gst *m=gst_bus_pop_filtered(s->bus,2);if(m){void *e=NULL;char *debug=NULL;gst_message_parse_error(m,&e,&debug);if(debug){fprintf(stderr,"WFD GStreamer: %.200s\n",debug);g_free(debug);}if(e)g_error_free(e);gst_message_unref(m);status(s,WFD_ERROR,"Miracast decoder pipeline failed");s->stop=true;}}
}
static void audio_open(Sink *s){
    int a[2];if(socketpair(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0,a)<0)return;
    s->audio_pid=fork();
    if(s->audio_pid==0){if(dup2(a[1],0)<0)_exit(126);const char *p=getenv("WFD_AUDIO_HELPER");if(!p)p="/bin/casting-audio";const char *dev=getenv("WFD_AUDIO_DEVICE");if(dev)execl(p,p,dev,(char*)NULL);else execl(p,p,(char*)NULL);_exit(127);}
    close(a[1]);if(s->audio_pid<0){close(a[0]);return;}s->audio=a[0];
}
int main(int argc,char **argv){
    if(argc!=5){fprintf(stderr,"usage: casting-wfd-media SOURCE_IP LOCAL_IP INTERFACE PORT (shared fd 3)\n");return 2;}
    unsigned port;if(!number(argv[4],&port)||!port||port>65535||strlen(argv[1])>=16||strlen(argv[2])>=16||strlen(argv[3])>=IFNAMSIZ)return 2;
    WfdShared *shared=mmap(NULL,sizeof *shared,PROT_READ|PROT_WRITE,MAP_SHARED,3,0);if(shared==MAP_FAILED)return 2;close(3);
    Sink s={.shared=shared,.rtsp=-1,.rtp=-1,.rtcp=-1,.audio=-1};strcpy(s.source,argv[1]);
    status(&s,WFD_RTSP,"Connecting to Miracast source");
    s.rtsp=connect_rtsp(argv[2],argv[3],argv[1],port);
    s.rtp=socket_for(SOCK_DGRAM,argv[2],argv[3],RTP_PORT);s.rtcp=socket_for(SOCK_DGRAM,argv[2],argv[3],RTP_PORT+1);
    if(s.rtsp<0||s.rtp<0||s.rtcp<0){status(&s,WFD_ERROR,"Cannot open Miracast RTSP/RTP connection");goto done;}
    int receive_bytes=524288;setsockopt(s.rtp,SOL_SOCKET,SO_RCVBUF,&receive_bytes,sizeof receive_bytes);
    audio_open(&s);
    if(geteuid()==0&&(setgroups(0,NULL)||setgid(65534)||setuid(65534))){status(&s,WFD_ERROR,"Cannot drop media privileges");goto done;}
    struct rlimit lim={512u*1024u*1024u,512u*1024u*1024u},core={0,0};
    if(setrlimit(RLIMIT_AS,&lim)||setrlimit(RLIMIT_CORE,&core)||prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)){status(&s,WFD_ERROR,"Cannot restrict media worker");goto done;}
    if(access("/usr/lib/casting-gst",R_OK)==0){
        setenv("GST_PLUGIN_SYSTEM_PATH_1_0","/usr/lib/casting-gst",1);
        setenv("GST_PLUGIN_PATH_1_0","",1);
        setenv("GST_PLUGIN_SCANNER_1_0","/bin/gst-plugin-scanner",1);
        setenv("GST_REGISTRY","/tmp/casting-wfd-registry.bin",1);
    }
    gst_init(NULL,NULL);s.last_rtsp=now();
    while(!s.stop&&atomic_load(&shared->command)!=WFD_STOP){
        struct pollfd p[2]={{s.rtsp,POLLIN,0},{s.rtp,POLLIN,0}};if(poll(p,2,15)<0&&errno!=EINTR)break;
        if(p[0].revents&(POLLIN|POLLHUP|POLLERR)){if(!read_rtsp(&s)){if(atomic_load(&shared->phase)!=WFD_ERROR)status(&s,WFD_ERROR,"RTSP negotiation ended or was rejected");break;}}
        if(p[1].revents&POLLIN)receive_rtp(&s);
        pull_media(&s);
        if(s.playing&&now()-s.last_frame>2000&&now()-s.last_idr>3000){
            char q[1000];const char *body="wfd_idr_request\r\n";
            int n=snprintf(q,sizeof q,"SET_PARAMETER %s RTSP/1.0\r\nCSeq: %u\r\nContent-Type: text/parameters\r\nContent-Length: %zu\r\n\r\n%s",s.uri,++s.cseq,strlen(body),body);
            if(n>0&&(size_t)n<sizeof q)send_text(s.rtsp,q);
            s.last_idr=now();
        }
        if((!s.playing&&now()-s.last_rtsp>20000)||(s.playing&&now()-s.last_frame>12000)){status(&s,WFD_ERROR,"Miracast source timed out");break;}
    }
    if(s.session[0]){unsigned q;char h[160];snprintf(h,sizeof h,"Session: %s\r\n",s.session);request(&s,"TEARDOWN",s.uri,h,&q);}
done:
    if(s.pipeline)gst_element_set_state(s.pipeline,1);
    if(s.input)gst_object_unref(s.input);
    if(s.video)gst_object_unref(s.video);
    if(s.sound)gst_object_unref(s.sound);
    if(s.bus)gst_object_unref(s.bus);
    if(s.pipeline)gst_object_unref(s.pipeline);
    if(s.rtsp>=0)close(s.rtsp);
    if(s.rtp>=0)close(s.rtp);
    if(s.rtcp>=0)close(s.rtcp);
    if(s.audio>=0)close(s.audio);
    if(s.audio_pid>0){kill(s.audio_pid,SIGKILL);waitpid(s.audio_pid,NULL,0);}
    if(atomic_load(&shared->phase)!=WFD_ERROR)status(&s,WFD_FINISHED,"Miracast disconnected");
    return atomic_load(&shared->phase)==WFD_ERROR?1:0;
}
