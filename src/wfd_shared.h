#ifndef WFD_SHARED_H
#define WFD_SHARED_H
#include <stdatomic.h>
#include <stdint.h>
#define WFD_W 1280u
#define WFD_H 720u
#define WFD_RGB (WFD_W*WFD_H*3u)
enum WfdPhase { WFD_IDLE,WFD_SEARCH,WFD_APPROVAL,WFD_LINK,WFD_RTSP,WFD_PLAY,WFD_ERROR,WFD_FINISHED };
enum WfdCommand { WFD_NONE,WFD_ACCEPT,WFD_REJECT,WFD_STOP };
typedef struct {
    _Atomic uint32_t phase,command,sequence,width,height,frames,audio_packets,audio_drops,volume,muted;
    char status[160],peer[24];
    uint8_t rgb[WFD_RGB];
} WfdShared;
#endif
