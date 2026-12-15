library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

use std.env.all;

entity tb_waveform_sample_unpacker is
end entity;


architecture sim of tb_waveform_sample_unpacker is

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal s_data :
        std_logic_vector(127 downto 0) :=
        (others => '0');

    signal s_count :
        std_logic_vector(3 downto 0) :=
        (others => '0');

    signal s_valid : std_logic := '0';
    signal s_ready : std_logic;
    signal s_last : std_logic := '0';

    signal m_data :
        std_logic_vector(15 downto 0);

    signal m_valid : std_logic;
    signal m_ready : std_logic := '0';
    signal m_last : std_logic;

    signal error_pulse : std_logic;

    signal input_beats : natural := 0;
    signal valid_beats : natural := 0;
    signal invalid_beats : natural := 0;

    signal output_samples : natural := 0;
    signal output_last_count : natural := 0;
    signal error_count : natural := 0;

    signal stalled_cycles : natural := 0;
    signal replacement_cycles : natural := 0;

    function count_for_beat(
        b : natural
    ) return natural is
    begin

        if b = 64 then
            return 3;
        end if;

        return (b mod 8)+1;

    end function;


    function last_for_beat(
        b : natural
    ) return std_logic is
    begin

        if count_for_beat(b) < 8 then
            return '1';
        end if;

        if (b/8) mod 2 = 0 then
            return '0';
        else
            return '1';
        end if;

    end function;


    function sample_value(
        b : natural;
        lane : natural
    ) return std_logic_vector is
    begin

        return std_logic_vector(
            to_unsigned(
                4096+b*16+lane,16
            )
        );

    end function;


    function make_beat(
        b : natural;
        count : natural
    ) return std_logic_vector is

        variable data :
            std_logic_vector(127 downto 0);

    begin

        for lane in 0 to 7 loop

            if lane < count then

                data(lane*16+15 downto lane*16) :=
                    sample_value(b,lane);

            else

                -- Distinct padding value.
                -- Must never appear on valid output.

                data(lane*16+15 downto lane*16) :=
                    x"DEAD";

            end if;

        end loop;

        return data;

    end function;

