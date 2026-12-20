/* Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt. */
#ifndef CASTING_MEDIA_WIRE_H
#define CASTING_MEDIA_WIRE_H
#include <stdint.h>
#define MEDIA_MAX_W 1280u
#define MEDIA_MAX_H 1024u
#define MEDIA_RAW (MEDIA_MAX_W*MEDIA_MAX_H*3u)
#define MEDIA_PACKED (MEDIA_RAW+65536u)
enum { MEDIA_JPEG=1, MEDIA_H264=2, MEDIA_PNG=3 };
typedef struct {
    uint32_t codec,w,h,size;
    int32_t status;
    uint8_t packed[MEDIA_PACKED],rgb[MEDIA_RAW];
} MediaShared;
#endif
