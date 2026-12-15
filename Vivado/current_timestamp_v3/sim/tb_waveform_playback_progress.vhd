library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_waveform_playback_progress is
end entity;

architecture sim of tb_waveform_playback_progress is

    constant C_LONG_COUNT : natural := 65539;

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal load_total : std_logic_vector(31 downto 0)
        := (others => '0');

    signal load_valid : std_logic := '0';
    signal load_ready : std_logic;
    signal load_done : std_logic;
    signal load_error : std_logic;

    signal reuse_safe : std_logic := '1';

    signal start_valid : std_logic := '0';
    signal start_ready : std_logic;

    signal stop_request : std_logic := '0';

    signal sample_accept : std_logic := '0';
    signal sample_applied : std_logic := '0';

    signal drain_safe : std_logic := '0';

    signal sample_admit : std_logic;

    signal total : std_logic_vector(31 downto 0);
    signal accepted : std_logic_vector(31 downto 0);
    signal applied : std_logic_vector(31 downto 0);
    signal remaining : std_logic_vector(31 downto 0);

    signal inflight : std_logic;
    signal armed : std_logic;
    signal running : std_logic;
    signal stopping : std_logic;
    signal stopped : std_logic;

    signal finished : std_logic;
    signal finished_pulse : std_logic;
    signal protocol_error : std_logic;

