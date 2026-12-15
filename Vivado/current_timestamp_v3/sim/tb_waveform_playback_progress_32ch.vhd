library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_waveform_playback_progress_32ch is
end entity;

architecture sim of tb_waveform_playback_progress_32ch is

    constant C_LONG_COUNT : natural := 65539;

    type count_array_t is array(0 to 31) of natural;

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal load_total : std_logic_vector(1023 downto 0)
        := (others => '0');

    signal load_valid : std_logic_vector(31 downto 0)
        := (others => '0');

    signal load_ready : std_logic_vector(31 downto 0);
    signal load_done : std_logic_vector(31 downto 0);
    signal load_error : std_logic_vector(31 downto 0);

    signal reuse_safe : std_logic_vector(31 downto 0)
        := (others => '1');

    signal start_valid : std_logic_vector(31 downto 0)
        := (others => '0');

    signal start_ready : std_logic_vector(31 downto 0);

    signal stop_request : std_logic_vector(31 downto 0)
        := (others => '0');

    signal sample_accept : std_logic_vector(31 downto 0)
        := (others => '0');

    signal sample_applied : std_logic_vector(31 downto 0)
        := (others => '0');

    signal drain_safe : std_logic_vector(31 downto 0)
        := (others => '0');

    signal sample_admit : std_logic_vector(31 downto 0);

    signal total : std_logic_vector(1023 downto 0);
    signal accepted : std_logic_vector(1023 downto 0);
    signal applied : std_logic_vector(1023 downto 0);
    signal remaining : std_logic_vector(1023 downto 0);

    signal inflight : std_logic_vector(31 downto 0);
    signal armed : std_logic_vector(31 downto 0);
    signal running : std_logic_vector(31 downto 0);
    signal stopping : std_logic_vector(31 downto 0);
    signal stopped : std_logic_vector(31 downto 0);

    signal finished : std_logic_vector(31 downto 0);
    signal finished_pulse : std_logic_vector(31 downto 0);
    signal protocol_error : std_logic_vector(31 downto 0);

    function channel_count(
        vector_i : std_logic_vector(1023 downto 0);
        ch : natural
    ) return natural is
    begin

        return to_integer(
            unsigned(vector_i(32*ch+31 downto 32*ch))
        );

    end function;

