#include "dj_link.h"
#include <string.h>

static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] << 8 | p[1]);
}

void dj_link_update(DjLink *s, bool carrier, uint32_t now)
{
    if (!carrier || !s->player || now - s->last_seen_ms >= 5000u) {
        s->status = carrier ? DJ_WAIT_PLAYER : DJ_NO_CABLE;
        s->player = s->beat = 0;
        s->source_ip = s->bpm100 = 0;
    } else if (s->status == DJ_LIVE) {
        /* Allow one missed packet. Never synthesize a beat during a pause. */
        uint32_t timeout = 15000000u / s->bpm100;
        if (timeout < 1000u) timeout = 1000u;
        if (timeout > 3000u) timeout = 3000u;
        if (now - s->last_beat_ms >= timeout) {
            s->status = DJ_WAIT_BEAT;
            s->beat = 0;
            s->bpm100 = 0;
        }
    }
}

bool dj_link_receive(DjLink *s, const uint8_t *frame, size_t len, uint32_t now)
{
    static const uint8_t magic[] = "Qspt1WmJOL";
    if (s->status < DJ_WAIT_PLAYER || len < 14u) return false;
    ++s->frames;
    size_t offset = be16(frame + 12) == 0x8100 ? 18u : 14u;
    if (len < offset + 20u || be16(frame + offset - 2) != 0x0800) return false;
    const uint8_t *ip = frame + offset;
    unsigned ihl = (ip[0] & 15u) * 4u, total = be16(ip + 2);
    if (ip[0] >> 4 != 4 || ihl < 20u || ip[9] != 17 || (be16(ip + 6) & 0x3fffu) ||
        total < ihl + 8u + 11u || total > len - offset) return false;
    const uint8_t *udp = ip + ihl;
    unsigned port = be16(udp + 2), bytes = be16(udp + 4);
    if (bytes != total - ihl) return false;
    const uint8_t *p = udp + 8;
    if (memcmp(p, magic, sizeof magic - 1u)) return false;
    /* PRO DJ LINK keep-alives and beats have different player number offsets. */
    bool keepalive = port == 50000 && p[10] == 0x06 && bytes == 8 + 0x36;
    bool beat = port == 50001 && p[10] == 0x28 && bytes == 8 + 0x60;
    if (!keepalive && !beat) return false;
    uint8_t player = p[keepalive ? 0x24 : 0x21];
    uint32_t source = (uint32_t)be16(ip + 12) << 16 | be16(ip + 14);
    if (!player || player > 6) return false;
    if (s->status == DJ_LIVE && (s->source_ip != source || s->player != player)) return false;
    if (beat) {
        uint32_t pitch = (uint32_t)p[0x55] << 16 | be16(p + 0x56);
        uint32_t bpm = be16(p + 0x5a);
        uint8_t pos = p[0x5c];
        if (pos < 1 || pos > 4 || !bpm || bpm == 0xffff || !pitch || pitch > 0x200000u)
            return false;
        /* Unity pitch is 2^20. Round only after applying the tempo fader. */
        uint32_t effective = (uint32_t)(((uint64_t)bpm * pitch + 0x80000u) >> 20);
        if (!effective || effective > 99999u) return false;
        s->bpm100 = effective;
        s->beat = pos;
        s->last_beat_ms = now;
        s->status = DJ_LIVE;
        ++s->beats;
    } else {
        if (s->status != DJ_LIVE) s->status = DJ_WAIT_BEAT;
        ++s->announcements;
    }
    s->player = player;
    s->source_ip = source;
    s->last_seen_ms = now;
    return true;
}
