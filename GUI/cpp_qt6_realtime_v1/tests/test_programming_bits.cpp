#include "programming_bits.hpp"
#include "programming_status.hpp"
#include <iostream>

using namespace xu5;

static void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

int main()
{
    try {
        // Explicit checks remain active in Release builds.
        std::string bits(SpikeProgrammingBits, '0');
        for (std::size_t i = 0; i < bits.size(); ++i)
            bits[i] = (i % 3 == 0) ? '1' : '0';
        const auto payload = packProgrammingBits(bits);
        check(payload.size() == 422, "Wrong payload size");
        check(payload[0] == 0x49 && payload[1] == 0x92 && payload[2] == 0x24,
              "Wrong first three bytes");
        check((payload.back() & 0xF8) == 0, "Nonzero padding bits");
        for (std::size_t i = 0; i < bits.size(); ++i)
            check(((payload[i / 8] >> (i % 8)) & 1u) == unsigned(bits[i] == '1'),
                  "Bit order mismatch");

        const auto packet = buildCommand(SPIKE, 0x12, payload);
        const Bytes header{2, 0x12, 0, 1, 0xA5};
        check(packet.size() == 427, "Wrong V2 packet size");
        check(std::equal(header.begin(), header.end(), packet.begin()), "Wrong V2 header");
        check(std::equal(payload.begin(), payload.end(), packet.begin() + header.size()),
              "Payload changed during framing");
        check(parseHex(hex(payload)) == payload, "HEX editor round trip failed");

        ProgrammingTracker tracker;
        const auto start=buildCommand(1,0x21,{0x10,1});
        const auto stop=buildCommand(1,0x22,{0x11,1});
        tracker.queued(start);
        tracker.sent(start.data(),start.size(),true);
        tracker.echo(stop.data(),stop.size());
        check(tracker.statusFor(start).phase==ProgrammingPhase::Sent,"Unrelated DAC echo accepted");
        tracker.echo(start.data(),start.size());
        check(tracker.statusFor(start).phase==ProgrammingPhase::EchoReceived,"DAC echo not retained");
        tracker.queued(stop);
        check(tracker.statusFor(start).phase==ProgrammingPhase::Idle,"Old DAC command retained");
        tracker.interrupted("disconnect");
        check(tracker.statusFor(stop).phase==ProgrammingPhase::Failed,"Disconnect not recorded");

        auto rejects = [](std::string_view input) {
            try { packProgrammingBits(input); }
            catch (const std::invalid_argument&) { return true; }
            return false;
        };
        check(rejects("1"), "Short chain accepted");
        check(rejects(std::string(3372, '0')), "Long chain accepted");
        bits[100] = 'x';
        check(rejects(bits), "Non-binary input accepted");
        std::cout << "PASS: programming bit order, padding, V2 framing, HEX round trip, invalid input\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