begin

    clk <= not clk after 5 ns;

    dut : entity work.waveform_sample_unpacker

        port map (

            CLK_I => clk,
            RST_I => rst,

            S_DATA_I => s_data,
            S_VALID_SAMPLES_I => s_count,
            S_VALID_I => s_valid,
            S_READY_O => s_ready,
            S_LAST_I => s_last,

            M_DATA_O => m_data,
            M_VALID_O => m_valid,
            M_READY_I => m_ready,
            M_LAST_O => m_last,

            ERROR_O => error_pulse

        );


    -- Downstream receiver:
    -- initial stall, then recurring backpressure,
    -- followed by a continuous-ready interval.

    receiver : process

        variable cycle : natural := 0;

    begin

        wait until falling_edge(clk);

        if rst = '1' then

            m_ready <= '0';
            cycle := 0;

        else

            cycle := cycle+1;

            if cycle <= 20 then

                m_ready <= '0';

            elsif cycle mod 40 < 10 then

                m_ready <= '1';

            elsif cycle mod 5 < 3 then

                m_ready <= '1';

            else

                m_ready <= '0';

            end if;

        end if;

    end process;


    scoreboard : process(clk)

        variable beat_index : natural := 0;
        variable lane_index : natural := 0;

        variable expected_last : std_logic;

        variable was_stalled : boolean := false;

        variable saved_data :
            std_logic_vector(15 downto 0);

        variable saved_last : std_logic;

        variable accepted_count : natural;

    begin

        if rising_edge(clk) then

            if rst = '1' then

                beat_index := 0;
                lane_index := 0;

                was_stalled := false;

                input_beats <= 0;
                valid_beats <= 0;
                invalid_beats <= 0;

                output_samples <= 0;
                output_last_count <= 0;
                error_count <= 0;

                stalled_cycles <= 0;
                replacement_cycles <= 0;

            else

                if s_valid = '1' and
                   s_ready = '1' then

                    input_beats <= input_beats+1;

                    accepted_count :=
                        to_integer(unsigned(s_count));

                    if accepted_count >= 1 and
                       accepted_count <= 8 then

                        valid_beats <= valid_beats+1;

                    else

                        invalid_beats <= invalid_beats+1;

                    end if;

                end if;

                if error_pulse = '1' then

                    error_count <= error_count+1;

                end if;

                if was_stalled then

                    assert m_valid = '1'
                        report "VALID lost during stall"
                        severity failure;

                    assert m_data = saved_data
                        report "DATA changed during stall"
                        severity failure;

                    assert m_last = saved_last
                        report "LAST changed during stall"
                        severity failure;

                end if;

                was_stalled :=
                    m_valid = '1' and m_ready = '0';

                saved_data := m_data;
                saved_last := m_last;

                if was_stalled then

                    stalled_cycles <=
                        stalled_cycles+1;

                end if;

                if m_valid = '1' and
                   m_ready = '1' then

                    assert beat_index <= 64
                        report "Unexpected extra sample"
                        severity failure;

                    assert beat_index < valid_beats
                        report "Output without accepted beat"
                        severity failure;

                    assert m_data =
                        sample_value(
                            beat_index,lane_index
                        )

                        report "Sample data or ordering mismatch"
                        severity failure;

                    assert m_data /= x"DEAD"
                        report "Padding leaked into output"
                        severity failure;

                    expected_last := '0';

                    if lane_index =
                       count_for_beat(beat_index)-1 then

                        expected_last :=
                            last_for_beat(beat_index);

                        if s_valid = '1' and
                           s_ready = '1' then

                            replacement_cycles <=
                                replacement_cycles+1;

                        end if;

                    end if;

                    assert m_last = expected_last
                        report "Output LAST mismatch"
                        severity failure;

                    if m_last = '1' then

                        output_last_count <=
                            output_last_count+1;

                    end if;

                    output_samples <=
                        output_samples+1;

                    lane_index := lane_index+1;

                    if lane_index =
                       count_for_beat(beat_index) then

                        lane_index := 0;
                        beat_index := beat_index+1;

                    end if;

                end if;

            end if;

        end if;

    end process;


    stimulus : process

        procedure send_beat(
            data : std_logic_vector(127 downto 0);
            count : natural;
            last : std_logic
        ) is
        begin

            -- Called at a falling clock edge.

            s_data <= data;

            s_count <= std_logic_vector(
                to_unsigned(count,4)
            );

            s_last <= last;
            s_valid <= '1';

            loop

                wait until rising_edge(clk);

                exit when s_ready = '1';

            end loop;

            wait until falling_edge(clk);

            s_valid <= '0';
            s_last <= '0';

        end procedure;


        procedure wait_for_drain(
            expected : natural
        ) is

            variable completed : boolean := false;

        begin

            for k in 0 to 10000 loop

                wait until falling_edge(clk);

                if output_samples = expected and
                   m_valid = '0' then

                    completed := true;
                    exit;

                end if;

            end loop;

            assert completed
                report "Output drain timeout"
                severity failure;

        end procedure;

        variable count : natural;

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        assert m_valid = '0' and
               s_ready = '0'
            report "Reset interface state invalid"
            severity failure;

        rst <= '0';

        wait until falling_edge(clk);

        -- 64 beats: every valid sample count from
        -- 1 through 8 is exercised eight times.

        for b in 0 to 63 loop

            count := count_for_beat(b);

            send_beat(
                make_beat(b,count),
                count,
                last_for_beat(b)
            );

        end loop;

        wait_for_drain(288);

        assert valid_beats = 64 and
               invalid_beats = 0
            severity failure;

        assert output_samples = 288
            severity failure;

        assert output_last_count = 60
            severity failure;

        assert error_count = 0
            severity failure;

        assert stalled_cycles > 20
            report "Insufficient stall coverage"
            severity failure;

        assert replacement_cycles > 0
            report "No simultaneous replacement observed"
            severity failure;

        report "ALL_EIGHT_SAMPLE_COUNTS_PASS";
        report "LITTLE_ENDIAN_SAMPLE_ORDER_PASS";
        report "PADDING_REMOVAL_PASS";
        report "BURST_LAST_PROPAGATION_PASS";
        report "OUTPUT_BACKPRESSURE_STABILITY_PASS";
        report "SIMULTANEOUS_REPLACEMENT_PASS";

        -- Invalid count zero.

        send_beat(
            (others => '1'),0,'1'
        );

        assert error_pulse = '1' and
               m_valid = '0'
            severity failure;

        wait until falling_edge(clk);

        -- Invalid count above eight.

        send_beat(
            (others => '1'),9,'1'
        );

        assert error_pulse = '1' and
               m_valid = '0'
            severity failure;

        wait until falling_edge(clk);

        -- Largest representable invalid count.

        send_beat(
            (others => '1'),15,'1'
        );

        assert error_pulse = '1' and
               m_valid = '0'
            severity failure;

        wait until falling_edge(clk);

        assert error_count = 3
            severity failure;

        assert output_samples = 288
            report "Invalid beat leaked output"
            severity failure;

        report "INVALID_SAMPLE_COUNT_REJECTION_PASS";

        -- Recovery with a new three-sample beat.

        send_beat(
            make_beat(64,3),3,'1'
        );

        wait_for_drain(291);

        for k in 1 to 10 loop

            wait until falling_edge(clk);

            assert m_valid = '0'
                report "Duplicated output after drain"
                severity failure;

        end loop;

        assert input_beats = 68
            severity failure;

        assert valid_beats = 65
            severity failure;

        assert invalid_beats = 3
            severity failure;

        assert error_count = 3
            severity failure;

        assert output_samples = 291
            severity failure;

        assert output_last_count = 61
            severity failure;

        report "UNPACKER_ERROR_RECOVERY_PASS";
        report "NO_MISSING_OR_DUPLICATED_SAMPLES_PASS";

        report "TOTAL_INPUT_BEATS=" &
            integer'image(input_beats);

        report "TOTAL_VALID_BEATS=" &
            integer'image(valid_beats);

        report "TOTAL_INVALID_BEATS=" &
            integer'image(invalid_beats);

        report "TOTAL_OUTPUT_SAMPLES=" &
            integer'image(output_samples);

        report "TOTAL_OUTPUT_LAST=" &
            integer'image(output_last_count);

        report "TOTAL_ERROR_PULSES=" &
            integer'image(error_count);

        report "TOTAL_STALLED_CYCLES=" &
            integer'image(stalled_cycles);

        report "TOTAL_REPLACEMENT_CYCLES=" &
            integer'image(replacement_cycles);

        report "WAVEFORM_SAMPLE_UNPACKER_TEST_PASS";

        finish;
        wait;

    end process;


    watchdog : process
    begin

        wait for 200 us;

        assert false
            report "Unpacker test watchdog expired"
            severity failure;

        wait;

    end process;

end architecture;