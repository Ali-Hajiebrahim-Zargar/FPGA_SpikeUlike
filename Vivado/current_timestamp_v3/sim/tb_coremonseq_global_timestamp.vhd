library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

library HPU_lib;
use HPU_lib.HPUComponents_pkg.all;

library neuelab_lib;

entity tb_coremonseq_global_timestamp is
end entity;

architecture sim of tb_coremonseq_global_timestamp is

    signal clk   : std_logic := '0';
    signal rst_n : std_logic := '0';
    signal flush_rx : std_logic := '0';

    signal mon_addr : std_logic_vector(31 downto 0)
                    := (others => '0');

    signal mon_time : std_logic_vector(63 downto 0)
                    := (others => '0');

    signal mon_valid : std_logic := '0';
    signal mon_ready : std_logic;

    signal rx_data : std_logic_vector(63 downto 0);
    signal rx_time : std_logic_vector(63 downto 0);

    signal rx_read : std_logic := '0';

    signal rx_empty : std_logic;
    signal rx_full  : std_logic;
    signal rx_busy  : std_logic;

    signal rx_count : std_logic_vector(10 downto 0);

    signal test_pass : std_logic := '0';

    function event_word(n : natural)
        return std_logic_vector is
    begin

        return std_logic_vector(
            to_unsigned(16#B50# + n,32)
        );

    end function;

    function time_word(n : natural)
        return std_logic_vector is
    begin

        -- Deliberately non-monotonic timestamps.
        -- The FIFO must preserve the input record order.

        return x"FEDCBA98" &
            std_logic_vector(
                to_unsigned(10000-n*13,32)
            );

    end function;

begin

    clk <= not clk after 5 ns;

    dut : entity neuelab_lib.CoreMonSeq

        generic map (
            C_FAMILY     => "zynquplus",
            C_PAER_DSIZE => 9
        )

        port map (
            CoreClk_i         => clk,
            AxisClk_i         => clk,

            Reset_n_CoreClk_i => rst_n,
            Reset_n_AxisClk_i => rst_n,

            FlushRXFifos_i    => flush_rx,
            FlushTXFifos_i    => '0',

            DmaLength_i       => x"0010",
            OnlyEventsRx_i    => '1',
            OnlyEventsTx_i    => '1',

            Timing_i          => (others => '0'),

            MonInGlobalTime_i => mon_time,
            MonInAddr_i       => mon_addr,
            MonInSrcRdy_i     => mon_valid,
            MonInDstRdy_o     => mon_ready,

            SeqOutAddr_o      => open,
            SeqOutSrcRdy_o    => open,
            SeqOutDstRdy_i    => '0',

            CleanTimer_i      => '0',
            WrapDetected_o    => open,
            FullTimestamp_i   => '0',

            TxTSMode_i          => "00",
            TxTSTimeoutSel_i    => "0000",
            TxTSTimeoutCounts_o => open,
            TxTSRetrigCmd_i     => '0',
            TxTSRearmCmd_i      => '0',
            TxTSRetrigStatus_o  => open,
            TxTSMaskSel_i       => "00",

            FifoRxGlobalTime_o => rx_time,
            FifoRxDat_o        => rx_data,
            FifoRxRead_i       => rx_read,

            FifoRxEmpty_o       => rx_empty,
            FifoRxAlmostEmpty_o => open,
            FifoRxLastData_o    => open,
            FifoRxFull_o        => rx_full,
            FifoRxNumData_o     => rx_count,
            FifoRxResetBusy_o   => rx_busy,

            FifoTxDat_i        => (others => '0'),
            FifoTxWrite_i      => '0',
            FifoTxLastData_i   => '0',

            FifoTxFull_o       => open,
            FifoTxAlmostFull_o => open,
            FifoTxEmpty_o      => open,
            FifoTxResetBusy_o  => open
        );

    stimulus : process

        variable held_data :
            std_logic_vector(63 downto 0);

        variable held_time :
            std_logic_vector(63 downto 0);

        procedure send_event(n : natural) is
        begin

            wait until falling_edge(clk);

            mon_addr <= event_word(n);
            mon_time <= time_word(n);
            mon_valid <= '1';

            for k in 1 to 200 loop

                wait until rising_edge(clk);

                exit when mon_ready = '1';

            end loop;

            assert mon_ready = '1'
                report "MONITOR ACCEPTANCE TIMEOUT"
                severity failure;

            wait until falling_edge(clk);

            mon_valid <= '0';

        end procedure;

        procedure read_event(n : natural) is
        begin

            wait until falling_edge(clk);

            assert rx_empty = '0'
                report "UNEXPECTED EMPTY FIFO"
                severity failure;

            assert rx_busy = '0'
                report "FIFO RESET BUSY DURING READ"
                severity failure;

            assert rx_data(31 downto 0) = event_word(n)
                report "EVENT DATA OR ORDER MISMATCH"
                severity failure;

            assert rx_time = time_word(n)
                report "GLOBAL TIMESTAMP MISMATCH"
                severity failure;

            assert rx_data(63 downto 56) = x"80"
                report "LEGACY TIMESTAMP HEADER MISMATCH"
                severity failure;

            assert not is_x(rx_data)
                report "UNKNOWN NATIVE DATA"
                severity failure;

            report "EVENT " & integer'image(n) &
                   " GLOBAL TIMESTAMP: PASS";

            rx_read <= '1';

            wait until rising_edge(clk);
            wait until falling_edge(clk);

            rx_read <= '0';

        end procedure;

    begin

        wait for 200 ns;
        wait until falling_edge(clk);

        rst_n <= '1';

        wait for 1 us;

        assert rx_busy = '0' and
               rx_full = '0' and
               rx_empty = '1' and
               mon_ready = '1'
            report "COREMONSEQ INITIAL RESET FAILURE"
            severity failure;

        report "COREMONSEQ INITIAL RESET: PASS";

        -- Queue sixteen events without reading.

        for n in 1 to 16 loop

            send_event(n);

        end loop;

        -- Change monitor inputs after capture.
        -- Stored records must remain unaffected.

        mon_addr <= x"FFFFFFFF";
        mon_time <= x"FFFFFFFFFFFFFFFF";

        wait for 300 ns;

        assert rx_empty = '0'
            report "RX FIFO DID NOT RECEIVE EVENTS"
            severity failure;

        assert unsigned(rx_count) = 16
            report "RX FIFO RECORD COUNT MISMATCH"
            severity failure;

        held_data := rx_data;
        held_time := rx_time;

        for k in 1 to 50 loop

            wait until falling_edge(clk);

            assert rx_empty = '0'
                report "VALID RECORD LOST DURING STALL"
                severity failure;

            assert rx_data = held_data
                report "LEGACY RECORD CHANGED DURING STALL"
                severity failure;

            assert rx_time = held_time
                report "GLOBAL TIME CHANGED DURING STALL"
                severity failure;

        end loop;

        report "COREMONSEQ BACKPRESSURE: PASS";

        -- Verify all stored records.

        for n in 1 to 16 loop

            read_event(n);

        end loop;

        wait for 300 ns;

        assert rx_empty = '1'
            report "FIFO NOT EMPTY AFTER DELIVERY"
            severity failure;

        assert unsigned(rx_count) = 0
            report "READ COUNT NOT ZERO AFTER DELIVERY"
            severity failure;

        report "ALL 16 EVENTS EXACTLY ONCE: PASS";
        report "LEGACY TIMESTAMP HEADER: PASS";
        report "GLOBAL TIMESTAMP ASSOCIATION: PASS";

        -- Test the existing RX flush mechanism.

        send_event(21);
        send_event(22);

        wait for 300 ns;

        assert rx_empty = '0'
            report "FLUSH TEST PRECONDITION FAILURE"
            severity failure;

        wait until falling_edge(clk);

        flush_rx <= '1';

        wait until falling_edge(clk);

        flush_rx <= '0';

        wait for 1 us;

        assert rx_busy = '0' and
               rx_empty = '1' and
               rx_full = '0'
            report "COREMONSEQ RX FLUSH FAILURE"
            severity failure;

        assert unsigned(rx_count) = 0
            report "RX COUNT NOT CLEARED BY FLUSH"
            severity failure;

        report "COREMONSEQ RX FLUSH: PASS";

        -- Confirm recovery after flush.

        send_event(23);

        wait for 300 ns;

        read_event(23);

        wait for 300 ns;

        assert rx_empty = '1'
            report "POST-FLUSH DRAIN FAILURE"
            severity failure;

        report "POST-FLUSH RECOVERY: PASS";

        test_pass <= '1';

        report "COREMONSEQ_GLOBAL_TIMESTAMP_TEST_PASS";

        wait;

    end process;

    watchdog : process
    begin

        wait for 15 us;

        assert test_pass = '1'
            report "COREMONSEQ WATCHDOG TIMEOUT"
            severity failure;

        wait;

    end process;

end architecture;