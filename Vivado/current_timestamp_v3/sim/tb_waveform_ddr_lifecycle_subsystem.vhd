library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_waveform_ddr_lifecycle_subsystem is
end entity;

architecture sim of tb_waveform_ddr_lifecycle_subsystem is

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

    signal stop_request : std_logic_vector(31 downto 0)
        := (others => '0');

    signal stop_ready : std_logic_vector(31 downto 0);
    signal stop_busy : std_logic_vector(31 downto 0);
    signal stop_done : std_logic_vector(31 downto 0);

    signal dac_request : std_logic_vector(31 downto 0);

    signal dac_safe : std_logic_vector(31 downto 0)
        := (others => '1');

    signal ar_count : natural := 0;
    signal r_count : natural := 0;

begin

    clk <= not clk after 5 ns;

    dut : entity work.waveform_ddr_lifecycle_subsystem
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

            CLEAR_CHANNELS_O => clear_channels,
            CLEAR_VALID_O => clear_valid,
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

            STOP_REQUEST_I => stop_request,
            STOP_READY_O => stop_ready,
            STOP_BUSY_O => stop_busy,
            STOP_DONE_O => stop_done,

            DAC_QUIESCE_REQ_O => dac_request,
            DAC_QUIESCENT_I => dac_safe,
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

        variable seen : std_logic_vector(31 downto 0);
        variable parallel_cycles : natural;
        variable done_count : natural;

    begin

        step;
        step;

        rst <= '0';
        step;

        -- Initial state.

        assert stop_ready = x"FFFFFFFF" and
               stop_busy = x"00000000"
            severity failure;

        -- CH5: three or more potential bursts.
        -- Fetch the first 128 samples.

        publish(5,x"40002000",385);

        await_ar(5,x"40002000",16);
        accept_ar;

        for b in 0 to 15 loop
            send_beat(b,16,"00");
        end loop;

        -- The second burst is admitted while the first
        -- 128 samples are resident in the FIFO.

        await_ar(5,x"40002100",16);

        assert levels(95 downto 80) = x"0080"
            severity failure;

        -- Create one outstanding FIFO response.
        -- Hold it to model DAC-side backpressure.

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

        -- Simulated DAC cannot acknowledge quiescence yet.

        dac_safe(5) <= '0';

        -- Stop CH5 with outstanding ARVALID.
        -- Independently stop idle CH31.

        stop_request(5) <= '1';
        stop_request(31) <= '1';

        wait for 1 ns;

        assert stop_ready(5) = '1' and
               stop_ready(31) = '1'
            severity failure;

        assert dac_request(5) = '1' and
               fetch_admit(5) = '0' and
               pop_ready(0) = '0'
            severity failure;

        step;

        stop_request <= (others => '0');

        assert stop_busy(5) = '1'
            severity failure;

        -- CH31 must finish while CH5 remains blocked.

        for cycle in 1 to 30 loop

            step;

            assert arvalid = '1' and
                   araddr = x"40002100" and
                   arlen = x"0F"
                report "Outstanding AR transaction changed"
                severity failure;

            assert stop_busy(5) = '1' and
                   stop_done(5) = '0'
                severity failure;

            exit when stop_done(31) = '1';

        end loop;

        assert stop_done(31) = '1' and
               stop_busy(31) = '0'
            report "Independent stop did not complete"
            severity failure;

        report "INDEPENDENT_STOP_DURING_AXI_STALL_PASS";
        report "OUTSTANDING_AXI_REQUEST_STABILITY_PASS";

        -- Queue an unrelated channel while CH5 drains.

        publish(17,x"40004000",17);

        accept_ar;

        for b in 0 to 15 loop
            send_beat(b,16,"00");
        end loop;

        await_release(5);

        -- 128 original + 128 second burst - one popped.

        assert levels(95 downto 80) = x"00FF"
            report "Stopped waveform FIFO accounting error"
            severity failure;

        assert remaining(191 downto 160) = x"00000081"
            severity failure;

        assert stop_busy(5) = '1' and
               stop_done(5) = '0' and
               clear_valid(0) = '0'
            report "Cleanup began before DAC acknowledgement"
            severity failure;

        report "AUTOMATIC_DDR_BURST_DRAIN_PASS";

        -- Unrelated channel must complete normally.

        await_ar(17,x"40004000",3);
        accept_ar;

        for b in 0 to 2 loop
            send_beat(b,3,"00");
        end loop;

        await_release(17);

        assert finished(17) = '1' and
               levels(287 downto 272) = x"0011"
            severity failure;

        report "UNRELATED_CHANNEL_FETCH_PROGRESS_PASS";

        -- Verify pending output remains stable.

        for cycle in 1 to 16 loop

            step;

            assert stop_busy(5) = '1' and
                   clear_valid(0) = '0' and
                   stop_done(5) = '0'
                severity failure;

            assert out_valid(0) = '1' and
                   out_data(15 downto 0) = x"1234" and
                   out_channels(2 downto 0) = "101"
                report "Pending DAC response corrupted"
                severity failure;

        end loop;

        report "PENDING_DAC_RESPONSE_STABILITY_PASS";

        -- Retire the existing response.
        -- Do not acknowledge physical DAC quiescence yet.

        out_ready(0) <= '1';
        step;
        out_ready(0) <= '0';

        assert out_valid(0) = '0'
            severity failure;

        -- FIFO still holds 255 samples, but no new
        -- pop can be accepted while stop is active.

        wait for 1 ns;

        assert pop_ready(0) = '0' and
               levels(95 downto 80) = x"00FF"
            report "New pop allowed during lifecycle stop"
            severity failure;

        report "STOPPED_CHANNEL_NEW_POP_BLOCK_PASS";

        for cycle in 1 to 8 loop

            step;

            assert clear_valid(0) = '0' and
                   stop_busy(5) = '1'
                severity failure;

        end loop;

        report "PHYSICAL_DAC_QUIESCENCE_WAIT_PASS";

        -- Hold external allocator permission low even
        -- after the lifecycle operation completes.

        reuse_safe(5) <= '0';

        load_channel <= "00101";
        load_addr <= x"4000A000";
        load_samples <= x"00000001";

        dac_safe(5) <= '1';

        for cycle in 1 to 100 loop

            step;

            exit when stop_done(5) = '1';

            assert load_ready = '0'
                severity failure;

        end loop;

        assert stop_done(5) = '1' and
               stop_busy(5) = '0' and
               empty_flags(5) = '1' and
               levels(95 downto 80) = x"0000"
            report "Automatic cleanup failed"
            severity failure;

        assert load_ready = '0'
            report "Allocator permission was overridden"
            severity failure;

        assert levels(287 downto 272) = x"0011"
            severity failure;

        report "AUTOMATIC_FIFO_CLEAR_PASS";
        report "STOP_DONE_AFTER_CLEANUP_PASS";
        report "EXTERNAL_ALLOCATOR_GUARD_PASS";

        step;

        assert stop_done = x"00000000"
            severity failure;

        -- Publish a replacement waveform.

        reuse_safe(5) <= '1';

        data_pattern <= x"ABCDABCDABCDABCDABCDABCDABCDABCD";

        publish(5,x"4000A000",1);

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
               out_data(15 downto 0) = x"ABCD"
            report "Stale sample after automatic cleanup"
            severity failure;

        assert load_ready = '0'
            severity failure;

        out_ready(0) <= '1';
        step;
        out_ready(0) <= '0';

        assert empty_flags(5) = '1'
            severity failure;

        report "CLEAN_WAVEFORM_REPUBLICATION_PASS";
        report "NO_STALE_SAMPLE_AFTER_AUTOMATIC_STOP_PASS";

        -- Stop all 32 channels.
        -- CH17 still contains 17 valid samples.

        stop_request <= (others => '1');

        wait for 1 ns;

        assert stop_ready = x"FFFFFFFF"
            severity failure;

        step;

        stop_request <= (others => '0');

        assert stop_busy = x"FFFFFFFF"
            severity failure;

        seen := (others => '0');
        parallel_cycles := 0;

        for cycle in 1 to 200 loop

            step;

            assert (seen and stop_done) = x"00000000"
                report "Duplicate stop completion"
                severity failure;

            done_count := 0;

            for ch in 0 to 31 loop

                if stop_done(ch) = '1' then

                    assert empty_flags(ch) = '1' and
                           enabled(ch) = '0'
                        severity failure;

                    done_count := done_count+1;

                end if;

            end loop;

            if done_count = 4 then
                parallel_cycles := parallel_cycles+1;
            end if;

            seen := seen or stop_done;

            exit when seen = x"FFFFFFFF";

        end loop;

        assert seen = x"FFFFFFFF" and
               stop_busy = x"00000000" and
               empty_flags = x"FFFFFFFF" and
               parallel_cycles = 8
            report "Global cleanup accounting failed"
            severity failure;

        report "AUTOMATIC_ALL_32_CHANNEL_CLEANUP_PASS";
        report "AUTOMATIC_FOUR_BANK_PARALLEL_CLEAR_PASS";

        quiet_bus(100);

        assert enabled = x"00000000" and
               stop_pending = x"00000000" and
               fetch_admit = x"00000000" and
               stop_busy = x"00000000" and
               stop_done = x"00000000" and
               owner_valid = '0' and
               reader_busy = '0' and
               out_valid = "0000" and
               clear_valid = "0000" and
               protocol_error = '0' and
               unpacker_error = '0'
            severity failure;

        assert ar_count = 4 and r_count = 36
            report "Unexpected AXI transaction accounting"
            severity failure;

        assert levels = (levels'range => '0')
            severity failure;

        report "NO_UNINTENDED_RESTART_PASS";
        report "TASK63_TOTAL_AXI_REQUESTS=" &
               integer'image(ar_count);

        report "TASK63_TOTAL_AXI_RESPONSE_BEATS=" &
               integer'image(r_count);

        report "TASK63_FOUR_BANK_PARALLEL_CYCLES=" &
               integer'image(parallel_cycles);

        report "WAVEFORM_DDR_LIFECYCLE_INTEGRATION_TEST_PASS";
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
