library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

library neuserial_lib;

entity tb_hpu_axis_timestamp is
end entity;

architecture sim of tb_hpu_axis_timestamp is

    signal clk   : std_logic := '0';
    signal rst_n : std_logic := '0';
    signal en    : std_logic := '0';

    signal fifo_data : std_logic_vector(63 downto 0)
        := (others => '0');

    signal fifo_time : std_logic_vector(63 downto 0)
        := (others => '0');

    signal fifo_empty : std_logic := '1';
    signal fifo_read  : std_logic;

    signal data_o : std_logic_vector(31 downto 0);
    signal time_o : std_logic_vector(63 downto 0);

    signal event_valid : std_logic;
    signal valid      : std_logic;
    signal ready      : std_logic := '0';
    signal last       : std_logic;

    signal timeout_en : std_logic := '0';

    signal rx_reads : natural := 0;
    signal real_events : natural := 0;

begin

    clk <= not clk after 5 ns;

    dut : entity neuserial_lib.axistream
        port map (
            Clk                 => clk,
            nRst                => rst_n,
            DMA_test_mode_i     => '0',
            EnableAxistreamIf_i => en,
            OnlyEventsRx_i      => '1',
            OnlyEventsTx_i      => '1',
            DMA_is_running_o    => open,

            DmaLength_i         => x"0040",
            ResetStream_i       => '0',
            LatTlat_i           => timeout_en,
            TlastCnt_o          => open,
            TlastTO_i           => x"00000008",
            TlastTOwritten_i    => '0',
            TDataCnt_o          => open,

            FifoRxGlobalTime_i  => fifo_time,
            EventTime_o         => time_o,
            EventValid_o        => event_valid,

            FifoRxDat_i         => fifo_data,
            FifoRxRead_o        => fifo_read,
            FifoRxEmpty_i       => fifo_empty,
            FifoRxLastData_i    => '1',
            FifoRxResetBusy_i   => '0',

            FifoTxDat_o         => open,
            FifoTxWrite_o       => open,
            FifoTxLastData_o    => open,
            FifoTxFull_i        => '0',
            FifoTxResetBusy_i   => '0',

            S_AXIS_TREADY       => open,
            S_AXIS_TDATA        => (others => '0'),
            S_AXIS_TLAST        => '0',
            S_AXIS_TVALID       => '0',

            M_AXIS_TVALID       => valid,
            M_AXIS_TDATA        => data_o,
            M_AXIS_TLAST        => last,
            M_AXIS_TREADY       => ready
        );

    scoreboard : process(clk)
    begin
        if rising_edge(clk) then
            if rst_n = '0' then

                rx_reads <= 0;
                real_events <= 0;

            else

                if fifo_read = '1' then

                    assert fifo_empty = '0'
                        report "FIFO READ WHILE EMPTY"
                        severity failure;

                    assert valid = '1' and
                           ready = '1' and
                           event_valid = '1'
                        report "INVALID FIFO READ"
                        severity failure;

                    rx_reads <= rx_reads + 1;

                end if;

                if valid = '1' and ready = '1' and
                   event_valid = '1' then

                    assert fifo_read = '1'
                        report "EVENT WITHOUT FIFO READ"
                        severity failure;

                    real_events <= real_events + 1;

                end if;

            end if;
        end if;
    end process;

    stimulus : process

        procedure send_event(
            constant data_value :
                std_logic_vector(31 downto 0);

            constant time_value :
                std_logic_vector(63 downto 0)
        ) is
        begin

            wait until falling_edge(clk);

            ready <= '0';
            fifo_empty <= '0';
            fifo_data <= x"80123456" & data_value;
            fifo_time <= time_value;

            for k in 1 to 100 loop
                wait until falling_edge(clk);
                exit when valid = '1';
            end loop;

            assert valid = '1'
                report "EVENT VALID TIMEOUT"
                severity failure;

            -- Hold output under backpressure.

            for k in 1 to 15 loop

                wait until falling_edge(clk);

                assert valid = '1' and event_valid = '1'
                    report "EVENT VALID LOST DURING STALL"
                    severity failure;

                assert data_o = data_value
                    report "EVENT DATA MISMATCH"
                    severity failure;

                assert time_o = time_value
                    report "EVENT TIMESTAMP MISMATCH"
                    severity failure;

                assert fifo_read = '0'
                    report "PREMATURE FIFO READ"
                    severity failure;

            end loop;

            ready <= '1';

            wait until rising_edge(clk);

            assert fifo_read = '1' and
                   event_valid = '1' and
                   data_o = data_value and
                   time_o = time_value
                report "EVENT HANDSHAKE FAILURE"
                severity failure;

            wait until falling_edge(clk);

            fifo_empty <= '1';
            ready <= '0';

            report "EVENT AND 64-BIT SIDEBAND: PASS";

        end procedure;

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        rst_n <= '1';
        en <= '1';

        wait for 100 ns;

        send_event(
            x"00000B51",
            x"FEDCBA9876543210"
        );

        send_event(
            x"00000B52",
            x"0123456789ABCDEF"
        );

        assert rx_reads = 2 and real_events = 2
            report "EVENT DELIVERY COUNT FAILURE"
            severity failure;

        report "BACKPRESSURE AND EXACTLY ONCE: PASS";

        -- Force the legacy packet timeout.
        -- Dummy data must not be identified as an event.

        wait until falling_edge(clk);

        timeout_en <= '1';

        for k in 1 to 200 loop

            wait until falling_edge(clk);

            exit when valid = '1';

        end loop;

        assert valid = '1'
            report "DUMMY DATA TIMEOUT"
            severity failure;

        for k in 1 to 5 loop

            wait until falling_edge(clk);

            assert data_o = x"F0CACC1A" and
                   last = '1' and
                   event_valid = '0' and
                   fifo_read = '0'
                report "DUMMY DATA INCORRECTLY CLASSIFIED"
                severity failure;

        end loop;

        ready <= '1';

        wait until rising_edge(clk);

        assert valid = '1' and
               event_valid = '0' and
               fifo_read = '0'
            report "DUMMY HANDSHAKE FAILURE"
            severity failure;

        wait until falling_edge(clk);

        ready <= '0';

        assert rx_reads = 2 and real_events = 2
            report "DUMMY DATA COUNTED AS REAL EVENT"
            severity failure;

        report "DUMMY DATA FILTER QUALIFIER: PASS";
        report "HPU_AXIS_TIMESTAMP_TEST_PASS";

        std.env.finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 10 us;

        assert false
            report "AXI TIMESTAMP WATCHDOG TIMEOUT"
            severity failure;

        wait;

    end process;

end architecture;