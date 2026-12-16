#include "dac_channel_selection.hpp"
#include <iostream>
using namespace xu5;
static_assert(dacChipMask(0x80030201u,0)==0x01);
static_assert(dacChipMask(0x80030201u,1)==0x02);
static_assert(dacChipMask(0x80030201u,2)==0x03);
static_assert(dacChipMask(0x80030201u,3)==0x80);
static_assert(dacChipMask(0xffffffffu,4)==0);
static_assert(dacChipMask(0,0)==0);
static_assert(dacToggleChip(0x80000001u,1)==0x8000ff01u);
static_assert(dacToggleChip(0x8000ff01u,1)==0x80000001u);
static_assert(dacToggleChip(0,3)==0xff000000u);
static_assert(dacToggleChip(0xffffffffu,3)==0x00ffffffu);
static_assert(dacToggleChip(1,4)==1);
static_assert(dacAwaitingActive(0x80030201u,0x80000200u)==0x00030001u);
static_assert(dacAwaitingInactive(0x80030201u,0x80000200u)==0x80000200u);
static_assert(dacAwaitingInactive(0xffffffffu,0)==0);
static_assert(dacAwaitingActive(0xffffffffu,0xffffffffu)==0);
int main(){std::cout<<"DAC_CHANNEL_SELECTION_TEST_PASS\n";}
