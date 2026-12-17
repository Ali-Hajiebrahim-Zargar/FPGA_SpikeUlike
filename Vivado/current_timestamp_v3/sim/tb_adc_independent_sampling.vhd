library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_adc_independent_sampling is
end entity;

architecture sim of tb_adc_independent_sampling is

    type nat_array is array(0 to 3) of natural;

    type byte_array is array(0 to 3)
        of std_logic_vector(7 downto 0);

    type word_array is array(0 to 3)
        of std_logic_vector(31 downto 0);

    type time_array is array(0 to 3)
        of std_logic_vector(63 downto 0);

    type level_array is array(0 to 3)
        of std_logic_vector(15 downto 0);

    constant PERIODS : nat_array :=
        (400,500,600,700);

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal global_time :
        std_logic_vector(63 downto 0);

    signal cmd_data : byte_array :=
        (others => x"00");

    signal cmd_valid : std_logic := '0';
    signal cmd_last : std_logic := '0';

    signal cmd_ready : std_logic_vector(0 to 3);

    signal ready : std_logic := '0';

    signal valid : std_logic_vector(0 to 3);
    signal last : std_logic_vector(0 to 3);

    signal out_data : byte_array;
    signal out_time : time_array;

    signal time_valid : std_logic_vector(0 to 3);

    signal level : level_array;
    signal dropped : word_array;
    signal actual_period : word_array;

    signal errors : std_logic_vector(0 to 3);
    signal masks : byte_array;

    signal completed : nat_array := (others => 0);
    signal delivered : nat_array := (others => 0);

