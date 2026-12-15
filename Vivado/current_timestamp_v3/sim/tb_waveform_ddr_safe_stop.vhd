library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_waveform_ddr_safe_stop is
end entity;

architecture sim of tb_waveform_ddr_safe_stop is

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal load_channel : std_logic_vector(4 downto 0)
        := (others => '0');

    signal load_addr : std_logic_vector(31 downto 0)
        := (others => '0');

    signal load_samples : std_logic_vector(31 downto 0)
        := (others => '0');

    signal load_valid : std_logic := '0';
    signal load_ready : std_logic;
    signal load_done : std_logic;
    signal load_error : std_logic_vector(2 downto 0);

    signal reuse_safe : std_logic_vector(31 downto 0)
        := (others => '1');

    signal stop_mask : std_logic_vector(31 downto 0)
        := (others => '0');

    signal fetch_admit : std_logic_vector(31 downto 0);
    signal stop_pending : std_logic_vector(31 downto 0);

    signal enabled : std_logic_vector(31 downto 0);
    signal finished : std_logic_vector(31 downto 0);

    signal remaining : std_logic_vector(1023 downto 0);
    signal addresses : std_logic_vector(1023 downto 0);
    signal levels : std_logic_vector(511 downto 0);

    signal channel_error : std_logic_vector(95 downto 0);

    signal owner_valid : std_logic;
    signal owner_channel : std_logic_vector(4 downto 0);

    signal reader_busy : std_logic;
    signal protocol_error : std_logic;
    signal unpacker_error : std_logic;

    signal arid : std_logic_vector(0 downto 0);
    signal araddr : std_logic_vector(31 downto 0);
    signal arlen : std_logic_vector(7 downto 0);
    signal arsize : std_logic_vector(2 downto 0);
    signal arburst : std_logic_vector(1 downto 0);

    signal arvalid : std_logic;
    signal arready : std_logic := '0';

    signal rdata : std_logic_vector(127 downto 0)
        := (others => '0');

    signal rresp : std_logic_vector(1 downto 0)
        := "00";

    signal rlast : std_logic := '0';
    signal rvalid : std_logic := '0';
    signal rready : std_logic;

    signal ar_count : natural := 0;
    signal r_count : natural := 0;

