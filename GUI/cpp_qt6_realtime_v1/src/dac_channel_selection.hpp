#pragma once
#include <cstdint>

namespace xu5 {
// Scheduler bit 8*chip+channel, with four zero-based chips and eight channels.
constexpr std::uint8_t dacChipMask(std::uint32_t selection,unsigned chip){
    return chip<4?static_cast<std::uint8_t>((selection>>(8*chip))&0xffu):0;
}
constexpr std::uint32_t dacToggleChip(std::uint32_t selection,unsigned chip){
    if(chip>=4)return selection;
    const auto group=std::uint32_t(0xff)<<(8*chip);
    return (selection&group)==group?selection&~group:selection|group;
}
// A fresh scheduler readback resolves only the requested bits that match.
constexpr std::uint32_t dacAwaitingActive(std::uint32_t pending,std::uint32_t active){return pending&~active;}
constexpr std::uint32_t dacAwaitingInactive(std::uint32_t pending,std::uint32_t active){return pending&active;}
} // namespace xu5
