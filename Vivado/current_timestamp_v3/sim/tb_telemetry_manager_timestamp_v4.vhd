library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_telemetry_manager_timestamp_v4 is
end entity;

architecture sim of tb_telemetry_manager_timestamp_v4 is

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal global_time : std_logic_vector(63 downto 0)
        := x"0000000000000001";

    signal h_data : std_logic_vector(7 downto 0)
        := (others => '0');

    signal h_valid : std_logic := '0';
    signal h_ready : std_logic;
    signal h_last  : std_logic := '0';

    signal h_time : std_logic_vector(63 downto 0)
        := x"FEDCBA9876543210";

    signal h_time_valid : std_logic := '1';

    signal a_data : std_logic_vector(7 downto 0)
        := x"AB";

    signal a_valid : std_logic := '0';
    signal a_ready : std_logic;

    signal o_data : std_logic_vector(7 downto 0);
    signal o_valid : std_logic;
    signal o_ready : std_logic := '0';
    signal o_last : std_logic;

    signal packet_sent : std_logic;
    signal overflow : std_logic;

    signal sent_count : natural := 0;

    type byte_array is array(natural range <>)
        of std_logic_vector(7 downto 0);

    constant HPU_FRAME : byte_array := (
        x"04", x"00",
        x"FE", x"DC", x"BA", x"98",
        x"76", x"54", x"32", x"10",
        x"09", x"04",
        x"40", x"00", x"00", x"0B", x"51"
    );

    constant ADC_FRAME : byte_array := (
        x"04", x"01",
        x"01", x"23", x"45", x"67",
        x"89", x"AB", x"CD", x"EF",
        x"05", x"00",
        x"AB"
    );

    constant RESPONSE_FRAME : byte_array := (
        x"04", x"02",
        x"80", x"00", x"00", x"01",
        x"00", x"00", x"12", x"34",
        x"09", x"01",
        x"A1", x"5A"
    );

