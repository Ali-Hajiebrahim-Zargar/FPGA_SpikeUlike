#ifndef PHASE2_WAVEFORM_UPLOAD_H
#define PHASE2_WAVEFORM_UPLOAD_H
#include <stdint.h>
#include <stddef.h>

#define WF_BASE UINT32_C(0x40000000)
#define WF_LIMIT UINT32_C(0x60000000)
#define WF_CAPACITY (WF_LIMIT-WF_BASE)
enum { WF_FREE, WF_UPLOADING, WF_PENDING, WF_PUBLISHED, WF_UNCERTAIN };
typedef struct {
    uint32_t addr, bytes, samples, received, period, expected_crc, crc;
    uint8_t token, loop, state;
} wf_slot;
static inline uint32_t wf_be32(const uint8_t *p) {
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}
static inline void wf_put32(uint8_t *p,uint32_t v) {
    p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;
}
static inline uint32_t wf_crc_byte(uint32_t c,uint8_t b) {
    c^=b;
    for(unsigned i=0;i<8;i++) c=(c>>1)^((0U-(c&1U))&UINT32_C(0xedb88320));
    return c;
}
static inline uint32_t wf_padded_bytes(uint32_t samples) {
    uint64_t n=((uint64_t)samples*2U+63U)&~UINT64_C(63);
    return samples && n<=WF_CAPACITY?(uint32_t)n:0U;
}
/* First-fit across all 32 live reservations; no fixed per-channel partition. */
static inline uint32_t wf_allocate(const wf_slot slots[32],uint32_t bytes) {
    if(!bytes || bytes>WF_CAPACITY || (bytes&63U))return 0;
    uint32_t at=WF_BASE;
    while((uint64_t)at+bytes<=WF_LIMIT) {
        uint32_t next=at;
        for(unsigned i=0;i<32;i++) {
            if(slots[i].state!=WF_FREE &&
               (uint64_t)at+bytes>slots[i].addr &&
               (uint64_t)slots[i].addr+slots[i].bytes>at) {
                uint32_t end=slots[i].addr+slots[i].bytes;
                if(end>next)next=end;
            }
        }
        if(next==at)return at;
        at=next;
    }
    return 0;
}
#endif
