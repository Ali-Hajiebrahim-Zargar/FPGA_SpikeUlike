library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_waveform_lifecycle_controller is
end entity;

architecture sim of tb_waveform_lifecycle_controller is

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal stop_request : std_logic_vector(31 downto 0)
        := (others => '0');

    signal stop_ready : std_logic_vector(31 downto 0);

    signal enabled : std_logic_vector(31 downto 0)
        := (others => '0');

    signal ddr_pending : std_logic_vector(31 downto 0)
        := (others => '0');

    signal owner_valid : std_logic := '0';

    signal owner_channel : std_logic_vector(4 downto 0)
        := (others => '0');

    signal ddr_stop : std_logic_vector(31 downto 0);

    signal dac_request : std_logic_vector(31 downto 0);

    signal dac_safe : std_logic_vector(31 downto 0)
        := (others => '1');

    signal clear_channels : std_logic_vector(11 downto 0);
    signal clear_valid : std_logic_vector(3 downto 0);

    signal clear_ready : std_logic_vector(3 downto 0)
        := (others => '0');

    signal stop_busy : std_logic_vector(31 downto 0);
    signal stop_done : std_logic_vector(31 downto 0);
    signal reuse_allow : std_logic_vector(31 downto 0);

    signal clear_count : natural := 0;
    signal parallel_clear_count : natural := 0;