begin

    clk <= not clk after 5 ns;

    dut : entity work.axis_telemetry_data_manager

        port map (
            CLK_I => clk,
            RST_I => rst,
            TIME_I => global_time,

            S_DAC1_TDATA_I => x"00",
            S_DAC1_TVALID_I => '0',
            S_DAC1_TREADY_O => open,
            S_DAC1_TLAST_I => '0',

            S_DAC2_TDATA_I => x"00",
            S_DAC2_TVALID_I => '0',
            S_DAC2_TREADY_O => open,
            S_DAC2_TLAST_I => '0',

            S_DAC3_TDATA_I => x"00",
            S_DAC3_TVALID_I => '0',
            S_DAC3_TREADY_O => open,
            S_DAC3_TLAST_I => '0',

            S_DAC4_TDATA_I => x"00",
            S_DAC4_TVALID_I => '0',
            S_DAC4_TREADY_O => open,
            S_DAC4_TLAST_I => '0',

            S_ADC1_TDATA_I => a_data,
            S_ADC1_TVALID_I => a_valid,
            S_ADC1_TREADY_O => a_ready,
            S_ADC1_TLAST_I => '1',

            S_ADC1_TIME_I =>
                x"0123456789ABCDEF",

            S_ADC1_TIME_VALID_I => '1',

            S_ADC2_TDATA_I => x"00",
            S_ADC2_TVALID_I => '0',
            S_ADC2_TREADY_O => open,
            S_ADC2_TLAST_I => '0',

            S_ADC3_TDATA_I => x"00",
            S_ADC3_TVALID_I => '0',
            S_ADC3_TREADY_O => open,
            S_ADC3_TLAST_I => '0',

            S_ADC4_TDATA_I => x"00",
            S_ADC4_TVALID_I => '0',
            S_ADC4_TREADY_O => open,
            S_ADC4_TLAST_I => '0',

            S_HPU_TDATA_I => h_data,
            S_HPU_TVALID_I => h_valid,
            S_HPU_TREADY_O => h_ready,
            S_HPU_TLAST_I => h_last,

            S_HPU_TIME_I => h_time,
            S_HPU_TIME_VALID_I => h_time_valid,

            M_AXIS_TDATA_O => o_data,
            M_AXIS_TVALID_O => o_valid,
            M_AXIS_TREADY_I => o_ready,
            M_AXIS_TLAST_O => o_last,

            ACTIVE_SOURCE_O => open,
            PACKET_SENT_O => packet_sent,
            OVERFLOW_O => overflow
        );

    monitor : process(clk)
    begin
        if rising_edge(clk) then
            if rst = '1' then
                sent_count <= 0;
            elsif packet_sent = '1' then
                sent_count <= sent_count + 1;
            end if;
        end if;
    end process;

    stimulus : process

        procedure push_hpu(
            d : std_logic_vector(7 downto 0);
            l : std_logic
        ) is
        begin

            wait until falling_edge(clk);

            h_data <= d;
            h_last <= l;
            h_valid <= '1';

            for k in 1 to 100 loop
                wait until rising_edge(clk);
                exit when h_ready = '1';
            end loop;

            assert h_ready = '1'
                report "HPU INPUT TIMEOUT"
                severity failure;

            wait until falling_edge(clk);
            h_valid <= '0';

        end procedure;

        procedure check_byte(
            b : std_logic_vector(7 downto 0);
            l : std_logic
        ) is
        begin

            for k in 1 to 100 loop
                wait until falling_edge(clk);
                exit when o_valid = '1';
            end loop;

            assert o_valid = '1'
                report "TELEMETRY OUTPUT TIMEOUT"
                severity failure;

            for k in 1 to 3 loop

                assert o_data = b and
                       o_last = l and
                       o_valid = '1'
                    report "V4 BYTE OR TLAST MISMATCH"
                    severity failure;

                wait until falling_edge(clk);

            end loop;

            o_ready <= '1';

            wait until rising_edge(clk);

            assert o_data = b and
                   o_last = l and
                   o_valid = '1'
                report "V4 HANDSHAKE FAILURE"
                severity failure;

            wait until falling_edge(clk);

            o_ready <= '0';

        end procedure;

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        rst <= '0';

        push_hpu(x"40", '0');
        push_hpu(x"00", '0');
        push_hpu(x"00", '0');
        push_hpu(x"0B", '0');
        push_hpu(x"51", '1');

        -- Wait until HPU packet transmission begins.

        for k in 1 to 100 loop
            wait until falling_edge(clk);
            exit when o_valid = '1';
        end loop;

        assert o_valid = '1'
            report "HPU FRAME NOT SELECTED"
            severity failure;

        -- Queue an independent ADC packet.

        a_valid <= '1';

        wait until rising_edge(clk);

        assert a_ready = '1'
            report "ADC PACKET NOT ACCEPTED"
            severity failure;

        wait until falling_edge(clk);

        a_valid <= '0';

        -- Change current time and HPU timestamp inputs.
        -- The buffered HPU packet must retain its old time.

        h_time <= x"FFFFFFFFFFFFFFFF";
        global_time <= x"1111111111111111";

        for i in HPU_FRAME'low to HPU_FRAME'high-1 loop

            check_byte(HPU_FRAME(i), '0');

        end loop;

        report "HPU V4 HEADER AND ORIGINAL TIME: PASS";

        -- Stall the final output byte.
        -- Offer the next HPU packet simultaneously.

        h_data <= x"A1";
        h_last <= '0';
        h_valid <= '1';
        h_time_valid <= '0';

        for k in 1 to 20 loop

            wait until falling_edge(clk);

            assert o_valid = '1' and
                   o_data = x"51" and
                   o_last = '1'
                report "LAST BYTE UNSTABLE"
                severity failure;

            assert h_ready = '0'
                report "PACKET RELEASED BEFORE TLAST HANDSHAKE"
                severity failure;

            assert packet_sent = '0'
                report "PREMATURE PACKET SENT PULSE"
                severity failure;

        end loop;

        report "STALLED TLAST AND PACKET OWNERSHIP: PASS";

        o_ready <= '1';

        wait until rising_edge(clk);
        wait until falling_edge(clk);

        o_ready <= '0';

        assert packet_sent = '1'
            report "MISSING PACKET COMPLETION PULSE"
            severity failure;

        -- The next HPU response remains valid until
        -- the input buffer becomes available.

        for k in 1 to 100 loop

            wait until rising_edge(clk);

            exit when h_ready = '1';

        end loop;

        assert h_ready = '1'
            report "NEXT PACKET ACCEPTANCE TIMEOUT"
            severity failure;

        wait until falling_edge(clk);

        h_valid <= '0';

        global_time <= x"8000000100001234";

        push_hpu(x"5A", '1');

        global_time <= x"FFFFFFFFFFFFFFFF";

        -- Round-robin arbitration should serve ADC
        -- before returning to HPU.

        for i in ADC_FRAME'range loop

            if i = ADC_FRAME'high then
                check_byte(ADC_FRAME(i), '1');
            else
                check_byte(ADC_FRAME(i), '0');
            end if;

        end loop;

        report "ADC SOURCE TIMESTAMP: PASS";

        for i in RESPONSE_FRAME'range loop

            if i = RESPONSE_FRAME'high then
                check_byte(RESPONSE_FRAME(i), '1');
            else
                check_byte(RESPONSE_FRAME(i), '0');
            end if;

        end loop;

        report "REGISTER RESPONSE FALLBACK TIME: PASS";

        wait for 200 ns;

        assert sent_count = 3
            report "PACKET COUNT FAILURE"
            severity failure;

        assert o_valid = '0'
            report "DUPLICATE TELEMETRY PACKET"
            severity failure;

        assert overflow = '0'
            report "UNEXPECTED TELEMETRY OVERFLOW"
            severity failure;

        report "ALL THREE V4 PACKETS EXACTLY ONCE: PASS";
        report "TELEMETRY_MANAGER_V4_TEST_PASS";

        std.env.finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 30 us;

        assert false
            report "V4 TELEMETRY WATCHDOG TIMEOUT"
            severity failure;

        wait;

    end process;

end architecture;