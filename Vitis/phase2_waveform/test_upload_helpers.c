#include "phase2_waveform_upload.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    wf_slot s[32]={{0}};
    assert(wf_padded_bytes(0)==0);
    assert(wf_padded_bytes(1)==64);
    assert(wf_padded_bytes(257)==576);
    assert(wf_padded_bytes(268435456)==WF_CAPACITY);
    assert(wf_padded_bytes(268435457)==0);
    assert(wf_padded_bytes(0xffffffffU)==0);
    assert(wf_allocate(s,WF_CAPACITY)==WF_BASE);
    s[0].addr=WF_BASE;s[0].bytes=64;s[0].state=WF_PENDING;
    s[1].addr=WF_BASE+128;s[1].bytes=64;s[1].state=WF_UNCERTAIN;
    assert(wf_allocate(s,64)==WF_BASE+64);
    assert(wf_allocate(s,128)==WF_BASE+192);
    s[0].state=WF_FREE;assert(wf_allocate(s,128)==WF_BASE);
    uint32_t crc=0xffffffff;
    const char *x="123456789";
    for(unsigned i=0;i<9;i++)crc=wf_crc_byte(crc,(uint8_t)x[i]);
    assert((crc^0xffffffffU)==0xcbf43926U);
    uint8_t v[4];wf_put32(v,0xdeadbeefU);assert(wf_be32(v)==0xdeadbeefU);
    puts("PHASE2_ALLOCATOR_CRC_TEST_PASS");return 0;
}