begin

    clk <= not clk after 5 ns;

    dut : entity work.waveform_ddr_subsystem
        generic map (
            G_FIFO_DEPTH => 256
        )
        port map (
            CLK_I => clk,
            RST_I => rst,

            LOAD_CHANNEL_I => load_channel,
            LOAD_ADDR_I => load_addr,
            LOAD_SAMPLES_I => load_samples,
            LOAD_VALID_I => load_valid,
            LOAD_READY_O => load_ready,
            LOAD_DONE_O => load_done,
            LOAD_ERROR_O => load_error,

            REUSE_SAFE_I => reuse_safe,

            M_AXI_ARID => arid,
            M_AXI_ARADDR => araddr,
            M_AXI_ARLEN => arlen,
            M_AXI_ARSIZE => arsize,
            M_AXI_ARBURST => arburst,
            M_AXI_ARLOCK => open,
            M_AXI_ARCACHE => open,
            M_AXI_ARPROT => open,
            M_AXI_ARQOS => open,
            M_AXI_ARVALID => arvalid,
            M_AXI_ARREADY => arready,

            M_AXI_RID => "0",
            M_AXI_RDATA => rdata,
            M_AXI_RRESP => rresp,
            M_AXI_RLAST => rlast,
            M_AXI_RVALID => rvalid,
            M_AXI_RREADY => rready,

            POP_CHANNELS_I => (others => '0'),
            POP_VALID_I => (others => '0'),
            POP_READY_O => open,

            OUT_CHANNELS_O => open,
            OUT_DATA_O => open,
            OUT_VALID_O => open,
            OUT_READY_I => (others => '0'),

            CLEAR_CHANNELS_I => (others => '0'),
            CLEAR_VALID_I => (others => '0'),
            CLEAR_READY_O => open,

            LEVELS_O => levels,
            EMPTY_O => open,
            FULL_O => open,

            DESC_ENABLE_O => enabled,
            DESC_ADDR_O => addresses,
            DESC_REMAIN_O => remaining,
            DESC_BASE_O => open,
            DESC_TOTAL_O => open,

            FETCH_FINISHED_O => finished,
            CHANNEL_ERROR_O => channel_error,

            OWNER_VALID_O => owner_valid,
            OWNER_CHANNEL_O => owner_channel,

            READER_BUSY_O => reader_busy,
            PROTOCOL_ERROR_O => protocol_error,
            UNPACKER_ERROR_O => unpacker_error,

            STOP_MASK_I => stop_mask,
            FETCH_ADMIT_O => fetch_admit,
            STOP_PENDING_O => stop_pending
        );

    monitor : process(clk)
    begin

        if rising_edge(clk) then

            if rst = '1' then

                ar_count <= 0;
                r_count <= 0;

            else

                if arvalid = '1' and arready = '1' then
                    ar_count <= ar_count+1;
                end if;

                if rvalid = '1' and rready = '1' then
                    r_count <= r_count+1;
                end if;

                assert protocol_error = '0'
                    report "Unexpected descriptor protocol error"
                    severity failure;

                assert unpacker_error = '0'
                    report "Unexpected unpacker error"
                    severity failure;

            end if;

        end if;

    end process;

    stimulus : process

        procedure step is
        begin
            wait until rising_edge(clk);
            wait for 1 ns;
        end procedure;

        procedure publish(
            ch : natural;
            addr : std_logic_vector(31 downto 0);
            count : natural
        ) is
        begin

            load_channel <= std_logic_vector(to_unsigned(ch,5));
            load_addr <= addr;
            load_samples <= std_logic_vector(to_unsigned(count,32));
            load_valid <= '1';

            wait for 1 ns;

            assert load_ready = '1'
                report "Unexpected load rejection"
                severity failure;

            step;

            assert load_done = '1' and load_error = "000"
                report "Descriptor publication failed"
                severity failure;

            load_valid <= '0';

        end procedure;

        procedure await_ar(
            ch : natural;
            addr : std_logic_vector(31 downto 0);
            beats : natural
        ) is
        begin

            for i in 1 to 1000 loop
                exit when arvalid = '1';
                step;
            end loop;

            assert arvalid = '1'
                report "AXI address request timeout"
                severity failure;

            assert araddr = addr and
                   to_integer(unsigned(arlen))+1 = beats
                report "Incorrect AXI burst"
                severity failure;

            assert arid = "0" and
                   arsize = "100" and
                   arburst = "01"
                report "Incorrect AXI sidebands"
                severity failure;

            assert owner_valid = '1' and
                   to_integer(unsigned(owner_channel)) = ch
                report "Incorrect burst owner"
                severity failure;

        end procedure;

        procedure accept_ar is
        begin

            arready <= '1';
            step;
            arready <= '0';

        end procedure;

        procedure send_beat(
            index_value : natural;
            total_beats : natural;
            response : std_logic_vector(1 downto 0)
        ) is
        begin

            rdata <= x"12341234123412341234123412341234";
            rresp <= response;

            if index_value+1 = total_beats then
                rlast <= '1';
            else
                rlast <= '0';
            end if;

            rvalid <= '1';

            wait for 1 ns;

            assert rready = '1'
                report "Reader not ready for response"
                severity failure;

            step;

            rvalid <= '0';
            rlast <= '0';
            rresp <= "00";

        end procedure;

        procedure pulse_stop(ch : natural) is
        begin

            stop_mask(ch) <= '1';

            wait for 1 ns;

            assert fetch_admit(ch) = '0'
                report "Stop failed to block admission"
                severity failure;

            step;

            stop_mask(ch) <= '0';

        end procedure;

        procedure await_release(ch : natural) is
        begin

            for i in 1 to 2000 loop

                exit when enabled(ch) = '0' and
                    stop_pending(ch) = '0' and
                    not (
                        owner_valid = '1' and
                        to_integer(unsigned(owner_channel)) = ch
                    );

                step;

            end loop;

            assert enabled(ch) = '0' and
                   stop_pending(ch) = '0' and
                   fetch_admit(ch) = '0'
                report "Descriptor release timeout"
                severity failure;

            assert not (
                owner_valid = '1' and
                to_integer(unsigned(owner_channel)) = ch
            )
                report "Released channel remains owned"
                severity failure;

        end procedure;

        procedure quiet_bus(cycles : positive) is
        begin

            for i in 1 to cycles loop

                step;

                assert arvalid = '0'
                    report "Unexpected new AXI request"
                    severity failure;

            end loop;

        end procedure;

    begin

        step;
        step;

        rst <= '0';
        step;

        -- 1. Stop before the controller can select the channel.

        publish(0,x"40000000",257);

        pulse_stop(0);
        await_release(0);

        quiet_bus(64);

        assert ar_count = 0 and r_count = 0
            severity failure;

        report "STOP_BEFORE_ARBITRATION_PASS";

        -- 2. Stop while ARVALID is waiting for ARREADY.
        -- The already-owned burst must not be withdrawn.

        publish(5,x"40002000",257);

        await_ar(5,x"40002000",16);

        pulse_stop(5);

        assert stop_pending(5) = '1' and
               enabled(5) = '1' and
               fetch_admit(5) = '0'
            severity failure;

        -- Publish an unrelated channel while the first
        -- channel is still draining its outstanding request.

        publish(17,x"40004000",17);

        for i in 1 to 12 loop

            step;

            assert arvalid = '1' and
                   araddr = x"40002000" and
                   arlen = x"0F" and
                   arid = "0" and
                   arsize = "100" and
                   arburst = "01"
                report "AXI address changed under backpressure"
                severity failure;

            assert owner_valid = '1' and
                   owner_channel = "00101" and
                   enabled(5) = '1' and
                   stop_pending(5) = '1'
                severity failure;

            assert fetch_admit(17) = '1'
                severity failure;

        end loop;

        report "STOP_DURING_AR_STALL_PASS";
        report "AXI_ADDRESS_STABILITY_PASS";

        accept_ar;

        for b in 0 to 15 loop
            send_beat(b,16,"00");
        end loop;

        await_release(5);

        assert ar_count = 1
            severity failure;

        assert levels(95 downto 80) = x"0080"
            report "Owned burst was not fully drained to FIFO"
            severity failure;

        assert addresses(191 downto 160) = x"40002100" and
               remaining(191 downto 160) = x"00000081"
            report "Stopped descriptor cursor mismatch"
            severity failure;

        assert finished(5) = '0'
            severity failure;

        report "OWNED_BURST_DRAIN_TO_FIFO_PASS";
        report "STOPPED_CURSOR_ACCOUNTING_PASS";

        -- 3. The other channel must complete normally.

        await_ar(17,x"40004000",3);
        accept_ar;

        for b in 0 to 2 loop
            send_beat(b,3,"00");
        end loop;

        await_release(17);

        assert finished(17) = '1' and
               levels(287 downto 272) = x"0011" and
               remaining(575 downto 544) = x"00000000"
            severity failure;

        quiet_bus(100);

        assert ar_count = 2 and r_count = 19
            severity failure;

        assert levels(95 downto 80) = x"0080"
            severity failure;

        report "UNRELATED_CHANNEL_PROGRESS_PASS";
        report "NO_ADDITIONAL_STOPPED_CHANNEL_BURSTS_PASS";

        -- Stopping the fetch is not sufficient permission
        -- to replace a descriptor whose FIFO retains data.

        reuse_safe(5) <= '0';

        load_channel <= "00101";

        wait for 1 ns;

        assert load_ready = '0'
            report "External reuse guard ignored"
            severity failure;

        report "EXTERNAL_REUSE_GUARD_PRESERVED_PASS";

        -- 4. Stop during R-channel transfer, followed by
        -- an injected SLVERR. All remaining beats are drained.

        publish(8,x"40006000",32);

        await_ar(8,x"40006000",4);
        accept_ar;

        send_beat(0,4,"00");

        pulse_stop(8);

        assert stop_pending(8) = '1' and
               enabled(8) = '1'
            severity failure;

        send_beat(1,4,"10");
        send_beat(2,4,"00");
        send_beat(3,4,"00");

        await_release(8);

        assert channel_error(26 downto 24) = "010"
            report "AXI error not preserved"
            severity failure;

        assert levels(143 downto 128) = x"0000" and
               remaining(287 downto 256) = x"00000020" and
               addresses(287 downto 256) = x"40006000"
            report "Failed burst changed FIFO or cursor"
            severity failure;

        report "STOP_DURING_R_TRANSFER_PASS";
        report "STOP_WITH_AXI_ERROR_DRAIN_PASS";

        -- 5. Stop during the final successful burst.

        publish(31,x"40008000",17);

        await_ar(31,x"40008000",3);
        accept_ar;

        send_beat(0,3,"00");
        pulse_stop(31);

        send_beat(1,3,"00");
        send_beat(2,3,"00");

        await_release(31);

        assert finished(31) = '0' and
               remaining(1023 downto 992) = x"00000000" and
               levels(511 downto 496) = x"0011"
            report "Final-burst stop accounting failed"
            severity failure;

        quiet_bus(100);

        assert enabled = x"00000000" and
               fetch_admit = x"00000000" and
               stop_pending = x"00000000" and
               reader_busy = '0' and
               owner_valid = '0'
            severity failure;

        assert protocol_error = '0' and
               unpacker_error = '0'
            severity failure;

        assert ar_count = 4 and r_count = 26
            report "Unexpected final AXI transaction count"
            severity failure;

        report "FINAL_BURST_STOP_PASS";
        report "NO_UNINTENDED_RESTART_PASS";

        report "TOTAL_AXI_REQUESTS=4";
        report "TOTAL_AXI_RESPONSE_BEATS=26";
        report "STOPPED_CHANNEL_FIFO_RETAINED_SAMPLES=145";
        report "FAILED_BURST_FIFO_WRITES=0";

        report "WAVEFORM_DDR_SAFE_STOP_INTEGRATION_TEST_PASS";

        std.env.stop;
        wait;

    end process;

    watchdog : process
    begin

        wait for 200 us;

        assert false
            report "Integrated safe stop watchdog timeout"
            severity failure;

        wait;

    end process;

end architecture;
