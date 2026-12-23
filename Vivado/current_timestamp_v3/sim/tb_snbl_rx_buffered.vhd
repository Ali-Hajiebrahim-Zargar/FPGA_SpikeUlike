library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_snbl_rx_buffered is end entity;
architecture sim of tb_snbl_rx_buffered is
    signal clk : std_logic := '0';
    signal rst : std_logic := '1';
    signal rails : std_logic_vector(3 downto 0) := "0000";
    signal en, valid, full, fault : std_logic;
    signal ready : std_logic := '0';
    signal code : std_logic_vector(1 downto 0);
    signal level : std_logic_vector(15 downto 0);
    signal time64 : std_logic_vector(63 downto 0);
    signal data : std_logic_vector(135 downto 0);
    type events_t is array (1 to 25) of std_logic_vector(135 downto 0);
    signal expected : events_t;
    signal expected_count : natural range 0 to 25 := 0;
    signal received : natural range 0 to 25 := 0;
begin
    clk <= not clk after 5 ns;
    timer : entity work.global_timestamp_64
        port map (CLK_I=>clk, RST_I=>rst, TIME_O=>time64);
    dut : entity work.snbl_rx_buffered
        generic map (G_FIFO_DEPTH=>4)
        port map (CLK_I=>clk, RST_I=>rst, TIME_I=>time64, RAIL_I=>rails,
                  ENABLE_O=>en, EVENT_DATA_O=>data, EVENT_VALID_O=>valid,
                  EVENT_READY_I=>ready, FIFO_LEVEL_O=>level,
                  FIFO_FULL_O=>full, FAULT_O=>fault, FAULT_CODE_O=>code);
    watchdog : process
    begin
        wait for 1 ms;
        assert false report "SNBL buffered watchdog" severity failure;
        wait;
    end process;
    monitor : process(clk)
        variable held : std_logic_vector(135 downto 0);
        variable stalled : boolean := false;
    begin
        if rising_edge(clk) then
            if rst = '1' then
                received <= 0;
                stalled := false;
            else
                assert fault = '0' severity failure;
                assert unsigned(level) <= 4 severity failure;
                if stalled then
                    assert valid = '1' and data = held
                        report "FIFO output changed during stall" severity failure;
                end if;
                if valid = '1' and ready = '1' then
                    assert received < expected_count
                        report "Unexpected event" severity failure;
                    assert data = expected(received+1)
                        report "FIFO order/data/timestamp mismatch" severity failure;
                    received <= received + 1;
                end if;
                stalled := valid = '1' and ready = '0';
                held := data;
            end if;
        end if;
    end process;
    stimulus : process
        variable n : natural := 0;
        procedure token(constant rail : std_logic_vector(3 downto 0);
                        variable stamp : out std_logic_vector(63 downto 0)) is
        begin
            if en /= '1' then wait until en = '1'; end if;
            wait for 3 ns;
            rails <= rail;
            wait until en = '0';
            wait for 1 ns;
            stamp := std_logic_vector(unsigned(time64)-1);
            wait for 17 ns;
            rails <= "0000";
        end procedure;
        procedure event_send(constant a : positive; constant p : std_logic) is
            variable rem_a : natural := a;
            variable s, e, stamp : std_logic_vector(63 downto 0);
            variable first : boolean := true;
        begin
            while rem_a > 1 loop
                if rem_a mod 2 = 0 then token("0001",stamp);
                else token("0010",stamp); end if;
                if first then s := stamp; first := false; end if;
                rem_a := rem_a/2;
            end loop;
            if p = '0' then token("0100",e); else token("1000",e); end if;
            if first then s := e; end if;
            n := n+1;
            expected(n) <= s & e & p & std_logic_vector(to_unsigned(a,7));
            expected_count <= n;
        end procedure;
    begin
        wait for 40 ns;
        rst <= '0';
        -- Four queued records plus decoder pending record; no consumer.
        for i in 1 to 5 loop
            if i mod 2 = 0 then event_send(i,'0');
            else event_send(i,'1'); end if;
        end loop;
        wait for 200 ns;
        assert full = '1' and unsigned(level) = 4 and en = '0' and
               valid = '1' and received = 0
            report "Full FIFO did not backpressure receiver" severity failure;
        report "FIFO full, pending event and stall: PASS";
        -- Resume with concurrent producer and consumer, repeated wrap.
        ready <= '1';
        for i in 6 to 25 loop
            if i mod 2 = 0 then event_send(i+41,'0');
            else event_send(i+41,'1'); end if;
        end loop;
        if received /= 25 then wait until received = 25; end if;
        wait for 100 ns;
        assert unsigned(level) = 0 and valid = '0' and full = '0' and en = '1'
            report "FIFO failed to drain" severity failure;
        report "25 ordered records with exact dual timestamps: PASS";
        -- Reset with queued data; no stale valid afterwards.
        ready <= '0';
        n := 0;
        rst <= '1';
        wait for 40 ns;
        expected_count <= 0;
        rst <= '0';
        event_send(67,'1');
        wait for 100 ns;
        assert unsigned(level) = 1 and valid = '1' severity failure;
        rst <= '1';
        wait for 40 ns;
        expected_count <= 0;
        rst <= '0';
        wait for 100 ns;
        assert unsigned(level) = 0 and valid = '0' and en = '1'
            report "FIFO reset failed" severity failure;
        report "SNBL_RX_BUFFERED_TEST_PASS";
        std.env.stop;
        wait;
    end process;
end architecture;
