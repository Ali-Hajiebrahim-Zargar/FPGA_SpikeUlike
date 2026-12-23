library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_snbl_rx_decoder is
end entity;

architecture sim of tb_snbl_rx_decoder is
    signal clk : std_logic := '0';
    signal rst : std_logic := '1';
    signal rails : std_logic_vector(3 downto 0) := "0000";
    signal en, valid, polarity, fault : std_logic;
    signal ready : std_logic := '0';
    signal addr : std_logic_vector(6 downto 0);
    signal t, ts, te : std_logic_vector(63 downto 0);
    signal code : std_logic_vector(1 downto 0);
begin
    clk <= not clk after 5 ns;
    timer : entity work.global_timestamp_64
        port map (CLK_I => clk, RST_I => rst, TIME_O => t);
    dut : entity work.snbl_rx_decoder
        port map (CLK_I => clk, RST_I => rst, TIME_I => t,
                  RAIL_I => rails, ENABLE_O => en,
                  EVENT_VALID_O => valid, EVENT_READY_I => ready,
                  EVENT_ADDRESS_O => addr, EVENT_POLARITY_O => polarity,
                  EVENT_START_O => ts, EVENT_END_O => te,
                  FAULT_O => fault, FAULT_CODE_O => code);

    watchdog : process
    begin
        wait for 2 ms;
        assert false report "SNBL watchdog timeout" severity failure;
        wait;
    end process;

    stimulus : process
        variable accepted, expected_start, expected_end : unsigned(63 downto 0);
        variable remaining : natural;
        variable first : boolean;
        procedure send_token(constant rail : std_logic_vector(3 downto 0);
                             variable stamp : out unsigned(63 downto 0)) is
        begin
            if en /= '1' then
                wait until en = '1';
            end if;
            wait for 3 ns;
            rails <= rail;
            wait until en = '0';
            wait for 1 ns;
            stamp := unsigned(t) - 1;
            wait for 17 ns;
            rails <= "0000";
        end procedure;
        procedure reset_endpoint is
        begin
            rails <= "0000";
            ready <= '0';
            rst <= '1';
            wait for 40 ns;
            rst <= '0';
            wait until en = '1';
            assert fault = '0' and valid = '0' severity failure;
        end procedure;
    begin
        reset_endpoint;
        -- Exhaust all positive 7-bit addresses and both terminators.
        for a in 1 to 127 loop
            for p in 0 to 1 loop
                remaining := a;
                first := true;
                while remaining > 1 loop
                    if remaining mod 2 = 0 then
                        send_token("0001", accepted);
                    else
                        send_token("0010", accepted);
                    end if;
                    if first then
                        expected_start := accepted;
                        first := false;
                    end if;
                    remaining := remaining / 2;
                    assert valid = '0' report "Premature event" severity failure;
                end loop;
                if p = 0 then
                    send_token("0100", accepted);
                else
                    send_token("1000", accepted);
                end if;
                expected_end := accepted;
                if first then
                    expected_start := accepted;
                end if;
                assert valid = '1' and unsigned(addr) = to_unsigned(a, 7)
                    report "Address decode failure" severity failure;
                assert (p = 0 and polarity = '0') or (p = 1 and polarity = '1')
                    report "Polarity failure" severity failure;
                assert unsigned(ts) = expected_start and unsigned(te) = expected_end
                    report "Timestamp failure" severity failure;
                -- Even after spacer, hold output stable until accepted.
                wait for 83 ns;
                assert en = '0' and valid = '1' and
                       unsigned(addr) = to_unsigned(a, 7) and
                       unsigned(ts) = expected_start and unsigned(te) = expected_end
                    report "Backpressure failure" severity failure;
                ready <= '1';
                wait until rising_edge(clk);
                wait for 1 ns;
                ready <= '0';
                assert valid = '0' and en = '1' and fault = '0'
                    report "Consume failure" severity failure;
            end loop;
        end loop;
        report "254 addresses/polarities, timestamps and backpressure: PASS";
        -- Multi-hot token must not be acknowledged.
        rails <= "0011";
        wait for 100 ns;
        assert fault = '1' and code = "01" and en = '1' and valid = '0'
            report "Multi-hot fault failure" severity failure;
        reset_endpoint;
        -- Seven explicit address bits cannot fit a 7-bit positive address.
        for i in 1 to 6 loop
            send_token("0001", accepted);
        end loop;
        wait until en = '1';
        rails <= "0001";
        wait for 100 ns;
        assert fault = '1' and code = "10" and en = '1' and valid = '0'
            report "Address overflow failure" severity failure;
        reset_endpoint;
        send_token("0100", accepted);
        assert valid = '1' and unsigned(addr) = 1 and ts = te
            report "Post-reset single-token event failure" severity failure;
        report "SNBL_RX_DECODER_TEST_PASS";
        std.env.stop;
        wait;
    end process;
end architecture;
