library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_waveform_ddr_safe_clear is
end entity;

architecture sim of tb_waveform_ddr_safe_clear is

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

    signal pop_channels : std_logic_vector(11 downto 0)
        := (others => '0');

    signal pop_valid : std_logic_vector(3 downto 0)
        := (others => '0');

    signal pop_ready : std_logic_vector(3 downto 0);

    signal out_channels : std_logic_vector(11 downto 0);
    signal out_data : std_logic_vector(63 downto 0);
    signal out_valid : std_logic_vector(3 downto 0);

    signal out_ready : std_logic_vector(3 downto 0)
        := (others => '0');

    signal clear_channels : std_logic_vector(11 downto 0)
        := (others => '0');

    signal clear_valid : std_logic_vector(3 downto 0)
        := (others => '0');

    signal clear_ready : std_logic_vector(3 downto 0);

    signal empty_flags : std_logic_vector(31 downto 0);

    signal data_pattern : std_logic_vector(127 downto 0)
        := x"12341234123412341234123412341234";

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

            POP_CHANNELS_I => pop_channels,
            POP_VALID_I => pop_valid,
            POP_READY_O => pop_ready,

            OUT_CHANNELS_O => out_channels,
            OUT_DATA_O => out_data,
            OUT_VALID_O => out_valid,
            OUT_READY_I => out_ready,

            CLEAR_CHANNELS_I => clear_channels,
            CLEAR_VALID_I => clear_valid,
            CLEAR_READY_O => clear_ready,

            LEVELS_O => levels,
            EMPTY_O => empty_flags,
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

            rdata <= data_pattern;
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

        -- ==================================================
        -- New TASK 61 scenarios.
        -- Original retained samples:
        -- CH5  = 128
        -- CH17 = 17
        -- CH31 = 17
        -- ==================================================

        -- 1. Even with external reuse permission asserted,
        -- an occupied FIFO must reject descriptor replacement.

        reuse_safe(5) <= '1';

        load_channel <= "00101";
        load_addr <= x"4000A000";
        load_samples <= x"00000001";

        wait for 1 ns;

        assert load_ready = '0'
            report "Nonempty FIFO permits descriptor reuse"
            severity failure;

        report "NONEMPTY_FIFO_REUSE_BLOCK_PASS";

        -- 2. Pop one old sample and hold its response.

        pop_channels(2 downto 0) <= "101";
        pop_valid(0) <= '1';

        wait for 1 ns;

        assert pop_ready(0) = '1'
            severity failure;

        step;
        pop_valid(0) <= '0';

        assert out_valid(0) = '1' and
               out_channels(2 downto 0) = "101" and
               out_data(15 downto 0) = x"1234"
            severity failure;

        assert levels(95 downto 80) = x"007F"
            severity failure;

        -- Request clear of CH5 and CH31 simultaneously.
        -- CH31 belongs to another independent bank.

        clear_channels(2 downto 0) <= "101";
        clear_channels(11 downto 9) <= "111";

        clear_valid(0) <= '1';
        clear_valid(3) <= '1';

        -- A new descriptor remains valid until accepted.
        load_valid <= '1';

        wait for 1 ns;

        assert clear_ready(0) = '0'
            report "Clear accepted with pending response"
            severity failure;

        assert clear_ready(3) = '1'
            report "Independent bank clear was blocked"
            severity failure;

        assert pop_ready(0) = '0' and
               load_ready = '0'
            severity failure;

        step;
        clear_valid(3) <= '0';

        assert levels(511 downto 496) = x"0000" and
               empty_flags(31) = '1'
            severity failure;

        assert levels(287 downto 272) = x"0011"
            report "Unrelated channel data was cleared"
            severity failure;

        for i in 1 to 12 loop

            step;

            assert clear_ready(0) = '0' and
                   load_ready = '0' and
                   load_done = '0'
                severity failure;

            assert out_valid(0) = '1' and
                   out_channels(2 downto 0) = "101" and
                   out_data(15 downto 0) = x"1234" and
                   levels(95 downto 80) = x"007F"
                report "Pending FIFO response was corrupted"
                severity failure;

        end loop;

        report "PENDING_RESPONSE_CLEAR_BLOCK_PASS";
        report "PENDING_RESPONSE_STABILITY_PASS";
        report "INDEPENDENT_BANK_CLEAR_PASS";
        report "UNRELATED_CHANNEL_PRESERVATION_PASS";

        -- Consume the registered response.
        -- Clear must not invalidate it on the same edge.

        out_ready(0) <= '1';

        wait for 1 ns;

        assert clear_ready(0) = '0'
            severity failure;

        step;
        out_ready(0) <= '0';

        assert out_valid(0) = '0' and
               clear_ready(0) = '1'
            severity failure;

        assert load_ready = '0'
            severity failure;

        -- Accept the clear. Publication remains blocked
        -- on this same clock edge.

        step;

        assert levels(95 downto 80) = x"0000" and
               empty_flags(5) = '1' and
               load_done = '0' and
               enabled(5) = '0'
            severity failure;

        assert load_ready = '0'
            severity failure;

        clear_valid(0) <= '0';

        wait for 1 ns;

        assert load_ready = '1'
            report "Clean channel was not released"
            severity failure;

        step;
        load_valid <= '0';

        assert load_done = '1' and
               load_error = "000" and
               enabled(5) = '1'
            severity failure;

        report "CLEAR_LOAD_PRIORITY_PASS";
        report "SAFE_DESCRIPTOR_REPUBLICATION_PASS";

        -- 3. Verify that only new data is available
        -- after the clear and descriptor replacement.

        data_pattern <= x"ABCDABCDABCDABCDABCDABCDABCDABCD";

        await_ar(5,x"4000A000",1);
        accept_ar;
        send_beat(0,1,"00");
        await_release(5);

        assert levels(95 downto 80) = x"0001"
            severity failure;

        pop_valid(0) <= '1';

        wait for 1 ns;

        assert pop_ready(0) = '1'
            severity failure;

        step;
        pop_valid(0) <= '0';

        assert out_valid(0) = '1' and
               out_data(15 downto 0) = x"ABCD" and
               out_channels(2 downto 0) = "101"
            report "Stale waveform sample after reuse"
            severity failure;

        assert empty_flags(5) = '1'
            severity failure;

        -- FIFO occupancy is now zero, but the output
        -- register still owns the final sample.

        wait for 1 ns;

        assert load_ready = '0'
            report "Empty FIFO with pending output permits reuse"
            severity failure;

        out_ready(0) <= '1';
        step;
        out_ready(0) <= '0';

        assert out_valid(0) = '0' and
               load_ready = '1'
            severity failure;

        -- External lifecycle permission must still work.

        reuse_safe(5) <= '0';

        wait for 1 ns;

        assert load_ready = '0'
            severity failure;

        reuse_safe(5) <= '1';

        report "NO_STALE_WAVEFORM_SAMPLE_PASS";
        report "EMPTY_BUT_RESPONSE_PENDING_REUSE_BLOCK_PASS";
        report "EXTERNAL_LIFECYCLE_PERMISSION_PASS";

        -- 4. Hold a clear request during an active AXI burst.
        -- It must remain blocked until safe stop completes.

        data_pattern <= x"12341234123412341234123412341234";

        publish(6,x"4000C000",257);

        await_ar(6,x"4000C000",16);

        clear_channels(2 downto 0) <= "110";
        clear_valid(0) <= '1';

        wait for 1 ns;

        assert clear_ready(0) = '0' and
               enabled(6) = '1' and
               owner_valid = '1'
            severity failure;

        for i in 1 to 8 loop

            step;

            assert clear_ready(0) = '0' and
                   arvalid = '1' and
                   araddr = x"4000C000"
                severity failure;

        end loop;

        report "ACTIVE_OWNER_CLEAR_BLOCK_PASS";

        pulse_stop(6);

        assert clear_ready(0) = '0' and
               stop_pending(6) = '1'
            severity failure;

        accept_ar;

        for b in 0 to 15 loop

            assert clear_ready(0) = '0'
                severity failure;

            send_beat(b,16,"00");

        end loop;

        -- Wait for the complete burst to reach the FIFO,
        -- and for descriptor ownership to be released.

        await_release(6);

        assert levels(111 downto 96) = x"0080" and
               clear_ready(0) = '1'
            report "Clear occurred before burst completion"
            severity failure;

        step;
        clear_valid(0) <= '0';

        assert levels(111 downto 96) = x"0000" and
               empty_flags(6) = '1'
            severity failure;

        quiet_bus(64);

        assert owner_valid = '0' and
               reader_busy = '0' and
               enabled = x"00000000" and
               stop_pending = x"00000000"
            severity failure;

        assert levels(287 downto 272) = x"0011"
            report "CH17 changed during other channel cleanup"
            severity failure;

        assert ar_count = 6 and
               r_count = 43 and
               protocol_error = '0' and
               unpacker_error = '0'
            report "Unexpected final transaction accounting"
            severity failure;

        report "CLEAR_AFTER_AXI_DRAIN_PASS";
        report "NO_NEW_BURST_AFTER_CLEAR_PASS";

        report "TASK61_TOTAL_AXI_REQUESTS=6";
        report "TASK61_TOTAL_AXI_RESPONSE_BEATS=43";
        report "TASK61_CLEARED_FIFO_SAMPLES=272";
        report "TASK61_UNRELATED_RETAINED_SAMPLES=17";

        report "WAVEFORM_DDR_SAFE_CLEAR_TEST_PASS";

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
