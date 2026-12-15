library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_dac_ddr_fifo_integration is
end entity;

architecture sim of tb_dac_ddr_fifo_integration is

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

    signal sample_want : std_logic_vector(31 downto 0)
        := (others => '0');

    signal sample_take : std_logic_vector(31 downto 0)
        := (others => '0');

    signal sample_valid : std_logic_vector(31 downto 0);
    signal sample_data : std_logic_vector(511 downto 0);

    signal dac_idle : std_logic_vector(31 downto 0)
        := (others => '1');

    signal sample_error : std_logic_vector(3 downto 0);

    signal pop_handshakes : natural := 0;
    signal response_handshakes : natural := 0;

    signal parallel_pop_cycles : natural := 0;
    signal parallel_response_cycles : natural := 0;

    signal ar_count : natural := 0;
    signal r_count : natural := 0;

begin

    clk <= not clk after 5 ns;

    sample_interface : entity work.dac_ddr_sample_interface_32ch

        port map (

            CLK_I => clk,
            RST_I => rst,

            FETCH_WANT_I => sample_want,
            FIFO_EMPTY_I => empty_flags,

            POP_CHANNELS_O => pop_channels,
            POP_VALID_O => pop_valid,
            POP_READY_I => pop_ready,

            OUT_CHANNELS_I => out_channels,
            OUT_DATA_I => out_data,
            OUT_VALID_I => out_valid,
            OUT_READY_O => out_ready,

            SAMPLE_DATA_O => sample_data,
            SAMPLE_VALID_O => sample_valid,
            SAMPLE_TAKE_I => sample_take,

            QUIESCE_REQ_I => dac_request,
            DAC_IDLE_I => dac_idle,
            QUIESCENT_O => dac_safe,

            PROTOCOL_ERROR_O => sample_error

        );

    sample_monitor : process(clk)

        variable pop_n : natural;
        variable response_n : natural;
        variable global_ch : natural range 0 to 31;

    begin

        if rising_edge(clk) then

            if rst = '1' then

                pop_handshakes <= 0;
                response_handshakes <= 0;

                parallel_pop_cycles <= 0;
                parallel_response_cycles <= 0;

            else

                pop_n := 0;
                response_n := 0;

                for b in 0 to 3 loop

                    if pop_valid(b) = '1' and
                       pop_ready(b) = '1' then

                        global_ch := 8*b +
                            to_integer(unsigned(
                                pop_channels(
                                    3*b+2 downto 3*b
                                )
                            ));

                        assert dac_request(global_ch) = '0'
                            report "Pop accepted during stop"
                            severity failure;

                        pop_n := pop_n+1;

                    end if;

                    if out_valid(b) = '1' and
                       out_ready(b) = '1' then

                        response_n := response_n+1;

                    end if;

                end loop;

                pop_handshakes <= pop_handshakes+pop_n;

                response_handshakes <=
                    response_handshakes+response_n;

                if pop_n = 4 then

                    parallel_pop_cycles <=
                        parallel_pop_cycles+1;

                end if;

                if response_n = 4 then

                    parallel_response_cycles <=
                        parallel_response_cycles+1;

                end if;

                assert sample_error = "0000"
                    report "Unexpected sample interface error"
                    severity failure;

                assert (sample_valid and dac_request) =
                       x"00000000"
                    report "Stopped sample exposed"
                    severity failure;

                assert (dac_safe and not dac_idle) =
                       x"00000000"
                    report "Premature DAC quiescence"
                    severity failure;

            end if;

        end if;

    end process;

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

        -- ==================================================
        -- Test 1:
        -- Populate every channel with two unique samples.
        -- No manual FIFO pop or response drive is used.
        -- ==================================================

        assert stop_ready = x"FFFFFFFF" and
               sample_valid = x"00000000"
            severity failure;

        for ch in 0 to 31 loop

            data_pattern <=
                x"000000000000000000000000" &
                std_logic_vector(
                    to_unsigned(16#2000#+ch,16)
                ) &
                std_logic_vector(
                    to_unsigned(16#1000#+ch,16)
                );

            publish(
                ch,
                std_logic_vector(
                    to_unsigned(
                        16#40000000#+ch*4096,32
                    )
                ),
                2
            );

            await_ar(
                ch,
                std_logic_vector(
                    to_unsigned(
                        16#40000000#+ch*4096,32
                    )
                ),
                1
            );

            accept_ar;
            send_beat(0,1,"00");
            await_release(ch);

            assert unsigned(
                levels(16*ch+15 downto 16*ch)
            ) = to_unsigned(2,16)
                report "Incorrect initial FIFO occupancy"
                severity failure;

        end loop;

        assert ar_count = 32 and
               r_count = 32 and
               pop_handshakes = 0
            severity failure;

        report "ALL_32_REAL_FIFOS_POPULATED_PASS";

        -- Request the first sample from every channel.

        sample_want <= (others => '1');

        for cycle in 1 to 1000 loop

            step;
            exit when sample_valid = x"FFFFFFFF";

        end loop;

        assert sample_valid = x"FFFFFFFF"
            report "First sample staging timeout"
            severity failure;

        for ch in 0 to 31 loop

            assert unsigned(
                sample_data(16*ch+15 downto 16*ch)
            ) = to_unsigned(16#1000#+ch,16)
                report "First sample data mismatch"
                severity failure;

            assert unsigned(
                levels(16*ch+15 downto 16*ch)
            ) = to_unsigned(1,16)
                severity failure;

        end loop;

        assert pop_handshakes = 32 and
               response_handshakes = 32
            severity failure;

        report "ALL_32_FIRST_SAMPLES_EXACT_PASS";

        -- Hold all samples without consuming them.

        for cycle in 1 to 32 loop

            step;

            assert sample_valid = x"FFFFFFFF" and
                   pop_handshakes = 32 and
                   response_handshakes = 32
                severity failure;

            for ch in 0 to 31 loop

                assert unsigned(
                    sample_data(16*ch+15 downto 16*ch)
                ) = to_unsigned(16#1000#+ch,16)
                    severity failure;

            end loop;

        end loop;

        report "REAL_FIFO_STAGING_BACKPRESSURE_PASS";

        -- Consume all first samples simultaneously.

        sample_take <= (others => '1');
        step;
        sample_take <= (others => '0');

        assert sample_valid = x"00000000"
            severity failure;

        -- The interfaces refill the second samples.

        for cycle in 1 to 1000 loop

            step;
            exit when sample_valid = x"FFFFFFFF";

        end loop;

        assert sample_valid = x"FFFFFFFF" and
               empty_flags = x"FFFFFFFF"
            severity failure;

        for ch in 0 to 31 loop

            assert unsigned(
                sample_data(16*ch+15 downto 16*ch)
            ) = to_unsigned(16#2000#+ch,16)
                report "Second sample data mismatch"
                severity failure;

        end loop;

        assert pop_handshakes = 64 and
               response_handshakes = 64
            severity failure;

        assert parallel_pop_cycles > 0 and
               parallel_response_cycles > 0
            report "No parallel bank activity observed"
            severity failure;

        report "ALL_32_SECOND_SAMPLES_EXACT_PASS";
        report "FOUR_BANK_PARALLEL_SAMPLE_TRANSFER_PASS";

        -- Retire all refill requests before final take.

        sample_want <= (others => '0');
        sample_take <= (others => '1');

        step;

        sample_take <= (others => '0');

        assert sample_valid = x"00000000" and
               dac_safe = x"FFFFFFFF" and
               empty_flags = x"FFFFFFFF"
            severity failure;

        report "ALL_32_CHANNELS_PARALLEL_TAKE_PASS";

        -- ==================================================
        -- Test 2:
        -- Prepare two other channels in the same bank.
        -- They must remain independent of CH5.
        -- ==================================================

        data_pattern <=
            x"66666666666666666666666666666666";

        publish(6,x"40040000",1);
        await_ar(6,x"40040000",1);
        accept_ar;
        send_beat(0,1,"00");
        await_release(6);

        data_pattern <=
            x"77777777777777777777777777777777";

        publish(7,x"40041000",1);
        await_ar(7,x"40041000",1);
        accept_ar;
        send_beat(0,1,"00");
        await_release(7);

        -- CH5 has 385 samples: two full bursts and
        -- another 129 samples that must not be fetched
        -- after the stop request.

        data_pattern <=
            x"12341234123412341234123412341234";

        publish(5,x"40050000",385);

        await_ar(5,x"40050000",16);
        accept_ar;

        for b in 0 to 15 loop
            send_beat(b,16,"00");
        end loop;

        await_ar(5,x"40050100",16);

        assert levels(95 downto 80) = x"0080"
            severity failure;

        -- Request one CH5 sample. Stop immediately
        -- AFTER the real FIFO pop handshake.

        sample_want(5) <= '1';

        for cycle in 1 to 100 loop

            step;

            exit when pop_valid(0) = '1' and
                      pop_channels(2 downto 0) = "101";

        end loop;

        assert pop_valid(0) = '1' and
               pop_ready(0) = '1' and
               pop_channels(2 downto 0) = "101"
            severity failure;

        step;

        assert pop_handshakes = 65 and
               out_valid(0) = '1' and
               out_ready(0) = '1' and
               out_channels(2 downto 0) = "101"
            report "Real accepted pop not observed"
            severity failure;

        -- Model a DAC scheduler that still has
        -- a committed physical operation.

        dac_idle(5) <= '0';
        stop_request(5) <= '1';

        wait for 1 ns;

        assert stop_ready(5) = '1' and
               dac_request(5) = '1' and
               fetch_admit(5) = '0'
            severity failure;

        step;

        stop_request(5) <= '0';
        sample_want(5) <= '0';

        assert stop_busy(5) = '1' and
               response_handshakes = 65 and
               sample_valid(5) = '0' and
               dac_safe(5) = '0' and
               out_valid(0) = '0'
            report "Stopped accepted response not retired"
            severity failure;

        report "REAL_ACCEPTED_POP_STOP_DRAIN_PASS";

        -- CH6 is in the same bank as stopped CH5.
        -- Its sample must still be transferred.

        sample_want(6) <= '1';

        for cycle in 1 to 100 loop

            step;
            exit when sample_valid(6) = '1';

        end loop;

        assert sample_valid(6) = '1' and
               sample_data(111 downto 96) = x"6666" and
               sample_valid(5) = '0' and
               stop_busy(5) = '1'
            report "Same-bank unrelated channel blocked"
            severity failure;

        sample_want(6) <= '0';
        sample_take(6) <= '1';

        step;

        sample_take(6) <= '0';

        assert pop_handshakes = 66 and
               response_handshakes = 66
            severity failure;

        report "REAL_SAME_BANK_CHANNEL_PROGRESS_PASS";

        -- ==================================================
        -- Test 3:
        -- Stop CH7 BEFORE acceptance of its pop.
        -- ==================================================

        sample_want(7) <= '1';

        for cycle in 1 to 100 loop

            step;

            exit when pop_valid(0) = '1' and
                      pop_channels(2 downto 0) = "111";

        end loop;

        assert pop_valid(0) = '1' and
               pop_ready(0) = '1' and
               pop_channels(2 downto 0) = "111" and
               pop_handshakes = 66
            severity failure;

        stop_request(7) <= '1';

        wait for 1 ns;

        assert pop_valid(0) = '0' and
               dac_request(7) = '1' and
               dac_safe(7) = '0'
            report "Unaccepted real FIFO pop not cancelled"
            severity failure;

        step;

        stop_request(7) <= '0';
        sample_want(7) <= '0';

        assert pop_handshakes = 66
            report "Cancelled pop was accepted"
            severity failure;

        for cycle in 1 to 100 loop

            step;
            exit when stop_done(7) = '1';

        end loop;

        assert stop_done(7) = '1' and
               empty_flags(7) = '1' and
               sample_valid(7) = '0' and
               stop_busy(5) = '1' and
               pop_handshakes = 66
            severity failure;

        report "REAL_UNACCEPTED_POP_CANCEL_PASS";
        report "INDEPENDENT_SAME_BANK_CLEANUP_PASS";

        -- CH5 AXI address has remained stalled
        -- throughout the other channel operations.

        assert arvalid = '1' and
               araddr = x"40050100" and
               arlen = x"0F"
            report "Outstanding AXI request corrupted"
            severity failure;

        report "AXI_STABILITY_DURING_DAC_CLEANUP_PASS";

        -- Complete the outstanding second burst.

        accept_ar;

        for b in 0 to 15 loop
            send_beat(b,16,"00");
        end loop;

        await_release(5);

        -- Two bursts of 128 samples minus one accepted pop.

        assert levels(95 downto 80) = x"00FF" and
               remaining(191 downto 160) = x"00000081" and
               stop_busy(5) = '1' and
               clear_valid(0) = '0'
            severity failure;

        report "REAL_DDR_DRAIN_WITH_SAMPLE_INTERFACE_PASS";

        for cycle in 1 to 16 loop

            step;

            assert stop_busy(5) = '1' and
                   stop_done(5) = '0' and
                   dac_safe(5) = '0' and
                   clear_valid(0) = '0' and
                   sample_valid(5) = '0'
                report "Premature completion before DAC idle"
                severity failure;

        end loop;

        report "REAL_INTERFACE_DAC_IDLE_GUARD_PASS";

        -- The scheduler finally acknowledges completion.

        reuse_safe(5) <= '0';
        dac_idle(5) <= '1';

        load_channel <= "00101";
        load_addr <= x"40060000";
        load_samples <= x"00000001";

        for cycle in 1 to 100 loop

            step;
            exit when stop_done(5) = '1';

        end loop;

        assert stop_done(5) = '1' and
               stop_busy(5) = '0' and
               empty_flags(5) = '1' and
               levels(95 downto 80) = x"0000" and
               load_ready = '0'
            report "Automatic cleanup or allocator guard failed"
            severity failure;

        report "REAL_INTERFACE_AUTOMATIC_CLEANUP_PASS";
        report "EXTERNAL_ALLOCATOR_GUARD_PASS";

        step;

        -- ==================================================
        -- Test 4:
        -- Publish a replacement waveform and verify
        -- the first delivered sample is new data.
        -- ==================================================

        reuse_safe(5) <= '1';

        data_pattern <=
            x"ABCDABCDABCDABCDABCDABCDABCDABCD";

        publish(5,x"40060000",1);

        await_ar(5,x"40060000",1);
        accept_ar;
        send_beat(0,1,"00");
        await_release(5);

        sample_want(5) <= '1';

        for cycle in 1 to 100 loop

            step;
            exit when sample_valid(5) = '1';

        end loop;

        assert sample_valid(5) = '1' and
               sample_data(95 downto 80) = x"ABCD"
            report "Stale sample after waveform replacement"
            severity failure;

        assert empty_flags(5) = '1' and
               dac_safe(5) = '0'
            severity failure;

        -- A staged sample prevents channel reuse,
        -- even though its DDR FIFO is empty.

        wait for 1 ns;

        assert load_ready = '0'
            report "Reuse admitted with staged DAC sample"
            severity failure;

        report "STAGED_DAC_SAMPLE_REUSE_GUARD_PASS";
        report "NO_STALE_SAMPLE_AFTER_REAL_CLEANUP_PASS";

        sample_want(5) <= '0';
        sample_take(5) <= '1';

        step;

        sample_take(5) <= '0';

        quiet_bus(64);

        assert sample_valid = x"00000000" and
               empty_flags = x"FFFFFFFF" and
               dac_safe = x"FFFFFFFF" and
               stop_busy = x"00000000" and
               stop_pending = x"00000000" and
               enabled = x"00000000" and
               owner_valid = '0' and
               reader_busy = '0' and
               sample_error = "0000" and
               protocol_error = '0' and
               unpacker_error = '0'
            severity failure;

        assert ar_count = 37 and
               r_count = 67 and
               pop_handshakes = 67 and
               response_handshakes = 67
            report "Final transaction accounting mismatch"
            severity failure;

        assert levels = (levels'range => '0')
            severity failure;

        report "NO_LOST_OR_DUPLICATED_FIFO_RESPONSES_PASS";

        report "TASK66_TOTAL_AXI_REQUESTS=" &
               integer'image(ar_count);

        report "TASK66_TOTAL_AXI_RESPONSE_BEATS=" &
               integer'image(r_count);

        report "TASK66_TOTAL_POP_HANDSHAKES=" &
               integer'image(pop_handshakes);

        report "TASK66_TOTAL_RESPONSE_HANDSHAKES=" &
               integer'image(response_handshakes);

        report "TASK66_PARALLEL_POP_CYCLES=" &
               integer'image(parallel_pop_cycles);

        report "TASK66_PARALLEL_RESPONSE_CYCLES=" &
               integer'image(parallel_response_cycles);

        report "DAC_DDR_FIFO_INTEGRATION_TEST_PASS";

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
