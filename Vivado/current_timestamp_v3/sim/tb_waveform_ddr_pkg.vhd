library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

library std;
use std.env.all;

use work.waveform_ddr_pkg.all;

entity tb_waveform_ddr_pkg is
end entity;

architecture sim of tb_waveform_ddr_pkg is

begin

    stimulus : process

        procedure check_descriptor(
            address : wf_u32;
            count : wf_u32;
            expected : boolean
        ) is
        begin

            assert wf_descriptor_valid(
                address,count
            ) = expected

                report "Descriptor validation mismatch"
                severity failure;

        end procedure;


        procedure check_burst(
            address : wf_u32;
            count : natural;
            expected_beats : natural;
            expected_samples : natural
        ) is
        begin

            assert wf_burst_beats(
                address,to_unsigned(count,32)
            ) = expected_beats

                report "Burst length mismatch"
                severity failure;

            assert wf_burst_samples(
                address,to_unsigned(count,32)
            ) = expected_samples

                report "Valid sample count mismatch"
                severity failure;

        end procedure;

        variable address : wf_u32;

        variable remaining : natural;

        variable beats : natural;
        variable valid_samples : natural;

        variable golden_beats : natural;
        variable golden_samples : natural;

        variable offset : natural;

        variable total_samples : natural;
        variable total_beats : natural;
        variable total_bursts : natural;

        variable test_count : natural := 0;

    begin

        -- Verify shared firmware/RTL memory contract.

        assert WF_DDR_BASE = x"40000000"
            severity failure;

        assert WF_DDR_LIMIT = x"60000000"
            severity failure;

        assert WF_DDR_SIZE = x"20000000"
            severity failure;

        assert WF_DDR_LIMIT-WF_DDR_BASE =
               WF_DDR_SIZE
            severity failure;

        assert WF_SAMPLE_BYTES = 2 and
               WF_BUFFER_ALIGNMENT = 64 and
               WF_AXI_BEAT_BYTES = 16 and
               WF_AXI_MAX_BEATS = 16
            severity failure;

        report "FIRMWARE_RTL_MEMORY_CONTRACT_PASS";

        -- Valid and invalid waveform descriptors.

        check_descriptor(
            x"40000000",x"00000001",true
        );

        check_descriptor(
            x"40000000",x"10000000",true
        );

        check_descriptor(
            x"40000000",x"10000001",false
        );

        check_descriptor(
            x"40000000",x"FFFFFFFF",false
        );

        check_descriptor(
            x"40000000",x"00000000",false
        );

        check_descriptor(
            x"3FFFFFC0",x"00000001",false
        );

        check_descriptor(
            x"60000000",x"00000001",false
        );

        check_descriptor(
            x"FFFFFFC0",x"FFFFFFFF",false
        );

        check_descriptor(
            x"40000002",x"00000001",false
        );

        check_descriptor(
            x"40000010",x"00000001",false
        );

        check_descriptor(
            x"5FFFFFC0",x"00000020",true
        );

        check_descriptor(
            x"5FFFFFC0",x"00000021",false
        );

        report "DESCRIPTOR_RANGE_VALIDATION_PASS";
        report "ADDRESS_ALIGNMENT_VALIDATION_PASS";
        report "ADDRESS_OVERFLOW_REJECTION_PASS";

        -- Minimum and maximum burst lengths.

        check_burst(x"40000000",1,1,1);
        check_burst(x"40000000",7,1,7);
        check_burst(x"40000000",8,1,8);
        check_burst(x"40000000",9,2,9);

        check_burst(x"40000000",127,16,127);
        check_burst(x"40000000",128,16,128);
        check_burst(x"40000000",129,16,128);

        check_burst(
            x"40000000",268435456,16,128
        );

        report "MINIMUM_MAXIMUM_BURST_LENGTH_PASS";
        report "PARTIAL_FINAL_BEAT_PASS";

        -- Boundary handling.

        check_burst(x"40000FC0",129,4,32);
        check_burst(x"40001000",97,13,97);

        check_burst(x"40000FF0",8,1,8);
        check_burst(x"40000FF0",9,1,8);

        check_burst(x"40000F00",128,16,128);

        check_burst(x"5FFFFFF0",8,1,8);
        check_burst(x"5FFFFFF0",9,0,0);

        check_burst(x"60000000",1,0,0);
        check_burst(x"3FFFFFF0",1,0,0);
        check_burst(x"40000001",1,0,0);
        check_burst(x"40000000",0,0,0);

        assert wf_burst_beats(
            x"40000000",x"FFFFFFFF"
        ) = 0
            severity failure;

        report "FOUR_KIB_BOUNDARY_HANDLING_PASS";
        report "DDR_WINDOW_BOUNDARY_PASS";
        report "INVALID_BURST_REJECTION_PASS";

        -- Exhaustively verify every aligned address
        -- inside a 4 KiB page for lengths 1..257.
        --
        -- Golden model determines legal beats
        -- individually instead of repeating the
        -- production planner formula.

        for page_beat in 0 to 255 loop

            address :=
                WF_DDR_BASE +
                to_unsigned(page_beat*16,32);

            offset := page_beat*16;

            for count in 1 to 257 loop

                golden_beats := 0;
                golden_samples := 0;

                for k in 0 to 15 loop

                    exit when offset+k*16+15 > 4095;

                    exit when golden_samples >= count;

                    golden_beats := golden_beats+1;

                    for j in 0 to 7 loop

                        if golden_samples < count then

                            golden_samples :=
                                golden_samples+1;

                        end if;

                    end loop;

                end loop;

                check_burst(
                    address,
                    count,
                    golden_beats,
                    golden_samples
                );

                test_count := test_count+1;

            end loop;

        end loop;

        assert test_count = 65792
            severity failure;

        report "EXHAUSTIVE_BURST_CASES=" &
            integer'image(test_count);

        report "EXHAUSTIVE_BURST_PLANNING_PASS";

        -- Sequential read of a waveform crossing
        -- multiple 4 KiB boundaries.

        address := x"40000FC0";
        remaining := 5003;

        assert wf_descriptor_valid(
            address,to_unsigned(remaining,32)
        )
            severity failure;

        total_samples := 0;
        total_beats := 0;
        total_bursts := 0;

        while remaining > 0 loop

            beats := wf_burst_beats(
                address,
                to_unsigned(remaining,32)
            );

            valid_samples := wf_burst_samples(
                address,
                to_unsigned(remaining,32)
            );

            assert beats >= 1 and beats <= 16
                report "Invalid sequential burst length"
                severity failure;

            assert valid_samples > 0 and
                   valid_samples <= beats*8 and
                   valid_samples <= remaining

                report "Invalid sequential sample count"
                severity failure;

            offset :=
                to_integer(address(11 downto 0));

            assert offset+beats*16 <= 4096
                report "Sequential burst crossed 4 KiB"
                severity failure;

            assert resize(address,64) +
                   to_unsigned(beats*16,64) <=
                   resize(WF_DDR_LIMIT,64)

                report "Sequential burst exceeded DDR pool"
                severity failure;

            if valid_samples < beats*8 then

                assert valid_samples = remaining
                    report "Padding occurred before final burst"
                    severity failure;

            end if;

            remaining := remaining-valid_samples;

            total_samples :=
                total_samples+valid_samples;

            total_beats := total_beats+beats;

            total_bursts := total_bursts+1;

            address :=
                address+to_unsigned(beats*16,32);

            assert total_bursts < 1000
                report "Burst sequence failed to progress"
                severity failure;

        end loop;

        assert total_samples = 5003
            severity failure;

        assert total_beats = 626
            severity failure;

        assert total_bursts = 40
            severity failure;

        report "SEQUENTIAL_WAVEFORM_SAMPLES=" &
            integer'image(total_samples);

        report "SEQUENTIAL_WAVEFORM_BEATS=" &
            integer'image(total_beats);

        report "SEQUENTIAL_WAVEFORM_BURSTS=" &
            integer'image(total_bursts);

        report "SEQUENTIAL_WAVEFORM_READ_PLAN_PASS";

        report "WAVEFORM_DDR_PACKAGE_TEST_PASS";

        finish;
        wait;

    end process;

end architecture;