begin

    clk <= not clk after 5 ns;

    dut : entity work.waveform_lifecycle_controller
        port map (

            CLK_I => clk,
            RST_I => rst,

            STOP_REQUEST_I => stop_request,
            STOP_READY_O => stop_ready,

            DDR_DESC_ENABLE_I => enabled,
            DDR_STOP_PENDING_I => ddr_pending,
            DDR_OWNER_VALID_I => owner_valid,
            DDR_OWNER_CHANNEL_I => owner_channel,
            DDR_STOP_MASK_O => ddr_stop,

            DAC_QUIESCE_REQ_O => dac_request,
            DAC_QUIESCENT_I => dac_safe,

            CLEAR_CHANNELS_O => clear_channels,
            CLEAR_VALID_O => clear_valid,
            CLEAR_READY_I => clear_ready,

            STOP_BUSY_O => stop_busy,
            STOP_DONE_O => stop_done,
            REUSE_ALLOW_O => reuse_allow

        );

    monitor : process(clk)

        variable accepted_count : natural;
        variable global_ch : natural range 0 to 31;

        variable previous_done :
            std_logic_vector(31 downto 0) :=
            (others => '0');

    begin

        if rising_edge(clk) then

            if rst = '1' then

                previous_done := (others => '0');

                clear_count <= 0;
                parallel_clear_count <= 0;

            else

                -- A completion pulse must correspond to
                -- the preceding FIFO clear handshake.

                assert stop_done = previous_done
                    report "Incorrect STOP_DONE pulse"
                    severity failure;

                previous_done := (others => '0');
                accepted_count := 0;

                for bank in 0 to 3 loop

                    if clear_valid(bank) = '1' and
                       clear_ready(bank) = '1' then

                        global_ch := 8*bank +
                            to_integer(unsigned(
                                clear_channels(
                                    3*bank+2 downto 3*bank
                                )
                            ));

                        assert stop_busy(global_ch) = '1'
                            report "Unrequested clear"
                            severity failure;

                        assert enabled(global_ch) = '0' and
                               ddr_pending(global_ch) = '0'
                            report "Clear before DDR quiescence"
                            severity failure;

                        assert dac_safe(global_ch) = '1'
                            report "Clear before DAC quiescence"
                            severity failure;

                        assert not (
                            owner_valid = '1' and
                            owner_channel =
                                std_logic_vector(
                                    to_unsigned(global_ch,5)
                                )
                        )
                            report "Clear of owned descriptor"
                            severity failure;

                        assert reuse_allow(global_ch) = '0'
                            report "Premature channel reuse"
                            severity failure;

                        previous_done(global_ch) := '1';

                        accepted_count := accepted_count+1;

                    end if;

                end loop;

                clear_count <= clear_count + accepted_count;

                if accepted_count = 4 then

                    parallel_clear_count <=
                        parallel_clear_count+1;

                end if;

            end if;

        end if;

    end process;

    stimulus : process

        procedure step is
        begin

            wait until rising_edge(clk);
            wait for 1 ns;

        end procedure;

        variable seen : std_logic_vector(31 downto 0);
        variable expected_done : std_logic_vector(31 downto 0);

        variable global_ch : natural range 0 to 31;

    begin

        step;
        step;

        rst <= '0';
        step;

        assert stop_busy = x"00000000" and
               stop_ready = x"FFFFFFFF" and
               reuse_allow = x"FFFFFFFF"
            severity failure;

        report "LIFECYCLE_INITIAL_STATE_PASS";

        -- ==================================================
        -- Test 1:
        -- CH5 has outstanding DDR and DAC activity.
        -- CH17 and CH31 can stop independently.
        -- ==================================================

        enabled(5) <= '1';
        ddr_pending(5) <= '1';

        owner_valid <= '1';
        owner_channel <= "00101";

        dac_safe(5) <= '0';

        clear_ready <= "1100";

        stop_request(5) <= '1';
        stop_request(17) <= '1';
        stop_request(31) <= '1';

        wait for 1 ns;

        assert ddr_stop(5) = '1' and
               ddr_stop(17) = '1' and
               ddr_stop(31) = '1'
            severity failure;

        assert dac_request = ddr_stop
            severity failure;

        assert reuse_allow(5) = '0' and
               reuse_allow(17) = '0' and
               reuse_allow(31) = '0'
            severity failure;

        report "SAME_CYCLE_STOP_AND_REUSE_BLOCK_PASS";

        step;

        stop_request <= (others => '0');

        assert stop_busy(5) = '1' and
               stop_ready(5) = '0'
            severity failure;

        step;

        assert clear_valid = "1100" and
               clear_channels(8 downto 6) = "001" and
               clear_channels(11 downto 9) = "111"
            severity failure;

        step;

        assert stop_done = x"80020000" and
               stop_busy = x"00000020"
            severity failure;

        assert reuse_allow(17) = '1' and
               reuse_allow(31) = '1' and
               reuse_allow(5) = '0'
            severity failure;

        report "INDEPENDENT_BANK_COMPLETION_PASS";

        for i in 1 to 12 loop

            step;

            assert clear_valid(0) = '0' and
                   stop_busy(5) = '1' and
                   ddr_stop(5) = '1' and
                   stop_done = x"00000000"
                severity failure;

        end loop;

        report "ACTIVE_DDR_OWNER_BLOCK_PASS";

        -- Release descriptor and stop-pending status,
        -- but retain AXI ownership.

        enabled(5) <= '0';
        ddr_pending(5) <= '0';

        dac_safe(5) <= '1';

        for i in 1 to 5 loop

            step;

            assert clear_valid(0) = '0'
                severity failure;

        end loop;

        report "OWNERSHIP_ONLY_BLOCK_PASS";

        -- Release AXI ownership but retain DDR pending.

        owner_valid <= '0';
        ddr_pending(5) <= '1';

        for i in 1 to 5 loop

            step;

            assert clear_valid(0) = '0'
                severity failure;

        end loop;

        report "DDR_STOP_PENDING_BLOCK_PASS";

        -- DDR pending is finished, but descriptor is enabled.

        ddr_pending(5) <= '0';
        enabled(5) <= '1';

        for i in 1 to 5 loop

            step;

            assert clear_valid(0) = '0'
                severity failure;

        end loop;

        report "DESCRIPTOR_ENABLE_BLOCK_PASS";

        -- Only DAC activity remains.

        enabled(5) <= '0';
        dac_safe(5) <= '0';

        for i in 1 to 7 loop

            step;

            assert clear_valid(0) = '0' and
                   reuse_allow(5) = '0'
                severity failure;

        end loop;

        report "DAC_QUIESCENCE_BLOCK_PASS";

        -- All conditions now satisfied.

        dac_safe(5) <= '1';

        step;

        assert clear_valid(0) = '1' and
               clear_channels(2 downto 0) = "101"
            severity failure;

        -- Simulate a pending FIFO output or clear stall.

        for i in 1 to 20 loop

            step;

            assert clear_valid(0) = '1' and
                   clear_channels(2 downto 0) = "101" and
                   stop_busy(5) = '1' and
                   stop_done(5) = '0' and
                   reuse_allow(5) = '0'
                severity failure;

        end loop;

        report "CLEAR_BACKPRESSURE_STABILITY_PASS";

        clear_ready(0) <= '1';
        step;

        assert stop_done = x"00000020" and
               stop_busy = x"00000000" and
               clear_valid = "0000" and
               ddr_stop = x"00000000" and
               reuse_allow = x"FFFFFFFF"
            severity failure;

        step;

        assert stop_done = x"00000000" and
               clear_count = 3
            severity failure;

        report "AUTOMATIC_STOP_CLEAR_REUSE_PASS";
        report "STOP_DONE_SINGLE_CYCLE_PASS";

        -- ==================================================
        -- Test 2:
        -- One simultaneous stop request for all 32 channels.
        -- Check every clear exactly once.
        -- ==================================================

        stop_request <= (others => '1');
        clear_ready <= (others => '1');

        wait for 1 ns;

        assert stop_ready = x"FFFFFFFF" and
               ddr_stop = x"FFFFFFFF" and
               reuse_allow = x"00000000"
            severity failure;

        step;

        stop_request <= (others => '0');

        assert stop_busy = x"FFFFFFFF" and
               stop_ready = x"00000000"
            severity failure;

        seen := (others => '0');

        for cycle in 1 to 100 loop

            expected_done := (others => '0');

            for bank in 0 to 3 loop

                if clear_valid(bank) = '1' then

                    global_ch := 8*bank +
                        to_integer(unsigned(
                            clear_channels(
                                3*bank+2 downto 3*bank
                            )
                        ));

                    assert seen(global_ch) = '0'
                        report "Duplicate channel clear"
                        severity failure;

                    expected_done(global_ch) := '1';

                    seen(global_ch) := '1';

                end if;

            end loop;

            step;

            assert stop_done = expected_done
                severity failure;

            exit when seen = x"FFFFFFFF";

        end loop;

        assert seen = x"FFFFFFFF" and
               stop_busy = x"00000000" and
               clear_count = 35 and
               parallel_clear_count = 8
            report "All-channel cleanup accounting failed"
            severity failure;

        report "ALL_32_CHANNELS_CLEARED_EXACTLY_ONCE_PASS";
        report "FOUR_BANK_PARALLEL_CLEAR_PASS";

        for i in 1 to 10 loop

            step;

            assert clear_valid = "0000" and
                   stop_done = x"00000000" and
                   stop_busy = x"00000000"
                severity failure;

        end loop;

        report "NO_DUPLICATE_OR_SPONTANEOUS_CLEAR_PASS";

        -- ==================================================
        -- Test 3:
        -- A blocked channel must not prevent another
        -- channel in the same bank from completing.
        -- ==================================================

        enabled(0) <= '1';

        stop_request(0) <= '1';
        stop_request(1) <= '1';

        step;
        stop_request <= (others => '0');

        step;

        assert clear_valid(0) = '1' and
               clear_channels(2 downto 0) = "001"
            severity failure;

        step;

        assert stop_done(1) = '1' and
               stop_busy(0) = '1'
            severity failure;

        enabled(0) <= '0';

        step;

        assert clear_valid(0) = '1' and
               clear_channels(2 downto 0) = "000"
            severity failure;

        step;

        assert stop_done(0) = '1' and
               stop_busy = x"00000000"
            severity failure;

        step;

        assert clear_count = 37
            severity failure;

        report "SAME_BANK_BLOCKED_CHANNEL_SKIP_PASS";

        -- ==================================================
        -- Test 4:
        -- Reset clears locally pending stop requests.
        -- Real system reset must be coordinated with AXI.
        -- ==================================================

        clear_ready <= (others => '0');

        stop_request(8) <= '1';

        step;
        stop_request <= (others => '0');

        step;

        assert clear_valid(1) = '1' and
               stop_busy(8) = '1'
            severity failure;

        report "TOTAL_COMPLETED_CLEAR_OPERATIONS=" &
               integer'image(clear_count);

        report "TOTAL_FOUR_BANK_PARALLEL_CYCLES=" &
               integer'image(parallel_clear_count);

        rst <= '1';
        step;

        assert clear_valid = "0000" and
               stop_busy = x"00000000" and
               stop_done = x"00000000" and
               stop_ready = x"00000000" and
               reuse_allow = x"00000000"
            severity failure;

        rst <= '0';
        step;

        assert stop_ready = x"FFFFFFFF" and
               reuse_allow = x"FFFFFFFF"
            severity failure;

        report "LIFECYCLE_RESET_PASS";
        report "WAVEFORM_LIFECYCLE_CONTROLLER_TEST_PASS";

        std.env.stop;
        wait;

    end process;

    watchdog : process
    begin

        wait for 100 us;

        assert false
            report "Lifecycle controller watchdog timeout"
            severity failure;

        wait;

    end process;

end architecture;
