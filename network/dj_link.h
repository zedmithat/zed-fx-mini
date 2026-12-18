#ifndef DJ_LINK_H
#define DJ_LINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Single foreground owner. No audio clock or effect controls are modified. */
typedef enum { DJ_DISABLED, DJ_ETH_ERROR, DJ_NO_CABLE, DJ_WAIT_PLAYER, DJ_WAIT_BEAT, DJ_LIVE } DjStatus;
typedef struct {
    DjStatus status;
    uint32_t last_seen_ms, last_beat_ms, source_ip;
    uint32_t frames, announcements, beats, bpm100;
    uint8_t player, beat;
} DjLink;

void dj_link_update(DjLink *link, bool carrier, uint32_t now);
bool dj_link_receive(DjLink *link, const uint8_t *frame, size_t len, uint32_t now);

#endif