begin

    clk <= not clk after 5 ns;

    timer : entity work.global_timestamp_64
        port map (
            CLK_I => clk,
            RST_I => rst,
            TIME_O => global_time
        );

    g_adc : for i in 0 to 3 generate

        signal cs : std_logic;
        signal sclk : std_logic;

        signal addr :
            std_logic_vector(2 downto 0);

        signal douta,doutb : std_logic;

        signal pulse : std_logic;

        signal sample_a,sample_b :
            std_logic_vector(11 downto 0);

    begin

        dut : entity work.ad7266_axis_driver
            generic map (
                G_FIFO_DEPTH => 4,
                G_SPI_DIV_HALF => 10,
                G_ACQ_CYCLES => 16
            )
            port map (
                CLK_I => clk,
                RST_I => rst,

                S_CMD_TDATA_I => cmd_data(i),
                S_CMD_TVALID_I => cmd_valid,
                S_CMD_TREADY_O => cmd_ready(i),
                S_CMD_TLAST_I => cmd_last,

                M_AXIS_TDATA_O => out_data(i),
                M_AXIS_TVALID_O => valid(i),
                M_AXIS_TREADY_I => ready,
                M_AXIS_TLAST_O => last(i),

                ADC_CS_O => cs,
                ADC_SCLK_O => sclk,
                ADC_A_O => addr,

                ADC_DOUTA_I => douta,
                ADC_DOUTB_I => doutb,

                ACTIVE_MASK_O => masks(i),
                BUSY_O => open,
                SAMPLE_VALID_PULSE_O => pulse,

                GLOBAL_TIME_I => global_time,

                M_SAMPLE_TIME_O => out_time(i),
                M_SAMPLE_TIME_VALID_O =>
                    time_valid(i),

                FIFO_LEVEL_O => level(i),
                DROPPED_COUNT_O => dropped(i),
                PERIOD_CYCLES_O =>
                    actual_period(i),

                CONFIG_ERROR_O => errors(i)
            );

        adc_model : entity work.ad7266_spi_sine_model
            port map (
                CLK_I => clk,
                RST_I => rst,
                ADC_CS_I => cs,
                ADC_SCLK_I => sclk,
                ADC_A_I => addr,
                ADC_DOUTA_O => douta,
                ADC_DOUTB_O => doutb,
                SAMPLE_A_DEBUG_O => sample_a,
                SAMPLE_B_DEBUG_O => sample_b,
                CONVERSION_PULSE_O => open
            );

        scoreboard : process(clk)

            type packet_t is array(0 to 5)
                of std_logic_vector(7 downto 0);

            type packets_t is array(0 to 4)
                of packet_t;

            type times_t is array(0 to 4)
                of std_logic_vector(63 downto 0);

            variable expected : packets_t;
            variable expected_time : times_t;

            variable prev_cs : std_logic := '1';

            variable previous_time :
                unsigned(63 downto 0);

            variable capture_time :
                unsigned(63 downto 0);

            variable starts : natural := 0;
            variable count : natural := 0;

            variable packet_index : natural := 0;
            variable byte_index : natural := 0;

            variable pair : natural;

        begin

            if rising_edge(clk) then

                if rst = '1' then

                    prev_cs := '1';
                    starts := 0;
                    count := 0;
                    packet_index := 0;
                    byte_index := 0;

                    completed(i) <= 0;
                    delivered(i) <= 0;

                else

                    if prev_cs = '1' and cs = '0' then

                        -- Counter value from the edge
                        -- that asserted ADC CS.

                        capture_time :=
                            unsigned(global_time)-1;

                        if starts > 0 then

                            assert capture_time -
                                previous_time =
                                to_unsigned(PERIODS(i),64)

                                report
                                "ADC PERIOD CHANGED: " &
                                integer'image(i+1)

                                severity failure;

                        end if;

                        pair := to_integer(unsigned(addr));

                        assert pair = (starts mod 2)*2
                            report "ADC PAIR ORDER ERROR"
                            severity failure;

                        previous_time := capture_time;
                        starts := starts+1;

                    end if;

                    prev_cs := cs;

                    if pulse = '1' then

                        -- Four queued records plus
                        -- one output staging record.

                        if count < 5 then

                            expected(count)(0) :=
                                std_logic_vector(
                                    to_unsigned(pair+1,8)
                                );

                            expected(count)(1) :=
                                "0000" &
                                sample_a(11 downto 8);

                            expected(count)(2) :=
                                sample_a(7 downto 0);

                            expected(count)(3) :=
                                std_logic_vector(
                                    to_unsigned(pair+7,8)
                                );

                            expected(count)(4) :=
                                "0000" &
                                sample_b(11 downto 8);

                            expected(count)(5) :=
                                sample_b(7 downto 0);

                            expected_time(count) :=
                                std_logic_vector(capture_time);

                        end if;

                        count := count+1;
                        completed(i) <= count;

                    end if;

                    if valid(i) = '1' then

                        assert packet_index < 5
                            report "UNEXPECTED EXTRA PACKET"
                            severity failure;

                        assert time_valid(i) = '1'
                            report "MISSING SAMPLE TIMESTAMP"
                            severity failure;

                        assert out_data(i) =
                            expected(packet_index)(byte_index)

                            report "ADC PAYLOAD MISMATCH"
                            severity failure;

                        assert out_time(i) =
                            expected_time(packet_index)

                            report "ADC TIMESTAMP MISMATCH"
                            severity failure;

                        assert (last(i) = '1') =
                            (byte_index = 5)

                            report "ADC TLAST MISMATCH"
                            severity failure;

                        if ready = '1' then

                            if byte_index = 5 then

                                byte_index := 0;
                                packet_index := packet_index+1;
                                delivered(i) <= packet_index;

                            else

                                byte_index := byte_index+1;

                            end if;

                        end if;

                    end if;

                end if;

            end if;

        end process;

    end generate;

    stimulus : process

        procedure send_byte(
            data : byte_array;
            final_byte : std_logic
        ) is
        begin

            wait until falling_edge(clk);

            cmd_data <= data;
            cmd_valid <= '1';
            cmd_last <= final_byte;

            for k in 1 to 500 loop

                wait until rising_edge(clk);

                -- All four receivers must accept the
                -- simultaneous broadcast test beat.

                exit when cmd_ready = "1111";

            end loop;

            assert cmd_ready = "1111"
                report "ADC COMMAND TIMEOUT"
                severity failure;

            wait until falling_edge(clk);

            cmd_valid <= '0';
            cmd_last <= '0';

        end procedure;

        variable bytes : byte_array;

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        rst <= '0';

        -- Enable pairs 0 and 2, with a different period
        -- for every ADC.

        send_byte((others => x"A0"),'0');

        for b in 3 downto 0 loop

            for i in 0 to 3 loop

                bytes(i) := std_logic_vector(
                    to_unsigned(
                        (PERIODS(i)/(256**b)) mod 256,8
                    )
                );

            end loop;

            if b = 0 then
                send_byte(bytes,'1');
            else
                send_byte(bytes,'0');
            end if;

        end loop;

        -- Keep the telemetry completely blocked.

        wait for 60 us;

        for i in 0 to 3 loop

            assert unsigned(actual_period(i)) =
                PERIODS(i)

                report "ADC CONFIGURATION MISMATCH"
                severity failure;

            assert unsigned(level(i)) = 4
                report "FIFO DID NOT FILL"
                severity failure;

            assert valid(i) = '1'
                report "OUTPUT STAGING RECORD MISSING"
                severity failure;

            assert unsigned(dropped(i)) > 0
                report "DROP COUNTER NOT INCREMENTED"
                severity failure;

        end loop;

        report "FOUR INDEPENDENT SAMPLING PERIODS: PASS";
        report "SAMPLING DURING TELEMETRY STALL: PASS";

        -- Legacy mask-only command disables all pairs.

        send_byte((others => x"00"),'1');

        wait for 5 us;

        for i in 0 to 3 loop

            assert masks(i) = x"00"
                report "LEGACY STOP COMMAND FAILURE"
                severity failure;

            assert completed(i) =
                to_integer(unsigned(dropped(i)))+5

                report "ADC LOSS ACCOUNTING FAILURE"
                severity failure;

            report "ADC " & integer'image(i+1) &
                " CONVERSIONS=" &
                integer'image(completed(i)) &
                " DROPPED=" &
                integer'image(
                    to_integer(unsigned(dropped(i)))
                );

        end loop;

        report "LEGACY MASK COMMAND: PASS";
        report "FIFO LOSS ACCOUNTING: PASS";

        ready <= '1';

        wait for 2 us;

        for i in 0 to 3 loop

            assert delivered(i) = 5
                report "ADC DELIVERY COUNT FAILURE"
                severity failure;

            assert unsigned(level(i)) = 0
                report "FIFO DRAIN FAILURE"
                severity failure;

            assert valid(i) = '0'
                report "EXTRA ADC RECORD"
                severity failure;

        end loop;

        report "ALL 20 BUFFERED RECORDS: PASS";
        report "SPI SAMPLE VALUES AND TIMESTAMPS: PASS";

        -- Invalid period: one cycle.
        -- Settings must not be changed.

        send_byte((others => x"FC"),'0');
        send_byte((others => x"00"),'0');
        send_byte((others => x"00"),'0');
        send_byte((others => x"00"),'0');
        send_byte((others => x"01"),'1');

        wait for 200 ns;

        for i in 0 to 3 loop

            assert errors(i) = '1'
                report "INVALID PERIOD NOT REJECTED"
                severity failure;

            assert masks(i) = x"00"
                report "INVALID COMMAND CHANGED MASK"
                severity failure;

            assert unsigned(actual_period(i)) =
                PERIODS(i)

                report "INVALID COMMAND CHANGED PERIOD"
                severity failure;

        end loop;

        report "INVALID PERIOD ATOMIC REJECTION: PASS";
        report "ADC_INDEPENDENT_SAMPLING_TEST_PASS";

        std.env.finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 100 us;

        assert false
            report "ADC WATCHDOG TIMEOUT"
            severity failure;

        wait;

    end process;

end architecture;