#pragma once
#include <array>
#include <string_view>
#include <stdexcept>
#include <cstdint>

namespace xu5 {
// Existing software mapping, shared by the GUI and recording selection.
// Physical chip address mapping has not yet been independently verified.
inline constexpr int AerAddressCount=512,AerTaxelCount=66,AerCircuitsPerTaxel=5;
enum class AerCircuit : std::uint8_t { FAEbb, FAFlood, SA, ACEHigh, ACELow };
inline constexpr std::array<std::string_view,AerCircuitsPerTaxel> AerCircuitNames{{
    "FA Ebb","FA Flood","SA","ACE High","ACE Low"
}};
inline constexpr bool validAerCircuit(AerCircuit circuit){
    return static_cast<unsigned>(circuit)<AerCircuitNames.size();
}
inline constexpr int aerAddress(int taxel,AerCircuit circuit){
    if(taxel<1||taxel>AerTaxelCount||!validAerCircuit(circuit))
        throw std::invalid_argument("Invalid AER taxel or circuit");
    return (taxel-1)*AerCircuitsPerTaxel+static_cast<int>(circuit);
}
struct AerSignal {int address=0,taxel=0;AerCircuit circuit=AerCircuit::FAEbb;};
inline constexpr bool isMappedAerAddress(int address){
    return address>=0&&address<AerTaxelCount*AerCircuitsPerTaxel;
}
inline constexpr AerSignal aerSignal(int address){
    if(address<0||address>=AerAddressCount)throw std::invalid_argument("Invalid AER address");
    return {address,isMappedAerAddress(address)?1+address/AerCircuitsPerTaxel:0,
        isMappedAerAddress(address)?static_cast<AerCircuit>(address%AerCircuitsPerTaxel):AerCircuit::FAEbb};
}
inline constexpr int aerEventAddress(std::uint32_t raw){return int(raw&0x1ffu);}
static_assert(aerAddress(1,AerCircuit::SA)==2);
static_assert(aerAddress(66,AerCircuit::ACELow)==329);
static_assert(aerSignal(330).taxel==0);
}
