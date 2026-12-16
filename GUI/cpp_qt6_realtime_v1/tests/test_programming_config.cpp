#include "programming_chain.hpp"
#include "programming_bits.hpp"
#include <iostream>

using namespace xu5;

static void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

int main(int argc, char** argv)
{
    try {
        check(argc == 2, "Expected configuration directory");
        auto config = spikeulike::Configuration::load(std::filesystem::u8path(argv[1]));
        // The bundled characterization profile defaults to disabled.
        check(config.taxels.size() == 66, "Unexpected taxel count");
        for (const auto& entry : config.taxels) {
            const auto& taxel = entry.as_object();
            for (const auto* circuit : {"FA", "SA", "PSEUDO"})
                check(taxel.at(circuit).as_object().at("disable").as_bool(),
                      "Bundled taxel subcircuit must default to disabled");
        }
        const auto bits = spikeulike::generateBitSequence(config);
        const auto payload = packProgrammingBits(bits);
        const auto packet = buildCommand(SPIKE, 0x12, payload);
        check(bits.size() == SpikeProgrammingBits && payload.size() == MaxSpikeBytes,
              "Unexpected configuration length");
        check(packet.size() == 427, "Unexpected packet length");
        const Bytes header{V2, 0x12, SPIKE, 0x01, 0xA5};
        check(std::equal(header.begin(), header.end(), packet.begin()), "Incorrect V2 header");
        for (std::size_t i = 0; i < bits.size(); ++i)
            check(((packet[5 + i / 8] >> (i % 8)) & 1u) == unsigned(bits[i] == '1'),
                  "Generated bit not preserved in packet");
        check((packet.back() & 0xF8) == 0, "Incorrect padding");

        // PAER bits occupy chronological indices 2532 through 2536.
        constexpr std::size_t firstPaerBit = 2532;
        boost::json::array paer;
        for (std::size_t i = 0; i < 5; ++i)
            paer.push_back(bits[firstPaerBit + i] == '1');
        paer[0] = !paer[0].as_bool();
        config.global["paer_bits"] = paer;
        const auto changed = spikeulike::generateBitSequence(config);
        check(changed.size() == bits.size(), "Edited configuration length changed");
        for (std::size_t i = 0; i < bits.size(); ++i)
            check((changed[i] != bits[i]) == (i == firstPaerBit), "Unexpected PAER bit change");
        const auto editedPayload = packProgrammingBits(changed);
        for (std::size_t i = 0; i < payload.size(); ++i)
            check((payload[i] ^ editedPayload[i]) ==
                  (i == firstPaerBit / 8 ? (1u << (firstPaerBit % 8)) : 0u),
                  "Unexpected PAER payload change");
        std::cout << "PASS: bundled configuration, V2 packet and PAER edit\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
