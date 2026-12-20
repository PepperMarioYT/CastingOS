#ifndef WFD_CLIENT_H
#define WFD_CLIENT_H
#include "wfd_shared.h"
#include <stdbool.h>
#include <sys/types.h>
typedef struct {
    WfdShared *shared;
    pid_t pid;
    uint32_t sequence,width,height,phase,frames,audio_packets,audio_drops;
    uint8_t *rgb;
    bool frame_ready;
    char status[160],peer[24];
} WfdClient;
void wfd_init(WfdClient *w);
bool wfd_start(WfdClient *w);
bool files_start(WfdClient *w,const char *path);
void wfd_stop(WfdClient *w);
bool wfd_tick(WfdClient *w,unsigned volume,bool muted);
void wfd_command(WfdClient *w,unsigned command);
#endif
