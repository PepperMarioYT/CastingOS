/* Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt. */
#ifndef CASTING_MEDIA_SHARE_H
#define CASTING_MEDIA_SHARE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define SHARE_PORT 47569
#define SHARE_NAME 96
/* The connection is never accepted without an explicit local choice. */
enum share_phase {SHARE_IDLE,SHARE_HEADER,SHARE_APPROVAL,SHARE_TRANSFER,SHARE_DONE,SHARE_ERROR};
typedef struct {
    int listener,client,dir,file;
    enum share_phase phase;
    unsigned failures,progress;
    long long deadline,blocked;
    uint64_t size,received;
    unsigned char header[22+SHARE_NAME],magic[16];
    size_t have,target,magic_size;
    char name[SHARE_NAME+1],peer[16],temp[80],message[100];
} MediaShare;
void share_init(MediaShare *);
bool share_listen(MediaShare *,unsigned port);
void share_stop(MediaShare *);
bool share_name_valid(const char *);
bool share_tick(MediaShare *,const char *directory,const char *pin,bool persistent,long long now);
void share_choose(MediaShare *,bool accept,long long now);
void share_dismiss(MediaShare *);
#endif
