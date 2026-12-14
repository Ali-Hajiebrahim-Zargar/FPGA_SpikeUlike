library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

library std;
use std.env.all;

entity tb_adc_telemetry_v4_integration is
end entity;

architecture sim of tb_adc_telemetry_v4_integration is

    type t_bytes is array (0 to 3)
        of std_logic_vector(7 downto 0);

    type t_times is array (0 to 3)
        of std_logic_vector(63 downto 0);

    type t_words16 is array (0 to 3)
        of std_logic_vector(15 downto 0);

    type t_words32 is array (0 to 3)
        of std_logic_vector(31 downto 0);

    type t_counts is array (0 to 3) of natural;

    type t_timestamp_memory is array (0 to 3, 0 to 255)
        of std_logic_vector(63 downto 0);

    type t_frame is array (0 to 17)
        of std_logic_vector(7 downto 0);

    constant PERIODS : t_counts :=
        (200, 280, 360, 440);

    constant MASKS : t_bytes :=
        (x"80", x"40", x"20", x"10");

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal global_time :
        std_logic_vector(63 downto 0);

    signal cmd_data : t_bytes :=
        (others => (others => '0'));

    signal cmd_valid : std_logic_vector(0 to 3) :=
        (others => '0');

    signal cmd_last : std_logic_vector(0 to 3) :=
        (others => '0');

    signal cmd_ready : std_logic_vector(0 to 3);

    signal adc_data : t_bytes;

    signal adc_valid : std_logic_vector(0 to 3);
    signal adc_ready : std_logic_vector(0 to 3);
    signal adc_last : std_logic_vector(0 to 3);

    signal adc_cs : std_logic_vector(0 to 3);
    signal adc_busy : std_logic_vector(0 to 3);
    signal adc_error : std_logic_vector(0 to 3);

    signal adc_time : t_times;
    signal adc_time_valid : std_logic_vector(0 to 3);

    signal adc_level : t_words16;
    signal adc_dropped : t_words32;
    signal adc_period : t_words32;

    constant DOUTA : std_logic_vector(0 to 3) :=
        "1010";

    constant DOUTB : std_logic_vector(0 to 3) :=
        "0101";

    signal tm_data : std_logic_vector(7 downto 0);
    signal tm_valid : std_logic;
    signal tm_last : std_logic;
    signal tm_ready : std_logic := '0';

    signal tm_overflow : std_logic;

    signal drain_enable : std_logic := '0';

    signal produced_count : t_counts :=
        (others => 0);

    signal received_count : t_counts :=
        (others => 0);

    signal accepted_packets : natural := 0;
    signal stalled_cycles : natural := 0;

