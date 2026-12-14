library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

library HPU_lib;

entity tb_paer_timestamp_stress is
end entity;

architecture sim of tb_paer_timestamp_stress is

    signal clk       : std_logic := '0';
    signal rst_n     : std_logic := '0';

    signal req       : std_logic := '0';
    signal ack       : std_logic;

    signal addr      : std_logic_vector(15 downto 0)
                       := (others => '0');

    signal gtime     : std_logic_vector(63 downto 0);

    signal out_data  : std_logic_vector(31 downto 0);
    signal out_time  : std_logic_vector(63 downto 0);

    signal valid     : std_logic;
    signal ready     : std_logic := '0';
    signal full      : std_logic;
    signal sample    : std_logic;

    type time_array is array (0 to 7) of
        std_logic_vector(63 downto 0);

    signal saved_time : time_array :=
        (others => (others => '0'));

    signal wr_count : natural := 0;
    signal rd_count : natural := 0;

begin

    clk <= not clk after 5 ns;

    timer : entity work.global_timestamp_64
        port map (
            CLK_I  => clk,
            RST_I  => not rst_n,
            TIME_O => gtime
        );

    dut : entity HPU_lib.SimplePAERInputRRv2
        generic map (
            paer_width       => 16,
            internal_width   => 32,
            input_fifo_depth => 4
        )
        port map (
            ClkxCI           => clk,
            RstxRBI          => rst_n,
            EnableIp         => '1',
            FlushFifo        => '0',
            IgnoreFifoFull_i => '0',
            aux_channel      => '0',

            AerReqxAI        => req,
            AerAckxSO        => ack,
            AerDataxADI      => addr,

            AerHighBitsxDI   => x"ABCD",

            CfgAckSetDelay_i => x"0A",
            CfgSampleDelay_i => x"02",
            CfgAckRelDelay_i => x"14",

            GlobalTime_i     => gtime,
            OutTime_o        => out_time,

            OutDataxDO       => out_data,
            OutSrcRdyxSO     => valid,
            OutDstRdyxSI     => ready,

            FifoFullxSO      => full,
            dbg_dataOk       => sample
        );

    scoreboard : process(clk)
    begin

        if rising_edge(clk) then

            if rst_n = '0' then

                wr_count <= 0;
                rd_count <= 0;

            else

                if sample = '1' then

                    assert full = '0'
                        report "WRITE WHILE FIFO FULL"
                        severity failure;

                    assert wr_count < 8
                        report "DUPLICATE EVENT DETECTED"
                        severity failure;

                    if wr_count < 8 then

                        assert unsigned(addr) =
                            to_unsigned(wr_count+1, 16)
                            report "UNEXPECTED INPUT EVENT"
                            severity failure;

                        saved_time(wr_count) <= gtime;

                        report "CAPTURE EVENT " &
                            integer'image(wr_count+1);

                        wr_count <= wr_count + 1;

                    end if;

                end if;

                if valid = '1' and ready = '1' then

                    assert rd_count < wr_count
                        report "UNEXPECTED OUTPUT EVENT"
                        severity failure;

                    assert rd_count < 8
                        report "EXCESS OUTPUT EVENT"
                        severity failure;

                    if rd_count < 8 then

                        assert out_data =
                            (x"ABCD" &
                            std_logic_vector(
                                to_unsigned(rd_count+1,16)
                            ))
                            report "EVENT DATA OR ORDER FAILURE"
                            severity failure;

                        assert out_time = saved_time(rd_count)
                            report "TIMESTAMP ASSOCIATION FAILURE"
                            severity failure;

                        report "OUTPUT EVENT " &
                            integer'image(rd_count+1) &
                            " TIMESTAMP: PASS";

                        rd_count <= rd_count + 1;

                    end if;

                end if;

            end if;

        end if;

    end process;

    stimulus : process

        variable held_time : std_logic_vector(63 downto 0);
        variable held_data : std_logic_vector(31 downto 0);

        procedure send_event(n : positive) is
        begin

            wait until falling_edge(clk);

            addr <= std_logic_vector(to_unsigned(n,16));
            req  <= '1';

            wait until ack = '1' for 1 us;

            assert ack = '1'
                report "ACK ASSERTION TIMEOUT"
                severity failure;

            wait until falling_edge(clk);
            req <= '0';

            wait until ack = '0' for 1 us;

            assert ack = '0'
                report "ACK RELEASE TIMEOUT"
                severity failure;

            for k in 1 to 4 loop
                wait until rising_edge(clk);
            end loop;

        end procedure;

    begin

        wait for 50 ns;
        wait until falling_edge(clk);

        rst_n <= '1';

        wait for 50 ns;

        -- Fill all four FIFO positions.

        for n in 1 to 4 loop
            send_event(n);
        end loop;

        assert wr_count = 4
            report "INCORRECT INITIAL WRITE COUNT"
            severity failure;

        assert full = '1'
            report "FIFO SHOULD BE FULL"
            severity failure;

        assert rd_count = 0
            report "UNEXPECTED FIFO READ"
            severity failure;

        report "FIFO FULL WITH FOUR EVENTS: PASS";

        held_time := out_time;
        held_data := out_data;

        -- Submit event five while FIFO is full.

        wait until falling_edge(clk);

        addr <= x"0005";
        req  <= '1';

        -- Keep FIFO blocked for 500 ns.

        for k in 1 to 50 loop

            wait until falling_edge(clk);

            assert ack = '0'
                report "PREMATURE ACK WHILE FIFO FULL"
                severity failure;

            assert sample = '0'
                report "WRITE ATTEMPT WHILE FIFO FULL"
                severity failure;

            assert wr_count = 4
                report "EVENT ACCEPTED WHILE FIFO FULL"
                severity failure;

            assert full = '1'
                report "FIFO FULL FLAG LOST"
                severity failure;

            assert valid = '1'
                report "FIFO VALID LOST"
                severity failure;

            assert out_time = held_time
                report "TIMESTAMP CORRUPTION"
                severity failure;

            assert out_data = held_data
                report "EVENT DATA CORRUPTION"
                severity failure;

        end loop;

        report "FIFTH EVENT BLOCKED: PASS";
        report "NO PREMATURE ACK: PASS";
        report "FULL FIFO DATA STABILITY: PASS";

        -- Release backpressure.

        ready <= '1';

        wait until ack = '1' for 1 us;

        assert ack = '1'
            report "FIFTH EVENT ACK TIMEOUT"
            severity failure;

        wait until falling_edge(clk);

        assert wr_count = 5
            report "FIFTH EVENT NOT CAPTURED EXACTLY ONCE"
            severity failure;

        req <= '0';

        wait until ack = '0' for 1 us;

        assert ack = '0'
            report "FIFTH EVENT ACK RELEASE TIMEOUT"
            severity failure;

        wait for 500 ns;

        assert rd_count = 5
            report "FIFTH EVENT DELIVERY FAILURE"
            severity failure;

        assert valid = '0'
            report "FIFO SHOULD BE EMPTY"
            severity failure;

        report "FIFTH EVENT RECOVERY: PASS";

        -- Additional consecutive transactions.

        for n in 6 to 8 loop
            send_event(n);
        end loop;

        wait for 500 ns;

        assert wr_count = 8
            report "FINAL WRITE COUNT FAILURE"
            severity failure;

        assert rd_count = 8
            report "FINAL READ COUNT FAILURE"
            severity failure;

        assert valid = '0'
            report "FIFO NOT EMPTY AT END"
            severity failure;

        assert full = '0'
            report "FIFO FULL FLAG NOT CLEARED"
            severity failure;

        report "CONSECUTIVE TRANSACTIONS: PASS";
        report "ALL EIGHT EVENTS EXACTLY ONCE: PASS";
        report "PAER_TIMESTAMP_STRESS_TEST_PASS";

        std.env.finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 20 us;

        assert false
            report "SIMULATION WATCHDOG TIMEOUT"
            severity failure;

        wait;

    end process;

end architecture;