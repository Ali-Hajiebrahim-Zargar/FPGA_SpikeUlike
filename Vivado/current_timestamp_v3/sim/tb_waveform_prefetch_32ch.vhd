library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

use std.env.all;

entity tb_waveform_prefetch_32ch is
end entity;


architecture sim of tb_waveform_prefetch_32ch is

    constant DEPTH : positive := 256;

    constant PER_BANK : positive := 8*DEPTH;

    constant TOTAL_CAPACITY : positive := 32*DEPTH;

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal push_channel :
        std_logic_vector(4 downto 0) :=
        (others => '0');

    signal push_data :
        std_logic_vector(15 downto 0) :=
        (others => '0');

    signal push_valid : std_logic := '0';
    signal push_ready : std_logic;

    signal pop_channels :
        std_logic_vector(11 downto 0) :=
        (others => '0');

    signal pop_valid :
        std_logic_vector(3 downto 0) :=
        (others => '0');

    signal pop_ready :
        std_logic_vector(3 downto 0);

    signal out_channels :
        std_logic_vector(11 downto 0);

    signal out_data :
        std_logic_vector(63 downto 0);

    signal out_valid :
        std_logic_vector(3 downto 0);

    signal out_ready :
        std_logic_vector(3 downto 0) :=
        (others => '0');

    signal clear_channels :
        std_logic_vector(11 downto 0) :=
        (others => '0');

    signal clear_valid :
        std_logic_vector(3 downto 0) :=
        (others => '0');

    signal clear_ready :
        std_logic_vector(3 downto 0);

    signal levels :
        std_logic_vector(511 downto 0);

    signal empty_flags :
        std_logic_vector(31 downto 0);

    signal full_flags :
        std_logic_vector(31 downto 0);