begin

    clk <= not clk after 5 ns;

    dut : entity work.waveform_playback_progress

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
            report "TASK77 simulation timeout"
            severity failure;

    end process;

    stimulus : process

        procedure step is
        begin

            wait until rising_edge(clk);
            wait for 1 ns;

        end procedure;

        procedure publish(count : natural) is
        begin

            assert load_ready = '1'
                severity failure;

            load_total <=
                std_logic_vector(to_unsigned(count,32));

            load_valid <= '1';

            step;

            load_valid <= '0';

            assert load_done = '1' and
                   load_error = '0' and
                   armed = '1' and
                   unsigned(total) = count and
                   unsigned(remaining) = count and
                   unsigned(accepted) = 0 and
                   unsigned(applied) = 0
                report "Descriptor publication failed"
                severity failure;

        end procedure;

        procedure start_playback is
        begin

            assert start_ready = '1'
                severity failure;

            start_valid <= '1';

            step;

            start_valid <= '0';

            assert running = '1' and
                   sample_admit = '1'
                severity failure;

        end procedure;

        procedure accept_sample is
        begin

            assert sample_admit = '1'
                report "Sample admission unexpectedly closed"
                severity failure;

            sample_accept <= '1';

            step;

            sample_accept <= '0';

            assert inflight = '1' and
                   sample_admit = '0' and
                   finished = '0'
                report "Invalid in-flight state"
                severity failure;

        end procedure;

        procedure apply_sample is
        begin

            assert inflight = '1'
                severity failure;

            sample_applied <= '1';

            step;

            sample_applied <= '0';

            assert inflight = '0'
                severity failure;

        end procedure;

    begin

        step;
        step;

        rst <= '0';
        step;

        assert load_ready = '1' and
               sample_admit = '0' and
               finished = '0' and
               protocol_error = '0'
            severity failure;

        -- Test 1: reject a zero-length waveform.

        load_total <= x"00000000";
        load_valid <= '1';

        step;

        load_valid <= '0';

        assert load_error = '1' and
               load_done = '0' and
               armed = '0' and
               unsigned(total) = 0
            severity failure;

        step;

        report "ZERO_LENGTH_DESCRIPTOR_REJECTED_PASS";

        -- Test 2: prove count width beyond 16 bits.

        publish(C_LONG_COUNT);
        start_playback;

        for i in 1 to C_LONG_COUNT loop

            accept_sample;

            assert unsigned(accepted) = i and
                   unsigned(applied) = i-1 and
                   unsigned(remaining) = C_LONG_COUNT-i+1 and
                   finished = '0' and
                   finished_pulse = '0'
                report "Accepted-sample count mismatch"
                severity failure;

            if i = 65536 then

                assert accepted = x"00010000"
                    severity failure;

                report "SIXTEEN_BIT_BOUNDARY_CROSSED_PASS";

            end if;

            if i = C_LONG_COUNT then

                -- The final sample has been accepted,
                -- but LDAC has not yet applied it.

                for delay_cycle in 1 to 25 loop

                    step;

                    assert accepted = x"00010003" and
                           applied = x"00010002" and
                           remaining = x"00000001" and
                           inflight = '1' and
                           sample_admit = '0' and
                           load_ready = '0' and
                           finished = '0' and
                           finished_pulse = '0'
                        report "Premature waveform completion"
                        severity failure;

                end loop;

                report "FINAL_ACCEPT_NOT_PLAYBACK_FINISH_PASS";

            end if;

            apply_sample;

            assert unsigned(applied) = i and
                   unsigned(remaining) = C_LONG_COUNT-i
                report "Applied-sample count mismatch"
                severity failure;

            if i < C_LONG_COUNT then

                assert sample_admit = '1' and
                       finished = '0' and
                       finished_pulse = '0'
                    severity failure;

            end if;

        end loop;

        assert accepted = x"00010003" and
               applied = x"00010003" and
               remaining = x"00000000" and
               finished = '1' and
               finished_pulse = '1' and
               running = '0' and
               sample_admit = '0'
            report "Natural waveform completion failed"
            severity failure;

        report "NATURAL_COMPLETION_ON_FINAL_APPLY_PASS";

        report "TASK77_LONG_ACCEPTED=" &
               integer'image(to_integer(unsigned(accepted)));

        report "TASK77_LONG_APPLIED=" &
               integer'image(to_integer(unsigned(applied)));

        for i in 1 to 100 loop

            step;

            assert finished = '1' and
                   finished_pulse = '0' and
                   sample_admit = '0' and
                   accepted = x"00010003" and
                   applied = x"00010003"
                severity failure;

        end loop;

        report "NO_COUNTER_WRAP_OR_AUTOMATIC_RESTART_PASS";

        -- Test 3: playback completion does not
        -- override external memory-reuse permission.

        reuse_safe <= '0';
        load_total <= x"00000001";
        load_valid <= '1';

        for i in 1 to 10 loop

            step;

            assert load_ready = '0' and
                   load_done = '0' and
                   finished = '1' and
                   total = x"00010003"
                severity failure;

        end loop;

        load_valid <= '0';

        report "FINISHED_IS_NOT_MEMORY_REUSE_PERMISSION_PASS";

        reuse_safe <= '1';
        step;

        -- Test 4: a one-sample waveform.

        publish(1);
        start_playback;

        accept_sample;

        assert unsigned(remaining) = 1 and
               finished = '0'
            severity failure;

        apply_sample;

        assert finished = '1' and
               finished_pulse = '1' and
               unsigned(remaining) = 0
            severity failure;

        step;

        report "SINGLE_SAMPLE_WAVEFORM_PASS";

        -- Test 5: stop with one committed sample
        -- still waiting for its applied event.

        publish(257);
        start_playback;

        for i in 1 to 10 loop
            accept_sample;
            apply_sample;
        end loop;

        accept_sample;

        stop_request <= '1';

        step;

        assert stopping = '1' and
               inflight = '1' and
               sample_admit = '0' and
               finished = '0' and
               unsigned(accepted) = 11 and
               unsigned(applied) = 10
            severity failure;

        for i in 1 to 20 loop

            step;

            assert stopping = '1' and
                   stopped = '0' and
                   finished = '0'
                severity failure;

        end loop;

        apply_sample;

        assert stopping = '1' and
               stopped = '0' and
               unsigned(applied) = 11 and
               unsigned(remaining) = 246
            severity failure;

        -- No new samples after stop.
        -- Cleanup acknowledgement is still absent.

        for i in 1 to 20 loop

            step;

            assert stopping = '1' and
                   stopped = '0' and
                   sample_admit = '0' and
                   load_ready = '0'
                severity failure;

        end loop;

        drain_safe <= '1';

        step;

        assert stopped = '1' and
               finished = '0' and
               unsigned(accepted) = 11 and
               unsigned(applied) = 11 and
               unsigned(remaining) = 246
            severity failure;

        report "COMMITTED_SAMPLE_DRAIN_DURING_STOP_PASS";
        report "STOP_WAITS_FOR_EXTERNAL_CLEANUP_PASS";

        report "TASK77_STOP_APPLIED=" &
               integer'image(to_integer(unsigned(applied)));

        report "TASK77_STOP_REMAINING=" &
               integer'image(to_integer(unsigned(remaining)));

        stop_request <= '0';
        drain_safe <= '0';

        step;

        -- Test 6: stop coincides with final apply.
        -- Explicit stop takes precedence.

        publish(1);
        start_playback;
        accept_sample;

        stop_request <= '1';
        sample_applied <= '1';

        step;

        sample_applied <= '0';

        assert stopping = '1' and
               inflight = '0' and
               finished = '0' and
               finished_pulse = '0' and
               unsigned(applied) = 1
            severity failure;

        drain_safe <= '1';

        step;

        assert stopped = '1'
            severity failure;

        report "STOP_PRIORITY_OVER_FINAL_APPLY_PASS";

        stop_request <= '0';
        drain_safe <= '0';

        step;

        -- Test 7: verify maximum theoretical
        -- shared DDR sample capacity fits.

        publish(268435456);

        assert total = x"10000000" and
               remaining = x"10000000"
            severity failure;

        report "MAXIMUM_DDR_SAMPLE_COUNT_WIDTH_PASS";

        start_playback;

        -- Apply without an accepted sample.
        -- Must enter a sticky fail-stop state.

        sample_applied <= '1';

        step;

        sample_applied <= '0';

        assert protocol_error = '1' and
               sample_admit = '0' and
               load_ready = '0' and
               start_ready = '0' and
               finished = '0' and
               unsigned(accepted) = 0 and
               unsigned(applied) = 0
            severity failure;

        for i in 1 to 20 loop

            step;

            assert protocol_error = '1' and
                   sample_admit = '0' and
                   load_ready = '0'
                severity failure;

        end loop;

        report "UNEXPECTED_APPLIED_EVENT_FAIL_STOP_PASS";

        -- Coordinated reset in this isolated test.

        rst <= '1';

        step;

        rst <= '0';

        step;

        assert protocol_error = '0' and
               load_ready = '1' and
               unsigned(total) = 0 and
               unsigned(accepted) = 0 and
               unsigned(applied) = 0
            severity failure;

        report "RESET_RECOVERY_PASS";

        -- Test 8: reject a second accept while
        -- the first sample is still in flight.

        publish(2);
        start_playback;
        accept_sample;

        sample_accept <= '1';

        step;

        sample_accept <= '0';

        assert protocol_error = '1' and
               sample_admit = '0' and
               finished = '0' and
               unsigned(accepted) = 1 and
               unsigned(applied) = 0
            severity failure;

        report "DUPLICATE_ACCEPT_FAIL_STOP_PASS";

        report "WAVEFORM_PLAYBACK_PROGRESS_TEST_PASS";

        std.env.stop;
        wait;

    end process;

end architecture;
