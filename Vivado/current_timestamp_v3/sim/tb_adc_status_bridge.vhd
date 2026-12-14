library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_adc_status_bridge is
end entity;

architecture sim of tb_adc_status_bridge is

    type bytes_t is array(natural range <>)
        of std_logic_vector(7 downto 0);

    type words_t is array(natural range <>)
        of std_logic_vector(31 downto 0);

    constant EXPECTED : words_t(0 to 11) := (
        x"80020001",
        x"000003E8",
        x"80000001",

        x"40010002",
        x"000007D0",
        x"00000022",

        x"20030100",
        x"00000BB8",
        x"FFFFFFFF",

        x"10000400",
        x"00000FA0",
        x"12345678"
    );

    signal clk : std_logic := '0';
    signal rst_n : std_logic := '0';

    signal cmd_data : std_logic_vector(7 downto 0)
        := (others => '0');

    signal cmd_valid : std_logic := '0';
    signal cmd_last : std_logic := '0';
    signal cmd_ready : std_logic;

    signal rsp_data : std_logic_vector(7 downto 0);
    signal rsp_keep : std_logic_vector(0 downto 0);
    signal rsp_valid : std_logic;
    signal rsp_last : std_logic;
    signal rsp_ready : std_logic := '0';

    signal adc1_period : std_logic_vector(31 downto 0)
        := x"000003E8";

    signal araddr : std_logic_vector(7 downto 0);
    signal arvalid : std_logic;
    signal arready : std_logic;

    signal rvalid : std_logic := '0';
    signal rready : std_logic;

    signal awvalid : std_logic;
    signal wvalid : std_logic;

    signal native_reads : natural := 0;
    signal responses : natural := 0;

