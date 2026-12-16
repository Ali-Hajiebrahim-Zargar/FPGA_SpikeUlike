#pragma once
#include "protocol.hpp"
#include <string_view>

namespace xu5 {

constexpr std::size_t SpikeProgrammingBits = 3371;

// First chronological bit becomes bit 0 of byte 0.
// The five unused high bits of the last byte stay zero. HDL inserts C5.
inline Bytes packProgrammingBits(std::string_view bits)
{
    if (bits.size() != SpikeProgrammingBits)
        throw std::invalid_argument("Expected 3371 programming bits");

    Bytes payload((bits.size() + 7) / 8, 0);
    for (std::size_t i = 0; i < bits.size(); ++i) {
        if (bits[i] == '1')
            payload[i / 8] |= static_cast<Byte>(1u << (i % 8));
        else if (bits[i] != '0')
            throw std::invalid_argument("Programming chain contains a non-binary character");
    }
    return payload;
}

} // namespace xu5
