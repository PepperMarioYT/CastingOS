/* Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt. */
/* ALSA playback worker: bounded S16LE stereo PCM packets, no UI blocking. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <glob.h>
#include <stdarg.h>
#include <unistd.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/prctl.h>
typedef struct snd_pcm_t snd_pcm_t;
extern int snd_pcm_open(snd_pcm_t **,const char *,int,int);
extern int snd_pcm_set_params(snd_pcm_t *,int,int,unsigned,unsigned,int,unsigned);
extern long snd_pcm_writei(snd_pcm_t *,const void *,unsigned long);
extern int snd_pcm_recover(snd_pcm_t *,int,int);
extern int snd_pcm_close(snd_pcm_t *);
extern int snd_pcm_drain(snd_pcm_t *);
extern const char *snd_strerror(int);
typedef struct snd_mixer_t snd_mixer_t;
typedef struct snd_mixer_elem_t snd_mixer_elem_t;
extern int snd_mixer_open(snd_mixer_t **,int);
extern int snd_mixer_attach(snd_mixer_t *,const char *);
extern int snd_mixer_selem_register(snd_mixer_t *,void *,void *);
extern int snd_mixer_load(snd_mixer_t *);
extern snd_mixer_elem_t *snd_mixer_first_elem(snd_mixer_t *);
extern snd_mixer_elem_t *snd_mixer_elem_next(snd_mixer_elem_t *);
extern const char *snd_mixer_selem_get_name(snd_mixer_elem_t *);
extern int snd_mixer_selem_is_active(snd_mixer_elem_t *);
extern int snd_mixer_selem_has_playback_switch(snd_mixer_elem_t *);
extern int snd_mixer_selem_has_playback_volume(snd_mixer_elem_t *);
extern int snd_mixer_selem_get_playback_volume_range(snd_mixer_elem_t *,long *,long *);
extern int snd_mixer_selem_get_playback_volume(snd_mixer_elem_t *,int,long *);
extern int snd_mixer_selem_set_playback_switch_all(snd_mixer_elem_t *,int);
extern int snd_mixer_selem_set_playback_volume_all(snd_mixer_elem_t *,long);
extern int snd_mixer_close(snd_mixer_t *);
static FILE *status_file;
static void status(const char *format,...){
    char message[160];va_list args;va_start(args,format);vsnprintf(message,sizeof message,format,args);va_end(args);
    fprintf(stderr,"Casting audio: %s\n",message);
    if(status_file){rewind(status_file);fputs(message,status_file);fputc('\n',status_file);fflush(status_file);ftruncate(fileno(status_file),ftell(status_file));}
}
static void mixer_unmute(int card){
    char name[32];snprintf(name,sizeof name,"hw:%d",card);
    snd_mixer_t *mix=NULL;
    if(snd_mixer_open(&mix,0)<0)return;
    if(snd_mixer_attach(mix,name)<0||snd_mixer_selem_register(mix,NULL,NULL)<0||snd_mixer_load(mix)<0){snd_mixer_close(mix);return;}
    const char *output[]={"Master","PCM","Speaker","Headphone","Front","DAC","Digital"};
    for(snd_mixer_elem_t *e=snd_mixer_first_elem(mix);e;e=snd_mixer_elem_next(e)){
        if(!snd_mixer_selem_is_active(e))continue;
        const char *n=snd_mixer_selem_get_name(e);int match=0;
        for(unsigned i=0;i<sizeof output/sizeof *output;i++)if(!strcmp(n,output[i]))match=1;
        if(!match)continue;
        /* Restore silent output-only controls; don't change capture, auto-mute,
           or an existing nonzero hardware volume. Digital user volume is separate. */
        if(snd_mixer_selem_has_playback_volume(e)){
            long min=0,max=0,v=0;
            if(snd_mixer_selem_get_playback_volume_range(e,&min,&max)>=0&&max>min&&
               snd_mixer_selem_get_playback_volume(e,0,&v)>=0&&v<=min)
                snd_mixer_selem_set_playback_volume_all(e,min+(max-min)*45/100);
        }
        if(snd_mixer_selem_has_playback_switch(e))snd_mixer_selem_set_playback_switch_all(e,1);
    }
    snd_mixer_close(mix);
}
static int pcm_try(snd_pcm_t **pcm,const char *name){
    int r=snd_pcm_open(pcm,name,0,0);
    if(r>=0){
        /* ALSA ABI: playback=0, S16_LE=2, RW_INTERLEAVED=3. */
        r=snd_pcm_set_params(*pcm,2,3,2,48000,1,80000);
        if(r<0){snd_pcm_close(*pcm);*pcm=NULL;}
    }
    if(r<0)fprintf(stderr,"Casting audio: %s: %s\n",name,snd_strerror(r));
    return r;
}
static int open_playback(snd_pcm_t **pcm,const char *explicit_dev,char *selected,size_t length){
    if(explicit_dev){if(pcm_try(pcm,explicit_dev)<0)return 0;snprintf(selected,length,"%s",explicit_dev);return 1;}
    int pref=0;char id[64]={0};FILE *pref_file=fopen("/run/casting-audio.device","r");if(pref_file){
        char line[24];if(fgets(line,sizeof line,pref_file))pref=atoi(line);
        if(fgets(id,sizeof id,pref_file)){id[strcspn(id,"\r\n")]=0;}fclose(pref_file);
    }
    if(id[0]&&strspn(id,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_,-")==strlen(id)){
        char dev[100];snprintf(dev,sizeof dev,"plughw:CARD=%s",id);
        /* The stable card ID is followed by a numeric device index. */
        char *comma=strchr(dev,',');if(comma){char index[16];snprintf(index,sizeof index,"%.15s",comma+1);*comma=0;size_t len=strlen(dev);snprintf(dev+len,sizeof dev-len,",DEV=%s",index);}
        if(pcm_try(pcm,dev)>=0){snprintf(selected,length,"%s",dev);return 1;}
        pref=0;
    }
    glob_t g={0};int found=0;
    if(glob("/dev/snd/pcmC*D*p",0,NULL,&g)==0){
        for(size_t i=0;i<g.gl_pathc;i++){
            int card=-1,dev=-1;char tail;
            if(sscanf(g.gl_pathv[i],"/dev/snd/pcmC%dD%dp%c",&card,&dev,&tail)!=2||card<0||dev<0)continue;
            bool hdmi=false;FILE *info=fopen("/proc/asound/pcm","r");if(info){char line[256];while(fgets(line,sizeof line,info)){int c,d;if(sscanf(line,"%d-%d:",&c,&d)==2&&c==card&&d==dev){hdmi=strcasestr(line,"HDMI")!=NULL;break;}}fclose(info);}
            if((pref==1&&!hdmi)||(pref==2&&hdmi))continue;
            char name[40];snprintf(name,sizeof name,"plughw:%d,%d",card,dev);
            if(pcm_try(pcm,name)<0)continue;
            mixer_unmute(card);snprintf(selected,length,"%s",name);found=1;break;
        }
    }
    globfree(&g);
    if(!found&&!pref&&pcm_try(pcm,"default")>=0){snprintf(selected,length,"default");found=1;}
    return found;
}
static uint32_t le32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static unsigned le16(const uint8_t *p){return p[0]|((unsigned)p[1]<<8);}
static FILE *wav_open(const char *path,uint32_t *left){
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);if(fd<0)return NULL;
    struct stat st;if(fstat(fd,&st)||!S_ISREG(st.st_mode)){close(fd);return NULL;}
    FILE *f=fdopen(fd,"rb");if(!f){close(fd);return NULL;}
    uint8_t b[16];int format_ok=0;
    if(fread(b,1,12,f)!=12||memcmp(b,"RIFF",4)||memcmp(b+8,"WAVE",4))goto fail;
    for(int i=0;i<128;i++){
        if(fread(b,1,8,f)!=8)goto fail;
        uint32_t n=le32(b+4);
        if(n>0x7fffffff)goto fail;
        if(!memcmp(b,"fmt ",4)){
            if(n<16||fread(b,1,16,f)!=16)goto fail;
            format_ok=le16(b)==1&&le16(b+2)==2&&le32(b+4)==48000&&le16(b+14)==16&&le16(b+12)==4;
            if(fseek(f,(long)(n-16)+(n&1),SEEK_CUR))goto fail;
        }else if(!memcmp(b,"data",4)){
            if(!format_ok||n%4||!n)goto fail;
            *left=n;return f;
        }else if(fseek(f,(long)n+(n&1),SEEK_CUR))goto fail;
    }
fail:fclose(f);return NULL;
}
int main(int argc,char **argv){
    if(prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0))return 2;
    if(geteuid()==0)status_file=fopen("/run/casting-audio.status","w");
    snd_pcm_t *pcm=NULL;FILE *wav=NULL;uint32_t remaining=0;
    int chime=argc==2&&!strcmp(argv[1],"--connect-chime")?1:argc==2&&!strcmp(argv[1],"--disconnect-chime")?2:0;
    int test=(argc==2&&!strcmp(argv[1],"--test-tone"))||chime;
    if(argc==2&&!strcmp(argv[1],"--list")){
        glob_t g={0};if(glob("/dev/snd/pcmC*D*p",0,NULL,&g)==0){for(size_t i=0;i<g.gl_pathc;i++)puts(g.gl_pathv[i]);}else puts("No ALSA playback devices detected");
        globfree(&g);return 0;
    }
    if(argc==3&&!strcmp(argv[1],"--wav")){wav=wav_open(argv[2],&remaining);if(!wav){status("Unsupported WAV");return 5;}}
    const char *dev=argc==2&&!test?argv[1]:NULL;
    char selected[80]="";
    if(!open_playback(&pcm,dev,selected,sizeof selected)){status("No usable ALSA playback device");if(wav)fclose(wav);return 3;}
    status("Opened %s (48 kHz stereo)",selected);
    if(geteuid()==0&&(setgroups(0,NULL)||setgid(65534)||setuid(65534))){status("Cannot drop playback privileges");snd_pcm_close(pcm);if(wav)fclose(wav);return 2;}
    unsigned char buf[3840];ssize_t n;
    int volume=100;
    if(wav||test){FILE *v=fopen("/run/casting-audio.volume","r");if(v){if(fscanf(v,"%d",&volume)!=1)volume=75;fclose(v);}if(volume<0)volume=0;if(volume>100)volume=100;}int result=0,started=0;unsigned tone=0;
    while(1){
        if(test){
            if(tone>=(chime?7u:50u))break;
            /* One second, low-level square-wave test; not continuous playback. */
            for(unsigned i=0;i<960;i++){unsigned t=tone*960u+i,period=chime?(chime==1?(tone<3?100u:75u):(tone<3?75u:100u)):120u;int16_t sample=(t%period<period/2?400:-400);if(chime){unsigned env=t<480?t:6720-t<480?6720-t:480;sample=(int16_t)(sample*(int)env/480);}for(unsigned ch=0;ch<2;ch++){buf[i*4+ch*2]=(uint8_t)sample;buf[i*4+ch*2+1]=(uint8_t)((uint16_t)sample>>8);}}
            tone++;n=sizeof buf;
        }else if(wav){if(!remaining)break;size_t count=remaining<sizeof buf?remaining:sizeof buf;n=(ssize_t)fread(buf,1,count,wav);if(n!=(ssize_t)count){result=5;break;}remaining-=(uint32_t)n;}
        else n=recv(0,buf,sizeof buf,0);
        if(n<=0)break;
        if(n%4)continue;
        if(wav||test){
            /* Stream PCM is already volume-adjusted by the receiver. */
            for(ssize_t i=0;i<n;i+=2){int16_t a=(int16_t)((unsigned)buf[i]|((unsigned)buf[i+1]<<8));int16_t b=(int16_t)((int)a*volume/100);buf[i]=(uint8_t)b;buf[i+1]=(uint8_t)((uint16_t)b>>8);}
        }
        size_t frames=(size_t)n/4,done=0;unsigned recoveries=0;
        while(done<frames){
            long ret=snd_pcm_writei(pcm,buf+done*4,frames-done);
            if(ret<0){if(++recoveries>3||snd_pcm_recover(pcm,(int)ret,1)<0){status("ALSA write failed: %s",snd_strerror((int)ret));result=6;goto end;}if(!wav&&!test)break;continue;}
            if(ret==0)break;
            done+=(size_t)ret;
            if(!started){started=1;status("Writing PCM to %s",selected);}
        }
    }
end:
    if((wav||test)&&result==0)snd_pcm_drain(pcm);
    snd_pcm_close(pcm);if(wav)fclose(wav);
    if(test&&result==0)status("Test tone sent to %s",selected);
    if(status_file)fclose(status_file);
    return result;
}