begin

    clk <= not clk after 5 ns;

    dut : entity work.waveform_prefetch_32ch

        generic map (
            G_DEPTH => DEPTH
        )

        port map (

            CLK_I => clk,
            RST_I => rst,

            PUSH_CHANNEL_I => push_channel,
            PUSH_DATA_I => push_data,
            PUSH_VALID_I => push_valid,
            PUSH_READY_O => push_ready,

            POP_CHANNELS_I => pop_channels,
            POP_VALID_I => pop_valid,
            POP_READY_O => pop_ready,

            OUT_CHANNELS_O => out_channels,
            OUT_DATA_O => out_data,
            OUT_VALID_O => out_valid,
            OUT_READY_I => out_ready,

            CLEAR_CHANNELS_I => clear_channels,
            CLEAR_VALID_I => clear_valid,
            CLEAR_READY_O => clear_ready,

            LEVELS_O => levels,
            EMPTY_O => empty_flags,
            FULL_O => full_flags

        );

    stimulus : process

        type count_array is array(0 to 3) of natural;

        type bool_array is array(0 to 3) of boolean;

        variable pops : count_array :=
            (others => 0);

        variable received : count_array :=
            (others => 0);

        variable was_stalled : bool_array :=
            (others => false);

        variable total_writes : natural := 0;
        variable total_outputs : natural := 0;
        variable total_cleared : natural := 0;

        variable simultaneous_pop_cycles :
            natural := 0;

        variable simultaneous_output_cycles :
            natural := 0;

        variable stall_cycles :
            natural := 0;

        variable cycle_pops : natural;
        variable cycle_outputs : natural;

        variable completed : boolean := false;

        procedure check_level(
            ch : natural;
            expected : natural
        ) is
        begin

            assert unsigned(
                levels(16*ch+15 downto 16*ch)
            ) = to_unsigned(expected,16)

                report "Global channel occupancy mismatch"
                severity failure;

            assert (empty_flags(ch) = '1') =
                (expected = 0)

                report "Global EMPTY flag mismatch"
                severity failure;

            assert (full_flags(ch) = '1') =
                (expected = DEPTH)

                report "Global FULL flag mismatch"
                severity failure;

        end procedure;


        procedure push_one(
            ch : natural;
            value : natural
        ) is
        begin

            push_channel <= std_logic_vector(
                to_unsigned(ch,5)
            );

            push_data <= std_logic_vector(
                to_unsigned(value,16)
            );

            push_valid <= '1';

            wait until rising_edge(clk);

            assert push_ready = '1'
                report "Unexpected write backpressure"
                severity failure;

            total_writes := total_writes+1;

            wait until falling_edge(clk);

            push_valid <= '0';

        end procedure;

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        assert empty_flags = x"FFFFFFFF"
            severity failure;

        assert out_valid = "0000"
            severity failure;

        rst <= '0';

        wait until falling_edge(clk);

        -- Fill all 32 channels at production depth.
        --
        -- Every sample has a unique value determined
        -- by its global channel and position.

        for ch in 0 to 31 loop

            for n in 0 to DEPTH-1 loop

                push_one(
                    ch,
                    ch*DEPTH+n+1
                );

            end loop;

        end loop;

        assert total_writes = TOTAL_CAPACITY
            severity failure;

        assert full_flags = x"FFFFFFFF"
            severity failure;

        for ch in 0 to 31 loop

            check_level(ch,DEPTH);

        end loop;

        report "PRODUCTION_DEPTH_256_PASS";

        report "ALL_32_CHANNELS_FULL_PASS";

        report "TOTAL_INITIAL_STORED_SAMPLES=8192";

        -- Probe shared write-ready routing.
        -- VALID stays low: no extra write is attempted.

        for ch in 0 to 31 loop

            push_channel <= std_logic_vector(
                to_unsigned(ch,5)
            );

            wait until rising_edge(clk);

            assert push_ready = '0'
                report "Full channel incorrectly ready"
                severity failure;

            wait until falling_edge(clk);

        end loop;

        report "FULL_CHANNEL_READY_ROUTING_PASS";

        -- Drain all four banks independently.
        -- Bank 0 is stalled for the first 64 cycles.
        -- Other banks must continue without it.

        for cycle in 0 to 20000 loop

            for b in 0 to 3 loop

                if pops(b) < PER_BANK then

                    pop_valid(b) <= '1';

                    pop_channels(3*b+2 downto 3*b) <=
                        std_logic_vector(
                            to_unsigned(
                                pops(b)/DEPTH,3
                            )
                        );

                else

                    pop_valid(b) <= '0';

                end if;

                if b = 0 and cycle < 64 then

                    out_ready(b) <= '0';

                elsif (cycle+b*3) mod 13 = 0 then

                    out_ready(b) <= '0';

                else

                    out_ready(b) <= '1';

                end if;

            end loop;

            wait until rising_edge(clk);

            cycle_pops := 0;
            cycle_outputs := 0;

            for b in 0 to 3 loop

                if was_stalled(b) then

                    assert out_valid(b) = '1'
                        report "Stalled bank lost VALID"
                        severity failure;

                end if;

                if out_valid(b) = '1' then

                    assert received(b) < PER_BANK
                        report "Unexpected extra bank sample"
                        severity failure;

                    assert unsigned(
                        out_channels(3*b+2 downto 3*b)
                    ) = to_unsigned(
                        received(b)/DEPTH,3
                    )

                        report "Local channel order mismatch"
                        severity failure;

                    assert unsigned(
                        out_data(16*b+15 downto 16*b)
                    ) = to_unsigned(
                        b*PER_BANK+received(b)+1,16
                    )

                        report "Cross-bank data or order error"
                        severity failure;

                    if out_ready(b) = '1' then

                        received(b) := received(b)+1;

                        total_outputs :=
                            total_outputs+1;

                        cycle_outputs :=
                            cycle_outputs+1;

                    end if;

                end if;

                was_stalled(b) :=
                    out_valid(b) = '1' and
                    out_ready(b) = '0';

                if was_stalled(b) then

                    stall_cycles := stall_cycles+1;

                end if;

                if pop_valid(b) = '1' and
                   pop_ready(b) = '1' then

                    pops(b) := pops(b)+1;

                    cycle_pops := cycle_pops+1;

                end if;

            end loop;

            if cycle_pops = 4 then

                simultaneous_pop_cycles :=
                    simultaneous_pop_cycles+1;

            end if;

            if cycle_outputs = 4 then

                simultaneous_output_cycles :=
                    simultaneous_output_cycles+1;

            end if;

            if cycle = 63 then

                assert received(0) = 0
                    report "Stalled bank emitted a sample"
                    severity failure;

                assert received(1) > 40 and
                       received(2) > 40 and
                       received(3) > 40

                    report "Bank stall affected other banks"
                    severity failure;

                report "INDEPENDENT_BANK_BACKPRESSURE_PASS";

            end if;

            wait until falling_edge(clk);

            if total_outputs = TOTAL_CAPACITY then

                completed := true;

                exit;

            end if;

        end loop;

        pop_valid <= "0000";

        assert completed
            report "32-channel drain timed out"
            severity failure;

        assert total_outputs = 8192
            severity failure;

        assert empty_flags = x"FFFFFFFF"
            severity failure;

        assert out_valid = "0000"
            severity failure;

        assert simultaneous_pop_cycles > 0
            severity failure;

        assert simultaneous_output_cycles > 0
            severity failure;

        for b in 0 to 3 loop

            assert pops(b) = PER_BANK and
                   received(b) = PER_BANK

                report "Bank sample accounting mismatch"
                severity failure;

            report "BANK_" & integer'image(b) &
                "_SAMPLES=" &
                integer'image(received(b));

        end loop;

        report "ALL_32_CHANNEL_DATA_ISOLATION_PASS";
        report "FOUR_BANK_PARALLEL_READ_PASS";
        report "FOUR_BANK_PARALLEL_OUTPUT_PASS";
        report "ALL_8192_SAMPLES_EXACTLY_ONCE_PASS";

        -- Refill local channels 5 and 6 of each bank.
        -- Each bank receives four samples.

        for b in 0 to 3 loop

            for n in 0 to 1 loop

                push_one(
                    b*8+5,
                    30000+b*100+n
                );

                push_one(
                    b*8+6,
                    40000+b*100+n
                );

            end loop;

        end loop;

        for b in 0 to 3 loop

            check_level(b*8+5,2);
            check_level(b*8+6,2);

            clear_channels(
                3*b+2 downto 3*b
            ) <= "101";

        end loop;

        -- Clear local channel 5 in all four banks
        -- on the same clock edge.

        clear_valid <= "1111";

        wait until rising_edge(clk);

        assert clear_ready = "1111"
            report "Parallel clear not accepted"
            severity failure;

        total_cleared := total_cleared+8;

        wait until falling_edge(clk);

        clear_valid <= "0000";

        for b in 0 to 3 loop

            check_level(b*8+5,0);
            check_level(b*8+6,2);

            pop_channels(
                3*b+2 downto 3*b
            ) <= "110";

        end loop;

        report "FOUR_BANK_SIMULTANEOUS_CLEAR_PASS";
        report "CLEAR_CHANNEL_ISOLATION_PASS";

        -- Verify all retained samples after clear.

        pop_valid <= "1111";
        out_ready <= "1111";

        for n in 0 to 1 loop

            wait until rising_edge(clk);

            assert pop_ready = "1111"
                severity failure;

            wait until falling_edge(clk);

            assert out_valid = "1111"
                severity failure;

            for b in 0 to 3 loop

                assert out_channels(
                    3*b+2 downto 3*b
                ) = "110"

                    report "Retained channel tag mismatch"
                    severity failure;

                assert unsigned(
                    out_data(16*b+15 downto 16*b)
                ) = to_unsigned(
                    40000+b*100+n,16
                )

                    report "Clear corrupted retained data"
                    severity failure;

            end loop;

        end loop;

        pop_valid <= "0000";

        -- Consume the final registered responses.

        wait until rising_edge(clk);
        wait until falling_edge(clk);

        total_outputs := total_outputs+8;

        assert empty_flags = x"FFFFFFFF"
            severity failure;

        assert out_valid = "0000"
            severity failure;

        assert total_writes = 8208
            severity failure;

        assert total_outputs = 8200
            severity failure;

        assert total_cleared = 8
            severity failure;

        assert total_writes =
               total_outputs+total_cleared

            report "Global sample conservation failed"
            severity failure;

        for ch in 0 to 31 loop

            check_level(ch,0);

        end loop;

        report "ALL_32_CHANNELS_DRAINED_PASS";

        report "GLOBAL_SAMPLE_CONSERVATION_PASS";

        report "TOTAL_ACCEPTED_WRITES=" &
            integer'image(total_writes);

        report "TOTAL_OUTPUT_SAMPLES=" &
            integer'image(total_outputs);

        report "TOTAL_INTENTIONALLY_CLEARED=" &
            integer'image(total_cleared);

        report "TOTAL_FOUR_BANK_POP_CYCLES=" &
            integer'image(simultaneous_pop_cycles);

        report "TOTAL_FOUR_BANK_OUTPUT_CYCLES=" &
            integer'image(simultaneous_output_cycles);

        report "TOTAL_BANK_STALL_CYCLES=" &
            integer'image(stall_cycles);

        report "WAVEFORM_PREFETCH_32CH_TEST_PASS";

        finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 1 ms;

        assert false
            report "32-channel prefetch watchdog expired"
            severity failure;

        wait;

    end process;

end architecture;