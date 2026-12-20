#ifndef CASTING_FILE_TYPES_H
#define CASTING_FILE_TYPES_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>
enum FileKind {FILE_UNKNOWN,FILE_IMAGE,FILE_AUDIO,FILE_VIDEO};
static inline const char *file_ext(const char *name){const char *e=strrchr(name,'.');return e?e:"";}
static inline enum FileKind file_kind(const char *name){
    const char *e=file_ext(name);
    const char *images[]={".jpg",".jpeg",".png",".webp",".bmp",".gif",NULL};
    const char *audio[]={".wav",".mp3",".flac",".ogg",NULL};
    const char *video[]={".mp4",".mkv",".webm",NULL};
    for(int i=0;images[i];i++)if(!strcasecmp(e,images[i]))return FILE_IMAGE;
    for(int i=0;audio[i];i++)if(!strcasecmp(e,audio[i]))return FILE_AUDIO;
    for(int i=0;video[i];i++)if(!strcasecmp(e,video[i]))return FILE_VIDEO;
    return FILE_UNKNOWN;
}
static inline bool file_magic(const char *name,const unsigned char *p,size_t n){
    const char *e=file_ext(name);if(n<12)return false;
    if(!strcasecmp(e,".jpg")||!strcasecmp(e,".jpeg"))return p[0]==255&&p[1]==216&&p[2]==255;
    if(!strcasecmp(e,".png"))return n>=16&&!memcmp(p,"\x89PNG\r\n\x1a\n",8)&&!memcmp(p+12,"IHDR",4);
    if(!strcasecmp(e,".webp"))return !memcmp(p,"RIFF",4)&&!memcmp(p+8,"WEBP",4);
    if(!strcasecmp(e,".bmp"))return !memcmp(p,"BM",2);
    if(!strcasecmp(e,".gif"))return !memcmp(p,"GIF87a",6)||!memcmp(p,"GIF89a",6);
    if(!strcasecmp(e,".wav"))return !memcmp(p,"RIFF",4)&&!memcmp(p+8,"WAVE",4);
    if(!strcasecmp(e,".mp3"))return !memcmp(p,"ID3",3)||(p[0]==255&&(p[1]&0xe0)==0xe0);
    if(!strcasecmp(e,".flac"))return !memcmp(p,"fLaC",4);
    if(!strcasecmp(e,".ogg"))return !memcmp(p,"OggS",4);
    if(!strcasecmp(e,".mp4"))return !memcmp(p+4,"ftyp",4);
    if(!strcasecmp(e,".mkv")||!strcasecmp(e,".webm"))return !memcmp(p,"\x1a\x45\xdf\xa3",4);
    return false;
}
#endif
