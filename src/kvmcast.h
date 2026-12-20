/* Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt. */
#ifndef KVMCAST_H
#define KVMCAST_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
#include "media_wire.h"
#define KVC_PORT 47567
#define KVC_DISCOVERY_PORT 47568
#define KVC_MAX_W MEDIA_MAX_W
#define KVC_MAX_H MEDIA_MAX_H
#define KVC_JPEG 1u
#define KVC_H264 2u
#define KVC_AUDIO 4u
#define KVC_LEGACY 8u
#define KVC_FLOW 16u
typedef struct {
    int listener,client,discovery,media_fd,audio_fd;
    pid_t media_pid,audio_pid;
    MediaShared *media;
    char pin[9];
    uint8_t header[12], *packed, *rgb;
    size_t have,target,packed_size,packed_capacity,rgb_capacity;
    unsigned width,height,next_width,next_height,kind,version,port,caps,volume;
    int stage;
    bool authenticated,frame_ready,audio_failed,discovery_enabled,muted,flow,ack_pending;
    unsigned display_w,display_h,decode_ms;
    unsigned failed,frames,audio_packets, audio_drops,last_codec;
    uint64_t bytes;
    long long deadline,lock_until,last_discovery,frame_begin;
} Kvc;
void kvc_init(Kvc *k);
bool kvc_start(Kvc *k,unsigned port);
void kvc_stop(Kvc *k);
void kvc_disconnect(Kvc *k);
void kvc_accept(Kvc *k);
void kvc_receive(Kvc *k);
void kvc_feedback(Kvc *k);
void kvc_set_display(Kvc *k,unsigned w,unsigned h);
void kvc_expire(Kvc *k);
void kvc_discover(Kvc *k);
void kvc_set_discovery(Kvc *k,bool enabled);
void kvc_volume(Kvc *k,unsigned volume,bool muted);
bool kvc_local_jpeg(Kvc *k,const char *path);
long long kvc_now(void);
bool kvc_ipv4(char *out,size_t length);
#endif
