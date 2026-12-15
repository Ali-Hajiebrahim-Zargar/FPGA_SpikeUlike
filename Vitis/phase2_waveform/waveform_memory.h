#ifndef PHASE2_WAVEFORM_MEMORY_H
#define PHASE2_WAVEFORM_MEMORY_H

#include <stdint.h>

#define WF_DDR_BASE          UINT32_C(0x40000000)
#define WF_DDR_LIMIT         UINT32_C(0x60000000)
#define WF_DDR_SIZE          UINT32_C(0x20000000)

#define WF_CHANNEL_COUNT     32U
#define WF_SAMPLE_BYTES      2U

#define WF_BUFFER_ALIGNMENT  64U
#define WF_AXI_BEAT_BYTES    16U
#define WF_AXI_MAX_BEATS     16U

#define WF_AXI_MAX_BURST_BYTES \
    (WF_AXI_BEAT_BYTES * WF_AXI_MAX_BEATS)

/*
 * Waveform samples are stored as unsigned 16-bit
 * little-endian DAC codes.
 *
 * Buffer addresses and allocated lengths must be
 * 64-byte aligned. Padding is not played.
 *
 * The descriptor sample count excludes padding.
 *
 * Firmware must flush the allocated waveform range
 * and complete the required memory barrier before
 * allowing the PL reader to access the buffer.
 *
 * Published buffers are immutable while playback
 * or outstanding AXI reads are active.
 *
 * AXI bursts must not cross a 4 KiB boundary.
 */

static inline int wf_range_valid(
    uint32_t address,
    uint32_t sample_count
)
{
    uint64_t bytes;
    uint64_t padded_bytes;
    uint64_t end;

    if (sample_count == 0U) {
        return 0;
    }

    if (address < WF_DDR_BASE ||
        address >= WF_DDR_LIMIT) {
        return 0;
    }

    if ((address % WF_BUFFER_ALIGNMENT) != 0U) {
        return 0;
    }

    bytes = (uint64_t)sample_count * WF_SAMPLE_BYTES;

    padded_bytes =
        (bytes + WF_BUFFER_ALIGNMENT - 1U) &
        ~((uint64_t)WF_BUFFER_ALIGNMENT - 1U);

    end = (uint64_t)address + padded_bytes;

    return end <= WF_DDR_LIMIT;
}

#endif