begin

    clk <= not clk after 5 ns;

    dut : entity work.waveform_playback_progress_32ch

        port map (

            CLK_I => clk,
            RST_I => rst,

            LOAD_TOTAL_I => load_total,
            LOAD_VALID_I => load_valid,
            LOAD_READY_O => load_ready,
            LOAD_DONE_O => load_done,
            LOAD_ERROR_O => load_error,

            REUSE_SAFE_I => reuse_safe,

            START_VALID_I => start_valid,
            START_READY_O => start_ready,

            STOP_REQUEST_I => stop_request,

            SAMPLE_ACCEPT_I => sample_accept,
            SAMPLE_APPLIED_I => sample_applied,

            DRAIN_SAFE_I => drain_safe,

            SAMPLE_ADMIT_O => sample_admit,

            TOTAL_O => total,
            ACCEPTED_O => accepted,
            APPLIED_O => applied,
            REMAINING_O => remaining,

            INFLIGHT_O => inflight,

            ARMED_O => armed,
            RUNNING_O => running,
            STOPPING_O => stopping,
            STOPPED_O => stopped,

            FINISHED_O => finished,
            FINISHED_PULSE_O => finished_pulse,

            PROTOCOL_ERROR_O => protocol_error

        );

    watchdog : process
    begin

        wait for 5 ms;

        assert false
            report "TASK78 simulation timeout"
            severity failure;

    end process;

    stimulus : process

        procedure step is
        begin

            wait until rising_edge(clk);
            wait for 1 ns;

        end procedure;

        variable lengths : count_array_t
            := (others => 0);

        variable expected_accept : count_array_t
            := (others => 0);

        variable expected_apply : count_array_t
            := (others => 0);

        variable finish_events : count_array_t
            := (others => 0);

        variable mask_v : std_logic_vector(31 downto 0);

        variable finish_mask_v :
            std_logic_vector(31 downto 0);

        variable total_accept_v : natural := 0;
        variable total_apply_v : natural := 0;
        variable total_finished_v : natural := 0;

    begin

        step;
        step;

        rst <= '0';
        step;

        assert load_ready = x"FFFFFFFF" and
               sample_admit = x"00000000" and
               protocol_error = x"00000000"
            severity failure;

        -- Give every channel a distinct waveform length.

        for ch in 0 to 31 loop

            if ch = 31 then

                lengths(ch) := C_LONG_COUNT;

            else

                lengths(ch) := ch+1;

            end if;

            load_total(32*ch+31 downto 32*ch) <=
                std_logic_vector(
                    to_unsigned(lengths(ch),32)
                );

        end loop;

        load_valid <= x"FFFFFFFF";

        step;

        load_valid <= x"00000000";

        assert load_done = x"FFFFFFFF" and
               load_error = x"00000000" and
               armed = x"FFFFFFFF" and
               start_ready = x"FFFFFFFF"
            severity failure;

        for ch in 0 to 31 loop

            assert channel_count(total,ch) = lengths(ch) and
                   channel_count(remaining,ch) = lengths(ch) and
                   channel_count(accepted,ch) = 0 and
                   channel_count(applied,ch) = 0
                report "Channel descriptor mapping error"
                severity failure;

        end loop;

        report "ALL_32_INDEPENDENT_DESCRIPTORS_PASS";

        start_valid <= x"FFFFFFFF";

        step;

        start_valid <= x"00000000";

        assert running = x"FFFFFFFF" and
               sample_admit = x"FFFFFFFF"
            severity failure;

        report "ALL_32_PROGRESS_CONTROLLERS_STARTED_PASS";

        -- Each iteration accepts one sample per
        -- eligible channel, then applies that sample.
        --
        -- CH7 is deliberately stopped with sample 3
        -- accepted but not yet applied.

        for i in 1 to C_LONG_COUNT loop

            mask_v := (others => '0');

            for ch in 0 to 31 loop

                if expected_accept(ch) < lengths(ch) then

                    if ch /= 7 or
                       expected_accept(ch) < 3 then

                        mask_v(ch) := '1';

                        expected_accept(ch) :=
                            expected_accept(ch)+1;

                    end if;

                end if;

            end loop;

            assert sample_admit = mask_v
                report "Independent admission mask mismatch"
                severity failure;

            sample_accept <= mask_v;

            step;

            sample_accept <= x"00000000";

            assert inflight = mask_v and
                   sample_admit = x"00000000"
                report "Independent inflight mask mismatch"
                severity failure;

            assert finished_pulse = x"00000000"
                report "Completion before apply"
                severity failure;

            if i = 3 then

                stop_request(7) <= '1';

                step;

                stop_request(7) <= '0';

                assert stopping = x"00000080" and
                       stopped = x"00000000" and
                       inflight(7) = '1' and
                       channel_count(accepted,7) = 3 and
                       channel_count(applied,7) = 2 and
                       load_ready(7) = '0'
                    report "Per-channel stop drain failed"
                    severity failure;

                report "CH7_STOP_WITH_INFLIGHT_SAMPLE_PASS";

            end if;

            -- Confirm no truncation at 16 bits.

            if i = 65536 then

                assert accepted(1023 downto 992) =
                           x"00010000" and
                       applied(1023 downto 992) =
                           x"0000FFFF"
                    severity failure;

                report "CH31_SIXTEEN_BIT_BOUNDARY_PASS";

            end if;

            -- The final accepted sample is not yet
            -- an applied sample.

            if i = C_LONG_COUNT then

                for delay_cycle in 1 to 25 loop

                    step;

                    assert finished(31) = '0' and
                           finished_pulse = x"00000000" and
                           inflight(31) = '1' and
                           sample_admit(31) = '0' and
                           channel_count(remaining,31) = 1
                        severity failure;

                end loop;

                report "CH31_FINAL_ACCEPT_NOT_FINISH_PASS";

            end if;

            sample_applied <= mask_v;

            step;

            sample_applied <= x"00000000";

            finish_mask_v := (others => '0');

            for ch in 0 to 31 loop

                if mask_v(ch) = '1' then

                    expected_apply(ch) :=
                        expected_apply(ch)+1;

                    if expected_apply(ch) = lengths(ch) then

                        finish_mask_v(ch) := '1';

                        finish_events(ch) :=
                            finish_events(ch)+1;

                    end if;

                end if;

                assert channel_count(total,ch) =
                           lengths(ch) and
                       channel_count(accepted,ch) =
                           expected_accept(ch) and
                       channel_count(applied,ch) =
                           expected_apply(ch) and
                       channel_count(remaining,ch) =
                           lengths(ch)-expected_apply(ch)
                    report "Per-channel counter mismatch"
                    severity failure;

            end loop;

            assert inflight = x"00000000" and
                   finished_pulse = finish_mask_v and
                   protocol_error = x"00000000"
                report "Apply or completion mask mismatch"
                severity failure;

            if i = 3 then

                assert stopping(7) = '1' and
                       stopped(7) = '0' and
                       finished(7) = '0' and
                       channel_count(applied,7) = 3 and
                       channel_count(remaining,7) = 5
                    severity failure;

                report "CH7_COMMITTED_SAMPLE_DRAIN_PASS";

            end if;

            if i = 4 then

                assert stopping(7) = '1' and
                       stopped(7) = '0' and
                       sample_admit(7) = '0'
                    severity failure;

                drain_safe(7) <= '1';

                step;

                drain_safe(7) <= '0';

                assert stopped = x"00000080" and
                       stopping = x"00000000" and
                       finished(7) = '0'
                    severity failure;

                report "CH7_EXTERNAL_CLEANUP_COMPLETION_PASS";

            end if;

            if i = 31 then

                assert finished = x"7FFFFF7F" and
                       stopped = x"00000080" and
                       running = x"80000000" and
                       sample_admit = x"80000000"
                    severity failure;

                report "THIRTY_SHORT_CHANNELS_FINISHED_PASS";
                report "LONG_CHANNEL_CONTINUES_INDEPENDENTLY_PASS";

            end if;

        end loop;

        assert finished = x"FFFFFF7F" and
               stopped = x"00000080" and
               running = x"00000000" and
               inflight = x"00000000" and
               sample_admit = x"00000000" and
               protocol_error = x"00000000"
            severity failure;

        assert channel_count(accepted,31) = C_LONG_COUNT and
               channel_count(applied,31) = C_LONG_COUNT and
               channel_count(remaining,31) = 0
            severity failure;

        for ch in 0 to 31 loop

            total_accept_v := total_accept_v +
                channel_count(accepted,ch);

            total_apply_v := total_apply_v +
                channel_count(applied,ch);

            total_finished_v := total_finished_v +
                finish_events(ch);

            if ch = 7 then

                assert finish_events(ch) = 0 and
                       channel_count(accepted,ch) = 3 and
                       channel_count(applied,ch) = 3 and
                       channel_count(remaining,ch) = 5
                    severity failure;

            else

                assert finish_events(ch) = 1 and
                       channel_count(applied,ch) =
                           lengths(ch)
                    severity failure;

            end if;

        end loop;

        assert total_accept_v = 66030 and
               total_apply_v = 66030 and
               total_finished_v = 31
            report "Final global accounting mismatch"
            severity failure;

        report "TASK78_TOTAL_ACCEPTED=" &
               integer'image(total_accept_v);

        report "TASK78_TOTAL_APPLIED=" &
               integer'image(total_apply_v);

        report "TASK78_NATURAL_COMPLETIONS=" &
               integer'image(total_finished_v);

        report "TASK78_STOPPED_CHANNELS=1";

        report "TASK78_CH31_APPLIED=" &
               integer'image(channel_count(applied,31));

        report "TASK78_CH7_REMAINING=" &
               integer'image(channel_count(remaining,7));

        report "ALL_32_CHANNEL_COUNTERS_EXACT_PASS";
        report "ALL_NATURAL_COMPLETION_PULSES_EXACT_PASS";

        for i in 1 to 100 loop

            step;

            assert finished = x"FFFFFF7F" and
                   stopped = x"00000080" and
                   finished_pulse = x"00000000" and
                   sample_admit = x"00000000"
                severity failure;

        end loop;

        report "NO_UNINTENDED_CHANNEL_RESTART_PASS";

        -- Test independent memory-reuse permission.
        --
        -- CH0 can be reloaded, but CH1 cannot
        -- until its external permission is granted.

        reuse_safe(1) <= '0';

        load_total(31 downto 0) <= x"00000002";
        load_total(63 downto 32) <= x"00000002";

        load_valid <= x"00000003";

        wait for 1 ns;

        assert load_ready(0) = '1' and
               load_ready(1) = '0'
            severity failure;

        step;

        load_valid <= x"00000000";

        assert load_done = x"00000001" and
               armed = x"00000001" and
               finished(1) = '1' and
               channel_count(applied,1) = 2
            severity failure;

        report "INDEPENDENT_REUSE_PERMISSION_PASS";

        reuse_safe(1) <= '1';
        load_valid <= x"00000002";

        step;

        load_valid <= x"00000000";

        assert load_done = x"00000002" and
               armed = x"00000003"
            severity failure;

        start_valid <= x"00000003";

        step;

        start_valid <= x"00000000";

        assert sample_admit = x"00000003"
            severity failure;

        -- Accept one sample on both channels.

        sample_accept <= x"00000003";

        step;

        sample_accept <= x"00000000";

        assert inflight = x"00000003"
            severity failure;

        -- Invalid duplicate accept on CH0,
        -- valid apply on CH1 on the same clock.

        sample_accept <= x"00000001";
        sample_applied <= x"00000002";

        step;

        sample_accept <= x"00000000";
        sample_applied <= x"00000000";

        assert protocol_error = x"00000001" and
               sample_admit = x"00000002" and
               channel_count(accepted,0) = 1 and
               channel_count(applied,0) = 0 and
               channel_count(applied,1) = 1
            report "Channel fault was not isolated"
            severity failure;

        -- CH1 must finish normally despite CH0 fault.

        sample_accept <= x"00000002";

        step;

        sample_accept <= x"00000000";
        sample_applied <= x"00000002";

        step;

        sample_applied <= x"00000000";

        assert protocol_error = x"00000001" and
               finished_pulse = x"00000002" and
               finished(1) = '1' and
               channel_count(applied,1) = 2 and
               sample_admit = x"00000000"
            severity failure;

        report "CH0_PROTOCOL_FAULT_ISOLATION_PASS";
        report "CH1_COMPLETES_DESPITE_CH0_FAULT_PASS";

        -- Fault and completed channels must not
        -- corrupt the long waveform result.

        assert channel_count(applied,31) = 65539 and
               channel_count(remaining,7) = 5 and
               stopped(7) = '1'
            severity failure;

        report "UNRELATED_CHANNEL_STATUS_PRESERVED_PASS";

        -- Coordinated reset recovery.

        rst <= '1';

        step;

        rst <= '0';

        step;

        assert protocol_error = x"00000000" and
               load_ready = x"FFFFFFFF" and
               finished = x"00000000" and
               stopped = x"00000000" and
               accepted = (accepted'range => '0') and
               applied = (applied'range => '0')
            severity failure;

        report "ALL_32_CHANNEL_RESET_RECOVERY_PASS";
        report "WAVEFORM_PLAYBACK_PROGRESS_32CH_TEST_PASS";

        std.env.stop;
        wait;

    end process;

end architecture;
