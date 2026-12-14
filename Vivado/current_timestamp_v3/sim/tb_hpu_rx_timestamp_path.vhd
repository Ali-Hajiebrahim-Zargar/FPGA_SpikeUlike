library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

library HPU_lib;
use HPU_lib.aer_pkg.all;
library datapath_lib;

entity tb_hpu_rx_timestamp_path is
end entity;

architecture sim of tb_hpu_rx_timestamp_path is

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

    signal rx_data  : std_logic_vector(31 downto 0);
    signal rx_time  : std_logic_vector(63 downto 0);
    signal rx_valid : std_logic;
    signal rx_ready : std_logic;

    signal rx_src : t_PaerSrc_array(2 downto 0);
    signal rx_dst : t_PaerDst_array(2 downto 0);


begin

    clk <= not clk after 5 ns;

    timer : entity work.global_timestamp_64
        port map (
            CLK_I  => clk,
            RST_I  => not rst_n,
            TIME_O => gtime
        );

    dut : entity datapath_lib.hpu_rx_datapath
        generic map (
            C_FAMILY          => "zynquplus",
            C_OUTPUT_DSIZE    => 32,
            C_PAER_DSIZE      => 9,
            C_HAS_PAER        => true,
            C_HAS_HSSAER      => false,
            C_HAS_GTP         => false,
            C_HAS_SPNNLNK     => false
        )
        port map (
            nRst => rst_n,
            Clk_i => clk,
            En1Sec_i => '0',
            Clk_hs_p => '0',
            Clk_hs_n => '0',
            Clk_ls_p => '0',
            Clk_ls_n => '0',
            Aux_Channel_i => '1',
            PaerFlushFifos_i => '0',
            RxGtpAlignRequest_o => open,
            PaerFifoFull_o => full,
            RxSaerStat_o => open,
            RxGtpStat_o => open,
            RxSpnnlnkStat_o => open,
            RxGtpDataRate_o => open,
            RxGtpAlignRate_o => open,
            RxGtpMsgRate_o => open,
            RxGtpIdleRate_o => open,
            RxGtpEventRate_o => open,
            RxGtpMessageRate_o => open,
            EnablePAER_i => '1',
            EnableHSSAER_i => '0',
            EnableGTP_i => '0',
            EnableSPNNLNK_i => '0',
            RxPaerHighBits_i => (others => '0'),
            PaerReqActLevel_i => '1',
            PaerAckActLevel_i => '1',
            PaerIgnoreFifoFull_i => '0',
            PaerAckSetDelay_i => x"0A",
            PaerSampleDelay_i => x"02",
            PaerAckRelDelay_i => x"14",
            RxSaerHighBits0_i => (others => '0'),
            RxSaerHighBits1_i => (others => '0'),
            RxSaerHighBits2_i => (others => '0'),
            RxSaerHighBits3_i => (others => '0'),
            HSSaerChanEn_i => (others => '0'),
            RxGtpHighBits_i => (others => '0'),
            SpnnStartKey_i => (others => '0'),
            SpnnStopKey_i => (others => '0'),
            SpnncmdStart_o => open,
            SpnncmdStop_o => open,
            SpnnRxMask_i => (others => '0'),
            SpnnKeysEnable_i => '0',
            SpnnParityErr_o => open,
            SpnnRxErr_o => open,
            PAER_Addr_i => addr(8 downto 0),
            PAER_Req_i => req,
            PAER_Ack_o => ack,
            HSSAER_Rx_i => (others => '0'),
            GTP_RxUsrClk2_i => '0',
            GTP_SoftResetRx_o => open,
            GTP_DataValid_o => open,
            GTP_Rxuserrdy_o => open,
            GTP_Rxdata_i => (others => '0'),
            GTP_Rxchariscomma_i => (others => '0'),
            GTP_Rxcharisk_i => (others => '0'),
            GTP_Rxdisperr_i => (others => '0'),
            GTP_Rxnotintable_i => (others => '0'),
            GTP_Rxbyteisaligned_i => '0',
            GTP_Rxbyterealign_i => '0',
            GTP_PllLock_i => '0',
            GTP_PllRefclklost_i => '0',
            GTH_gtwiz_userclk_rx_usrclk2_i => (others => '0'),
            GTH_gtwiz_reset_all_o => open,
            GTH_gtwiz_userdata_rx_i => (others => '0'),
            GTH_Rxctrl2_i => (others => '0'),
            GTH_Rxctrl0_i => (others => '0'),
            GTH_Rxctrl1_i => (others => '0'),
            GTH_Rxctrl3_i => (others => '0'),
            GTH_Rxbyteisaligned_i => (others => '0'),
            GTH_Rxbyterealign_i => (others => '0'),
            GTH_Qpll_lock_i => (others => '0'),
            GTH_Qpll_refclklost_i => (others => '0'),
            SPNN_Data_i => (others => '0'),
            SPNN_Ack_o => open,
            GlobalTime_i => gtime,
            RxTime_o => rx_time,
            RxData_o => rx_data,
            RxDataSrcRdy_o => rx_valid,
            RxDataDstRdy_i => rx_ready,
            RxGtpMsg_o => open,
            RxGtpMsgSrcRdy_o => open,
            RxGtpMsgDstRdy_i => '0',
            dbg_PaerDataOk => sample,
            DBG_src_rdy => open,
            DBG_dst_rdy => open,
            DBG_err => open,
            DBG_run => open,
            DBG_RX => open,
            DBG_FIFO_0 => open,
            DBG_FIFO_1 => open,
            DBG_FIFO_2 => open,
            DBG_FIFO_3 => open,
            DBG_FIFO_4 => open
        );

    -- Reproduce the final neuserial_core channel mapping.
    -- The actual array is descending: 2 downto 0.

    rx_src(2).idx <= rx_data;
    rx_src(2).vld <= rx_valid;

    rx_src(1).idx <= (others => '0');
    rx_src(1).vld <= '0';

    rx_src(0).idx <= (others => '0');
    rx_src(0).vld <= '0';

    rx_ready <= rx_dst(2).rdy;

    final_arbiter : entity datapath_lib.neuserial_PAER_arbiter
        generic map (
            C_NUM_CHAN    => 3,
            C_ODATA_WIDTH => 32
        )
        port map (
            Clk               => clk,
            nRst              => rst_n,
            SplittedPaerSrc_i => rx_src,
            SplittedPaerDst_o => rx_dst,
            PaerTimes_i       =>
                x"00000000000000000000000000000000" &
                rx_time,
            PaerTime_o        => out_time,
            PaerData_o        => out_data,
            PaerSrcRdy_o      => valid,
            PaerDstRdy_i      => ready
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
                            to_unsigned(16#150# + wr_count+1, 16)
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
                            std_logic_vector(to_unsigned(16#B50# + rd_count+1,32))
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

            addr <= std_logic_vector(to_unsigned(16#150# + n,16));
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

        addr <= x"0155";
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
        report "HPU_RX_TIMESTAMP_PATH_TEST_PASS";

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