begin

    clk <= not clk after 5 ns;

    arready <= not rvalid;

    dut : entity work.axis_hpu_control_bridge

        generic map (
            G_AXI_ADDR_WIDTH => 8,
            G_AXI_TIMEOUT_CYCLES => 1000
        )

        port map (
            ACLK => clk,
            ARESETN => rst_n,

            DBG_DIG_BUF_I => (others => '0'),

            DAC1_ACTIVE_I => x"01",
            DAC2_ACTIVE_I => x"02",
            DAC3_ACTIVE_I => x"04",
            DAC4_ACTIVE_I => x"08",

            PROGRAM_STATUS_I => x"11223344",
            PROGRAM_COUNT_I => x"55667788",

            ADC1_MASK_I => x"80",
            ADC1_BUSY_I => '1',
            ADC1_ERROR_I => '0',
            ADC1_LEVEL_I => x"0001",
            ADC1_PERIOD_I => adc1_period,
            ADC1_DROPPED_I => x"80000001",

            ADC2_MASK_I => x"40",
            ADC2_BUSY_I => '0',
            ADC2_ERROR_I => '1',
            ADC2_LEVEL_I => x"0002",
            ADC2_PERIOD_I => x"000007D0",
            ADC2_DROPPED_I => x"00000022",

            ADC3_MASK_I => x"20",
            ADC3_BUSY_I => '1',
            ADC3_ERROR_I => '1',
            ADC3_LEVEL_I => x"0100",
            ADC3_PERIOD_I => x"00000BB8",
            ADC3_DROPPED_I => x"FFFFFFFF",

            ADC4_MASK_I => x"10",
            ADC4_BUSY_I => '0',
            ADC4_ERROR_I => '0',
            ADC4_LEVEL_I => x"0400",
            ADC4_PERIOD_I => x"00000FA0",
            ADC4_DROPPED_I => x"12345678",

            S_AXIS_TDATA => cmd_data,
            S_AXIS_TKEEP => "1",
            S_AXIS_TVALID => cmd_valid,
            S_AXIS_TREADY => cmd_ready,
            S_AXIS_TLAST => cmd_last,

            M_AXIS_TDATA => rsp_data,
            M_AXIS_TKEEP => rsp_keep,
            M_AXIS_TVALID => rsp_valid,
            M_AXIS_TREADY => rsp_ready,
            M_AXIS_TLAST => rsp_last,

            M_AXI_AWADDR => open,
            M_AXI_AWPROT => open,
            M_AXI_AWVALID => awvalid,
            M_AXI_AWREADY => '0',

            M_AXI_WDATA => open,
            M_AXI_WSTRB => open,
            M_AXI_WVALID => wvalid,
            M_AXI_WREADY => '0',

            M_AXI_BRESP => "00",
            M_AXI_BVALID => '0',
            M_AXI_BREADY => open,

            M_AXI_ARADDR => araddr,
            M_AXI_ARPROT => open,
            M_AXI_ARVALID => arvalid,
            M_AXI_ARREADY => arready,

            M_AXI_RDATA => x"CAFEBABE",
            M_AXI_RRESP => "00",
            M_AXI_RVALID => rvalid,
            M_AXI_RREADY => rready,

            BUSY => open,
            COMMAND_DONE => open,
            PROTOCOL_ERROR => open
        );

    native_axi_model : process(clk)
    begin

        if rising_edge(clk) then

            if rst_n = '0' then

                rvalid <= '0';
                native_reads <= 0;
                responses <= 0;

            else

                assert awvalid = '0' and wvalid = '0'
                    report "Unexpected native AXI write"
                    severity failure;

                if arvalid = '1' and arready = '1' then

                    assert araddr = x"04"
                        report "Status command leaked to native AXI"
                        severity failure;

                    native_reads <= native_reads+1;
                    rvalid <= '1';

                elsif rvalid = '1' and rready = '1' then

                    rvalid <= '0';

                end if;

                if rsp_valid = '1' and
                   rsp_ready = '1' and
                   rsp_last = '1' then

                    responses <= responses+1;

                end if;

            end if;

        end if;

    end process;

    stimulus : process

        procedure send_byte(
            b : std_logic_vector(7 downto 0);
            l : std_logic
        ) is
        begin

            wait until falling_edge(clk);

            cmd_data <= b;
            cmd_valid <= '1';
            cmd_last <= l;

            for k in 1 to 100 loop
                wait until rising_edge(clk);
                exit when cmd_ready = '1';
            end loop;

            assert cmd_ready = '1'
                report "Command input timeout"
                severity failure;

            wait until falling_edge(clk);

            cmd_valid <= '0';
            cmd_last <= '0';

        end procedure;

        procedure check_frame(
            expected_bytes : bytes_t
        ) is
        begin

            for i in expected_bytes'range loop

                for k in 1 to 100 loop

                    wait until falling_edge(clk);
                    exit when rsp_valid = '1';

                end loop;

                assert rsp_valid = '1'
                    report "Response timeout"
                    severity failure;

                -- Verify every response byte remains
                -- stable during downstream backpressure.

                for k in 1 to 3 loop

                    assert rsp_valid = '1' and
                           rsp_data = expected_bytes(i) and
                           rsp_keep = "1" and
                           ((rsp_last = '1') =
                            (i = expected_bytes'high))

                        report "Response byte or TLAST mismatch"
                        severity failure;

                    wait until falling_edge(clk);

                end loop;

                rsp_ready <= '1';

                wait until rising_edge(clk);

                assert rsp_valid = '1' and
                       rsp_data = expected_bytes(i) and
                       ((rsp_last = '1') =
                        (i = expected_bytes'high))

                    report "Response handshake mismatch"
                    severity failure;

                wait until falling_edge(clk);

                rsp_ready <= '0';

            end loop;

        end procedure;

        procedure check_word(
            response_id : std_logic_vector(7 downto 0);
            selector : std_logic_vector(7 downto 0);
            value : std_logic_vector(31 downto 0)
        ) is
        begin

            check_frame((
                response_id,
                selector,
                x"00",
                x"00",
                value(31 downto 24),
                value(23 downto 16),
                value(15 downto 8),
                value(7 downto 0)
            ));

        end procedure;

        variable selector : std_logic_vector(7 downto 0);

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        rst_n <= '1';

        -- Read all twelve independent status words.

        for i in 0 to 11 loop

            selector := std_logic_vector(
                to_unsigned(i,8)
            );

            send_byte(x"03",'0');
            send_byte(selector,'1');

            check_word(x"83",selector,EXPECTED(i));

            assert native_reads = 0
                report "ADC status forwarded to native HPU"
                severity failure;

            report "ADC_SELECTOR_" &
                integer'image(i) & "_PASS";

        end loop;

        report "ALL TWELVE ADC STATUS WORDS: PASS";

        -- Invalid selector.

        send_byte(x"03",'0');
        send_byte(x"0C",'1');

        check_frame((
            x"E0",x"04",x"0C",x"00"
        ));

        report "INVALID SELECTOR REJECTION: PASS";

        -- Malformed length.

        send_byte(x"03",'0');
        send_byte(x"00",'0');
        send_byte(x"AA",'1');

        check_frame((
            x"E0",x"02",x"00",x"00"
        ));

        report "INVALID COMMAND LENGTH: PASS";

        -- Capture a status word, then modify the
        -- live input before reading the response.

        send_byte(x"03",'0');
        send_byte(x"01",'1');

        adc1_period <= x"000004D2";

        check_word(x"83",x"01",x"000003E8");

        send_byte(x"03",'0');
        send_byte(x"01",'1');

        check_word(x"83",x"01",x"000004D2");

        report "STATUS SNAPSHOT DURING BACKPRESSURE: PASS";

        -- Legacy local monitor capability register.

        send_byte(x"02",'0');
        send_byte(x"D0",'1');

        check_word(x"82",x"D0",x"534D0001");

        -- Legacy DAC activity register.

        send_byte(x"02",'0');
        send_byte(x"C4",'1');

        check_word(x"82",x"C4",x"08040201");

        assert native_reads = 0
            report "Local command leaked to native AXI"
            severity failure;

        report "PHASE 1 LOCAL STATUS REGISTERS: PASS";

        -- Actual native AXI read must still work.

        send_byte(x"02",'0');
        send_byte(x"04",'1');

        check_word(x"82",x"04",x"CAFEBABE");

        assert native_reads = 1
            report "Native HPU read count mismatch"
            severity failure;

        report "NATIVE HPU AXI READ: PASS";

        -- Local status writes must remain read-only.

        send_byte(x"01",'0');
        send_byte(x"C4",'0');
        send_byte(x"0F",'0');
        send_byte(x"00",'0');
        send_byte(x"AA",'0');
        send_byte(x"BB",'0');
        send_byte(x"CC",'0');
        send_byte(x"DD",'1');

        check_frame((
            x"81",x"C4",x"02",x"00"
        ));

        report "LEGACY LOCAL WRITE REJECTION: PASS";

        wait for 200 ns;

        assert responses = 20
            report "Unexpected total response count"
            severity failure;

        assert rsp_valid = '0'
            report "Unexpected duplicate response"
            severity failure;

        report "ALL TWENTY RESPONSES EXACTLY ONCE: PASS";
        report "ADC_STATUS_BRIDGE_TEST_PASS";

        std.env.finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 100 us;

        assert false
            report "ADC STATUS TEST WATCHDOG TIMEOUT"
            severity failure;

        wait;

    end process;

end architecture;