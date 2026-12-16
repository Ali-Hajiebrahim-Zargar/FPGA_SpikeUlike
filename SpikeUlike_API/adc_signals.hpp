#pragma once
// Signal registry transcribed from user-supplied spikeulike_adc_signals.json.
// VA1..VA6 = telemetry CH1..6; VB1..VB6 = telemetry CH7..12.
// Names describe the wired PCB signals, not measured continuity or firmware mode.
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string_view>

namespace xu5 {
struct AdcSignal {
    std::string_view id, name, circuit, chipPin, input, unit, description;
    int adc, channel;
};
inline constexpr std::array<AdcSignal,48> AdcSignals{{
    {"taxel_inputs.taxel_44", "taxel_pad<44>", "Taxel Inputs", "taxel_pad<44>", "VA1", "V", "Taxel 44 voltage via daughter-board BUFF1_OUT1; requires closed jumper J36.", 1, 1},
    {"taxel_inputs.taxel_45", "taxel_pad<45>", "Taxel Inputs", "taxel_pad<45>", "VA2", "V", "Taxel 45 voltage via daughter-board BUFF1_OUT2; requires closed jumper J29.", 1, 2},
    {"taxel_inputs.taxel_47", "taxel_pad<47>", "Taxel Inputs", "taxel_pad<47>", "VA3", "V", "Taxel 47 voltage via daughter-board BUFF1_OUT4; requires closed jumper J28.", 1, 3},
    {"taxel_inputs.taxel_46", "taxel_pad<46>", "Taxel Inputs", "taxel_pad<46>", "VA4", "V", "Taxel 46 voltage via daughter-board BUFF1_OUT3; requires closed jumper J24.", 1, 4},
    {"voltage_generator.vb_ext", "vb_ext", "Voltage Generator", "vb_ext", "VA5", "V", "External bias voltage.", 1, 5},
    {"voltage_generator.vb_dc", "vb_dc", "Voltage Generator", "vb_dc", "VA6", "V", "DC bias voltage.", 1, 6},
    {"grn_fed.fac", "grn_fed_ana_fac", "GRN FED", "grn_fed_ana_fac", "VB1", "V", "FED facilitation analog signal.", 1, 7},
    {"grn_rnz.wta_thr", "grn_rnz_ana_wta_thr", "GRN RNZ", "grn_rnz_ana_wta_thr", "VB2", "V", "RNZ winner-take-all threshold voltage.", 1, 8},
    {"grn_fed.syn", "grn_fed_ana_syn", "GRN FED", "grn_fed_ana_syn", "VB3", "V", "FED synaptic analog signal.", 1, 9},
    {"grn_rnz.gain_src", "grn_rnz_ana_gain_src", "GRN RNZ", "grn_rnz_ana_gain_src", "VB4", "V", "RNZ gain-source analog signal.", 1, 10},
    {"grn_fed.vmem_osc", "grn_fed_ana_vmem_osc", "GRN FED", "grn_fed_ana_vmem_osc", "VB5", "V", "FED oscillator membrane voltage.", 1, 11},
    {"grn_rnz.vmem", "grn_rnz_ana_vmem", "GRN RNZ", "grn_rnz_ana_vmem", "VB6", "V", "RNZ membrane voltage.", 1, 12},
    {"grn_fed.vmem_tde", "grn_fed_ana_vmem_tde", "GRN FED", "grn_fed_ana_vmem_tde", "VA1", "V", "FED time-difference encoder membrane voltage.", 2, 1},
    {"grn_fed.tde", "grn_fed_ana_tde", "GRN FED", "grn_fed_ana_tde", "VA2", "V", "FED time-difference encoder analog signal.", 2, 2},
    {"test_circuits.neuron_out_2", "tst_neuron_out_buf<2>", "Test Circuits", "tst_neuron_out_buf<2>", "VA3", "V", "Buffered test neuron output 2.", 2, 3},
    {"test_circuits.dbg_ana_7", "tst_dbg_ana_buf<7>", "Test Circuits", "tst_dbg_ana_buf<7>", "VA4", "V", "Test-circuit analog debug output 7; deeper internal signal name not verified.", 2, 4},
    {"test_circuits.diff_out_2", "tst_diff_out_buf<2>", "Test Circuits", "tst_diff_out_buf<2>", "VA5", "V", "Buffered test differentiator output 2.", 2, 5},
    {"test_circuits.dbg_ana_6", "tst_dbg_ana_buf<6>", "Test Circuits", "tst_dbg_ana_buf<6>", "VA6", "V", "Test-circuit analog debug output 6; deeper internal signal name not verified.", 2, 6},
    {"test_circuits.dbg_ana_5", "tst_dbg_ana_buf<5>", "Test Circuits", "tst_dbg_ana_buf<5>", "VB1", "V", "Test-circuit analog debug output 5; deeper internal signal name not verified.", 2, 7},
    {"test_circuits.neuron_out_1", "tst_neuron_out_buf<1>", "Test Circuits", "tst_neuron_out_buf<1>", "VB2", "V", "Buffered test neuron output 1.", 2, 8},
    {"test_circuits.diff_out_1", "tst_diff_out_buf<1>", "Test Circuits", "tst_diff_out_buf<1>", "VB3", "V", "Buffered test differentiator output 1.", 2, 9},
    {"test_circuits.dbg_ana_2", "tst_dbg_ana_buf<2>", "Test Circuits", "tst_dbg_ana_buf<2>", "VB4", "V", "Test-circuit analog debug output 2; deeper internal signal name not verified.", 2, 10},
    {"test_circuits.dbg_ana_4", "tst_dbg_ana_buf<4>", "Test Circuits", "tst_dbg_ana_buf<4>", "VB5", "V", "Test-circuit analog debug output 4; deeper internal signal name not verified.", 2, 11},
    {"test_circuits.dbg_ana_3", "tst_dbg_ana_buf<3>", "Test Circuits", "tst_dbg_ana_buf<3>", "VB6", "V", "Test-circuit analog debug output 3; deeper internal signal name not verified.", 2, 12},
    {"test_circuits.dbg_ana_1", "tst_dbg_ana_buf<1>", "Test Circuits", "tst_dbg_ana_buf<1>", "VA1", "V", "Test-circuit analog debug output 1; deeper internal signal name not verified.", 3, 1},
    {"input_stage.in_insulated", "dbg_ana_in_insulated", "Input Stage", "dbg_ana_buf<23>", "VA2", "V", "Insulated input analog node.", 3, 2},
    {"ace.m2", "dbg_ana_ace_m2", "ACE", "dbg_ana_buf<21>", "VA3", "V", "ACE M2 analog node.", 3, 3},
    {"ace.comp", "dbg_ana_ace_comp", "ACE", "dbg_ana_buf<19>", "VA4", "V", "ACE comparator analog node.", 3, 4},
    {"sa.neuron_in", "dbg_ana_sa_neuron_in", "SA", "dbg_ana_buf<17>", "VA5", "V", "SA neuron input voltage. Requires jumper J63 in position 1-2.", 3, 5},
    {"ace.ref", "dbg_ana_ace_ref", "ACE", "dbg_ana_buf<22>", "VA6", "V", "ACE reference voltage. Requires jumper J64 in position 1-2.", 3, 6},
    {"ace.m1", "dbg_ana_ace_m1", "ACE", "dbg_ana_buf<20>", "VB1", "V", "ACE M1 analog node. Requires jumper J65 in position 1-2.", 3, 7},
    {"sa.mem", "dbg_ana_sa_mem", "SA", "dbg_ana_buf<15>", "VB2", "V", "SA membrane voltage. Requires jumper J66 in position 1-2.", 3, 8},
    {"sa.v_p", "dbg_ana_sa_v_p", "SA", "dbg_ana_buf<16>", "VB3", "V", "SA v_p analog node. Requires jumper J67 in position 1-2.", 3, 9},
    {"sa.spike", "dbg_ana_sa_spike", "SA", "dbg_ana_buf<18>", "VB4", "V", "SA spike analog debug voltage. Requires jumper J68 in position 1-2.", 3, 10},
    {"sa.lrst_int", "dbg_ana_sa_lrst_int", "SA", "dbg_ana_buf<14>", "VB5", "V", "SA internal local reset analog node. Requires jumper J69 in position 1-2.", 3, 11},
    {"sa.in", "dbg_ana_sa_in", "SA", "dbg_ana_buf<13>", "VB6", "V", "SA input voltage. Requires jumper J70 in position 1-2.", 3, 12},
    {"sa.adap", "dbg_ana_sa_adap", "SA", "dbg_ana_buf<11>", "VA1", "V", "SA adaptation analog node. Requires jumper J62 in position 1-2.", 4, 1},
    {"fa.lrst_int", "dbg_ana_fa_lrst_int", "FA", "dbg_ana_buf<7>", "VA2", "V", "FA internal local reset analog node. Requires jumper J61 in position 1-2.", 4, 2},
    {"fa.ebb_int", "dbg_ana_fa_ebb_int", "FA", "dbg_ana_buf<5>", "VA3", "V", "FA internal ebb analog node. Requires jumper J60 in position 1-2.", 4, 3},
    {"fa.in", "dbg_ana_fa_in", "FA", "dbg_ana_buf<9>", "VA4", "V", "FA input voltage. Requires jumper J59 in position 1-2.", 4, 4},
    {"sa.diff", "dbg_ana_sa_diff", "SA", "dbg_ana_buf<12>", "VA5", "V", "SA differential analog node. Requires jumper J58 in position 1-2.", 4, 5},
    {"fa.arb_int0_b", "dbg_ana_fa_arb_int0_b", "FA", "dbg_ana_buf<1>", "VA6", "V", "FA arbiter internal node 0, complementary signal. Requires jumper J57 in position 1-2.", 4, 6},
    {"fa.spike_flood", "dbg_ana_fa_spike_flood", "FA", "dbg_ana_buf<3>", "VB1", "V", "FA flood spike analog debug voltage. Requires jumper J56 in position 1-2.", 4, 7},
    {"fa.spike_ebb", "dbg_ana_fa_spike_ebb", "FA", "dbg_ana_buf<6>", "VB2", "V", "FA ebb spike analog debug voltage. Requires jumper J55 in position 1-2.", 4, 8},
    {"sa.v_m", "dbg_ana_sa_v_m", "SA", "dbg_ana_buf<10>", "VB3", "V", "SA v_m analog node.", 4, 9},
    {"fa.arb_int1_b", "dbg_ana_fa_arb_int1_b", "FA", "dbg_ana_buf<2>", "VB4", "V", "FA arbiter internal node 1, complementary signal.", 4, 10},
    {"fa.flood_int", "dbg_ana_fa_flood_int", "FA", "dbg_ana_buf<8>", "VB5", "V", "FA internal flood analog node.", 4, 11},
    {"fa.diff", "dbg_ana_fa_diff", "FA", "dbg_ana_buf<4>", "VB6", "V", "FA differential analog node.", 4, 12},
}};
constexpr const AdcSignal* findAdcSignal(int adc,int channel) {
    for(const auto& signal:AdcSignals)
        if(signal.adc==adc&&signal.channel==channel)return &signal;
    return nullptr;
}
constexpr const AdcSignal* findAdcSignal(std::string_view id) {
    for(const auto& signal:AdcSignals)if(signal.id==id)return &signal;
    return nullptr;
}
inline const AdcSignal& requireAdcSignal(std::string_view id) {
    if(const auto* signal=findAdcSignal(id))return *signal;
    throw std::invalid_argument("Unknown ADC signal ID");
}
// Internal mask bit 0..5; enableAdcPairs performs wire bit reversal.
constexpr std::uint8_t adcSignalPairBit(int channel) {
    return channel>=1&&channel<=12?std::uint8_t(1u<<((channel-1)%6)):0;
}
constexpr std::uint8_t adcPairsForChannels(std::uint16_t channels) {
    return std::uint8_t((channels|(channels>>6))&0x3f);
}
constexpr bool validAdcSignalRegistry() {
    for(std::size_t i=0;i<AdcSignals.size();++i){
        const auto& s=AdcSignals[i];
        if(s.adc<1||s.adc>4||s.channel<1||s.channel>12||s.id.empty()||
           s.name.empty()||s.circuit.empty()||s.input.size()!=3||
           s.input[0]!='V'||s.input[1]!=(s.channel<=6?'A':'B')||
           s.input[2]!=char('1'+(s.channel-1)%6))return false;
        for(std::size_t j=0;j<i;++j){
            const auto& t=AdcSignals[j];
            if(s.id==t.id||(s.adc==t.adc&&s.channel==t.channel))return false;
        }
    }
    return true;
}
static_assert(validAdcSignalRegistry(),"ADC signal registry must cover 48 unique physical channels and IDs");
static_assert(adcSignalPairBit(1)==adcSignalPairBit(7));
static_assert(adcSignalPairBit(2)|adcSignalPairBit(10));
static_assert(adcPairsForChannels((1u<<1)|(1u<<9))==0x0a);
static_assert(findAdcSignal("voltage_generator.vb_dc")->channel==6);
static_assert(findAdcSignal("sa.mem")->adc==3&&findAdcSignal("sa.mem")->channel==8);
}