begin

    clk <= not clk after 5 ns;

    timer : entity work.global_timestamp_64
        generic map (
            G_WIDTH => 64
        )
        port map (
            CLK_I => clk,
            RST_I => rst,
            TIME_O => global_time
        );

    g_adc : for i in 0 to 3 generate

        adc : entity work.AD7266_AXIS_DRIVER
            generic map (
                G_SPI_DIV_HALF => 4,
                G_ACQ_CYCLES => 16,
                G_CHANNEL_COUNT => 6,
                G_FIFO_DEPTH => 32,
                G_DEFAULT_PERIOD_CYCLES => 1000
            )
            port map (
                CLK_I => clk,
                RST_I => rst,

                S_CMD_TDATA_I => cmd_data(i),
                S_CMD_TVALID_I => cmd_valid(i),
                S_CMD_TREADY_O => cmd_ready(i),
                S_CMD_TLAST_I => cmd_last(i),

                M_AXIS_TDATA_O => adc_data(i),
                M_AXIS_TVALID_O => adc_valid(i),
                M_AXIS_TREADY_I => adc_ready(i),
                M_AXIS_TLAST_O => adc_last(i),

                ADC_CS_O => adc_cs(i),
                ADC_SCLK_O => open,
                ADC_A_O => open,

                ADC_DOUTA_I => DOUTA(i),
                ADC_DOUTB_I => DOUTB(i),

                ACTIVE_MASK_O => open,
                BUSY_O => adc_busy(i),
                SAMPLE_VALID_PULSE_O => open,

                GLOBAL_TIME_I => global_time,

                M_SAMPLE_TIME_O => adc_time(i),
                M_SAMPLE_TIME_VALID_O =>
                    adc_time_valid(i),

                FIFO_LEVEL_O => adc_level(i),
                DROPPED_COUNT_O => adc_dropped(i),
                PERIOD_CYCLES_O => adc_period(i),
                CONFIG_ERROR_O => adc_error(i)
            );

    end generate;

    manager : entity work.AXIS_TELEMETRY_DATA_MANAGER
        generic map (
            G_VERSION => x"04",
            G_MAX_PAYLOAD_BYTES => 256,
            G_HPU_SOURCE_ID => x"09"
        )
        port map (
            CLK_I => clk,
            RST_I => rst,
            TIME_I => global_time,

            S_DAC1_TDATA_I => x"00",
            S_DAC1_TVALID_I => '0',
            S_DAC1_TREADY_O => open,
            S_DAC1_TLAST_I => '0',
            S_DAC1_TIME_I => (others => '0'),
            S_DAC1_TIME_VALID_I => '0',
            S_DAC2_TDATA_I => x"00",
            S_DAC2_TVALID_I => '0',
            S_DAC2_TREADY_O => open,
            S_DAC2_TLAST_I => '0',
            S_DAC2_TIME_I => (others => '0'),
            S_DAC2_TIME_VALID_I => '0',
            S_DAC3_TDATA_I => x"00",
            S_DAC3_TVALID_I => '0',
            S_DAC3_TREADY_O => open,
            S_DAC3_TLAST_I => '0',
            S_DAC3_TIME_I => (others => '0'),
            S_DAC3_TIME_VALID_I => '0',
            S_DAC4_TDATA_I => x"00",
            S_DAC4_TVALID_I => '0',
            S_DAC4_TREADY_O => open,
            S_DAC4_TLAST_I => '0',
            S_DAC4_TIME_I => (others => '0'),
            S_DAC4_TIME_VALID_I => '0',
            S_ADC1_TDATA_I => adc_data(0),
            S_ADC1_TVALID_I => adc_valid(0),
            S_ADC1_TREADY_O => adc_ready(0),
            S_ADC1_TLAST_I => adc_last(0),
            S_ADC1_TIME_I => adc_time(0),
            S_ADC1_TIME_VALID_I => adc_time_valid(0),
            S_ADC2_TDATA_I => adc_data(1),
            S_ADC2_TVALID_I => adc_valid(1),
            S_ADC2_TREADY_O => adc_ready(1),
            S_ADC2_TLAST_I => adc_last(1),
            S_ADC2_TIME_I => adc_time(1),
            S_ADC2_TIME_VALID_I => adc_time_valid(1),
            S_ADC3_TDATA_I => adc_data(2),
            S_ADC3_TVALID_I => adc_valid(2),
            S_ADC3_TREADY_O => adc_ready(2),
            S_ADC3_TLAST_I => adc_last(2),
            S_ADC3_TIME_I => adc_time(2),
            S_ADC3_TIME_VALID_I => adc_time_valid(2),
            S_ADC4_TDATA_I => adc_data(3),
            S_ADC4_TVALID_I => adc_valid(3),
            S_ADC4_TREADY_O => adc_ready(3),
            S_ADC4_TLAST_I => adc_last(3),
            S_ADC4_TIME_I => adc_time(3),
            S_ADC4_TIME_VALID_I => adc_time_valid(3),
            S_HPU_TDATA_I => x"00",
            S_HPU_TVALID_I => '0',
            S_HPU_TREADY_O => open,
            S_HPU_TLAST_I => '0',
            S_HPU_TIME_I => (others => '0'),
            S_HPU_TIME_VALID_I => '0',

            M_AXIS_TDATA_O => tm_data,
            M_AXIS_TVALID_O => tm_valid,
            M_AXIS_TREADY_I => tm_ready,
            M_AXIS_TLAST_O => tm_last,

            ACTIVE_SOURCE_O => open,
            PACKET_SENT_O => open,
            OVERFLOW_O => tm_overflow
        );

    -- The receiver starts fully blocked, then applies
    -- deterministic intermittent backpressure.

    receiver_ready : process
        variable n : natural := 0;
    begin
        wait until falling_edge(clk);

        if rst = '1' or drain_enable = '0' then
            tm_ready <= '0';
            n := 0;
        else
            n := n+1;

            if n mod 7 < 5 then
                tm_ready <= '1';
            else
                tm_ready <= '0';
            end if;
        end if;
    end process;

    scoreboard : process(clk)

        variable expected_time : t_timestamp_memory;

        variable prod : t_counts := (others => 0);
        variable cons : t_counts := (others => 0);

        variable prev_cs : std_logic_vector(0 to 3)
            := (others => '1');

        variable prev_time :
            std_logic_vector(63 downto 0)
            := (others => '0');

        variable frame : t_frame;
        variable pos : natural range 0 to 17 := 0;

        variable seq : natural := 0;
        variable source_idx : integer;

        variable stamp :
            std_logic_vector(63 downto 0);

        variable was_stalled : boolean := false;
        variable old_data : std_logic_vector(7 downto 0);
        variable old_last : std_logic;

        variable expected_a :
            std_logic_vector(11 downto 0);

        variable expected_b :
            std_logic_vector(11 downto 0);

    begin

        if rising_edge(clk) then

            if rst = '1' then

                prod := (others => 0);
                cons := (others => 0);

                prev_cs := (others => '1');
                prev_time := (others => '0');

                pos := 0;
                seq := 0;
                was_stalled := false;

                produced_count <= (others => 0);
                received_count <= (others => 0);
                accepted_packets <= 0;
                stalled_cycles <= 0;

            else

                assert tm_overflow = '0'
                    report "Unexpected telemetry overflow"
                    severity failure;

                -- Observe conversion starts independently
                -- of the ADC telemetry output.

                for i in 0 to 3 loop

                    if prev_cs(i) = '1' and
                       adc_cs(i) = '0' then

                        assert prod(i) < 256
                            report "Scoreboard capacity exceeded"
                            severity failure;

                        if prod(i) > 0 then

                            assert unsigned(prev_time) -
                                unsigned(
                                    expected_time(i,prod(i)-1)
                                ) =
                                to_unsigned(PERIODS(i),64)

                                report "ADC sampling interval mismatch"
                                severity failure;

                        end if;

                        expected_time(i,prod(i)) :=
                            prev_time;

                        prod(i) := prod(i)+1;

                    end if;

                end loop;

                prev_cs := adc_cs;
                prev_time := global_time;

                produced_count <= prod;

                -- AXI data must not change when stalled.

                if was_stalled then

                    assert tm_valid = '1'
                        report "TVALID lost under backpressure"
                        severity failure;

                    assert tm_data = old_data
                        report "TDATA changed under backpressure"
                        severity failure;

                    assert tm_last = old_last
                        report "TLAST changed under backpressure"
                        severity failure;

                end if;

                was_stalled :=
                    tm_valid = '1' and tm_ready = '0';

                old_data := tm_data;
                old_last := tm_last;

                if was_stalled then
                    stalled_cycles <= stalled_cycles+1;
                end if;

                if tm_valid = '1' and tm_ready = '1' then

                    frame(pos) := tm_data;

                    if pos = 17 then

                        assert tm_last = '1'
                            report "Missing final TLAST"
                            severity failure;

                        assert frame(0) = x"04"
                            report "Incorrect telemetry version"
                            severity failure;

                        assert unsigned(frame(1)) =
                            to_unsigned(seq mod 256,8)
                            report "Sequence number mismatch"
                            severity failure;

                        assert frame(11) = x"05"
                            report "Incorrect ADC payload length"
                            severity failure;

                        source_idx :=
                            to_integer(unsigned(frame(10)))-5;

                        assert source_idx >= 0 and
                               source_idx <= 3
                            report "Invalid ADC source identifier"
                            severity failure;

                        assert cons(source_idx) <
                               prod(source_idx)
                            report "Unexpected or duplicated packet"
                            severity failure;

                        for k in 0 to 7 loop

                            stamp(63-8*k downto 56-8*k) :=
                                frame(k+2);

                        end loop;

                        assert stamp =
                            expected_time(
                                source_idx,
                                cons(source_idx)
                            )
                            report "ADC acquisition timestamp mismatch"
                            severity failure;

                        assert unsigned(frame(12)) =
                            to_unsigned(source_idx+1,8)
                            report "Incorrect ADC A channel"
                            severity failure;

                        assert unsigned(frame(15)) =
                            to_unsigned(source_idx+7,8)
                            report "Incorrect ADC B channel"
                            severity failure;

                        expected_a :=
                            (others => DOUTA(source_idx));

                        expected_b :=
                            (others => DOUTB(source_idx));

                        assert frame(13) =
                            ("0000" & expected_a(11 downto 8))
                            and frame(14) =
                            expected_a(7 downto 0)
                            report "ADC A sample value mismatch"
                            severity failure;

                        assert frame(16) =
                            ("0000" & expected_b(11 downto 8))
                            and frame(17) =
                            expected_b(7 downto 0)
                            report "ADC B sample value mismatch"
                            severity failure;

                        cons(source_idx) :=
                            cons(source_idx)+1;

                        received_count <= cons;

                        seq := seq+1;
                        accepted_packets <= seq;

                        pos := 0;

                    else

                        assert tm_last = '0'
                            report "Premature TLAST"
                            severity failure;

                        pos := pos+1;

                    end if;

                end if;

            end if;

        end if;

    end process;

    stimulus : process

        procedure send_byte(
            i : natural;
            value : std_logic_vector(7 downto 0);
            last : std_logic
        ) is
        begin

            wait until falling_edge(clk);

            cmd_data(i) <= value;
            cmd_last(i) <= last;
            cmd_valid(i) <= '1';

            loop
                wait until rising_edge(clk);
                exit when cmd_ready(i) = '1';
            end loop;

            cmd_valid(i) <= '0';
            cmd_last(i) <= '0';

        end procedure;

        variable p : std_logic_vector(31 downto 0);
        variable total : natural := 0;
        variable drained : boolean := false;

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        rst <= '0';

        for i in 0 to 3 loop

            p := std_logic_vector(
                to_unsigned(PERIODS(i),32)
            );

            send_byte(i,MASKS(i),'0');

            send_byte(i,p(31 downto 24),'0');
            send_byte(i,p(23 downto 16),'0');
            send_byte(i,p(15 downto 8),'0');
            send_byte(i,p(7 downto 0),'1');

        end loop;

        -- No outgoing telemetry is accepted here.

        wait for 22 us;

        for i in 0 to 3 loop

            assert produced_count(i) >= 4
                report "ADC stopped sampling under backpressure"
                severity failure;

            assert received_count(i) = 0
                report "Unexpected accepted output packet"
                severity failure;

            assert unsigned(adc_period(i)) =
                to_unsigned(PERIODS(i),32)
                report "ADC period configuration mismatch"
                severity failure;

            assert unsigned(adc_dropped(i)) = 0
                report "Unexpected ADC FIFO loss"
                severity failure;

        end loop;

        report "ALL_FOUR_ADCS_SAMPLE_DURING_STALL_PASS"
            severity note;

        drain_enable <= '1';

        wait for 25 us;

        -- Stop new conversions without clearing
        -- the already captured FIFO records.

        for i in 0 to 3 loop
            send_byte(i,x"00",'1');
        end loop;

        for timeout in 0 to 10000 loop

            wait until falling_edge(clk);

            if adc_busy = "0000" and
               produced_count = received_count then

                drained := true;

                exit;

            end if;

        end loop;

        assert drained
            report "Timeout draining ADC telemetry"
            severity failure;

        wait for 1 us;

        for i in 0 to 3 loop

            assert produced_count(i) >= 10
                report "Insufficient ADC test coverage"
                severity failure;

            assert produced_count(i) =
                received_count(i)
                report "Missing or duplicated ADC conversion"
                severity failure;

            assert unsigned(adc_level(i)) = 0
                report "ADC FIFO did not drain"
                severity failure;

            assert unsigned(adc_dropped(i)) = 0
                report "Unexpected lost conversion"
                severity failure;

            assert adc_error(i) = '0'
                report "Unexpected ADC configuration error"
                severity failure;

            total := total+received_count(i);

            report "ADC" & integer'image(i+1) &
                "_PRODUCED=" &
                integer'image(produced_count(i)) &
                " RECEIVED=" &
                integer'image(received_count(i))
                severity note;

        end loop;

        assert accepted_packets = total
            report "Total packet count mismatch"
            severity failure;

        assert stalled_cycles > 100
            report "Insufficient backpressure coverage"
            severity failure;

        assert tm_valid = '0'
            report "Unexpected output after drain"
            severity failure;

        report "INDEPENDENT_CONVERSION_PERIODS_PASS"
            severity note;

        report "ADC_ACQUISITION_TIMESTAMPS_PASS"
            severity note;

        report "TELEMETRY_V4_PACKET_FORMAT_PASS"
            severity note;

        report "AXI_BACKPRESSURE_STABILITY_PASS"
            severity note;

        report "ZERO_DROPPED_CONVERSIONS_PASS"
            severity note;

        report "TOTAL_VERIFIED_PACKETS=" &
            integer'image(total)
            severity note;

        report "ADC_TELEMETRY_V4_INTEGRATION_TEST_PASS"
            severity note;

        stop;

        wait;

    end process;

    watchdog : process
    begin

        wait for 200 us;

        assert false
            report "Integration test watchdog expired"
            severity failure;

        wait;

    end process;

end architecture;