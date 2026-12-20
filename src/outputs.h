#ifndef CASTING_OUTPUTS_H
#define CASTING_OUTPUTS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <drm/drm.h>
#define KMS_MAX_OUTPUTS 2
typedef struct {
    uint32_t connector,crtc,handle,fb,width,height,pitch;
    struct drm_mode_modeinfo mode;
    size_t size;
    uint8_t *pixels;
    bool internal;
    char name[24];
} KmsOutput;
typedef struct {
    int fd;
    unsigned count;
    KmsOutput out[KMS_MAX_OUTPUTS];
} KmsSet;
void kms_init(KmsSet *s);
bool kms_open(KmsSet *s);
void kms_close(KmsSet *s);
bool kms_reapply(KmsSet *s);
void kms_flush(KmsSet *s,unsigned index);
uint64_t kms_signature(void);
bool kms_is_internal(unsigned type);
unsigned kms_mode_index(const struct drm_mode_modeinfo *m,unsigned count);
#endif
