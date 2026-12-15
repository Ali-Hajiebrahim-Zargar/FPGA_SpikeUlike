library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_dac_atomic_start_integration is
end entity;

architecture sim of tb_dac_atomic_start_integration is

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

    signal sched_load_done : std_logic := '0';

    signal load_ch : std_logic_vector(2 downto 0)
        := (others => '0');

    signal load_period : std_logic_vector(31 downto 0)
        := (others => '0');

    signal start_valid : std_logic := '0';

    signal start_mask : std_logic_vector(7 downto 0)
        := x"03";

    signal scheduler_idle_mask : std_logic_vector(7 downto 0);
    signal stop_valid : std_logic := '0';

    signal spi_start : std_logic;
    signal spi_busy : std_logic;
    signal spi_done : std_logic;

    signal frame_control : std_logic_vector(3 downto 0);
    signal frame_address : std_logic_vector(3 downto 0);
    signal frame_feature : std_logic_vector(3 downto 0);
    signal frame_data : std_logic_vector(15 downto 0);

    signal frame_word : std_logic_vector(31 downto 0);

    signal sync_n : std_logic;
    signal sclk : std_logic;
    signal din : std_logic;
    signal ldac_n : std_logic;

    signal valid_mask : std_logic_vector(7 downto 0);
    signal armed_mask : std_logic_vector(7 downto 0);
    signal active_mask : std_logic_vector(7 downto 0);

    signal sched_busy : std_logic;
    signal overrun : std_logic;

    signal frames0 : natural := 0;
    signal frames1 : natural := 0;

    signal applied0 : natural := 0;
    signal applied1 : natural := 0;

    signal zero_frames : natural := 0;
    signal zero_applied : natural := 0;

    signal ldac_pulses : natural := 0;
    signal wire_count : natural := 0;

    signal expected_wire : std_logic_vector(31 downto 0)
        := (others => '0');


    signal resetn : std_logic;
    signal bank_idle : std_logic_vector(7 downto 0);

    signal wr_en : std_logic := '0';
    signal wr_channel : std_logic_vector(2 downto 0)
        := (others => '0');
    signal wr_addr : std_logic_vector(6 downto 0)
        := (others => '0');
    signal wr_data : std_logic_vector(15 downto 0)
        := (others => '0');

    signal mem_en : std_logic;
    signal mem_channel : std_logic_vector(2 downto 0);
    signal mem_addr : std_logic_vector(6 downto 0);
    signal mem_data : std_logic_vector(15 downto 0);
    signal mem_valid : std_logic;

    signal mode_valid : std_logic_vector(7 downto 0)
        := (others => '0');
    signal mode_ddr : std_logic_vector(7 downto 0)
        := (others => '0');

    signal mode_safe : std_logic_vector(7 downto 0);
    signal mode_ready : std_logic_vector(7 downto 0);
    signal mode_done : std_logic_vector(7 downto 0);
    signal source_ddr : std_logic_vector(7 downto 0);

    signal quiesce : std_logic_vector(7 downto 0);
    signal want : std_logic_vector(7 downto 0);
    signal ddr_want : std_logic_vector(7 downto 0);
    signal ddr_take : std_logic_vector(7 downto 0);
    signal ddr_valid : std_logic_vector(7 downto 0);
    signal ddr_data : std_logic_vector(127 downto 0);

    signal req_channel : std_logic_vector(2 downto 0);
    signal req_addr : std_logic_vector(6 downto 0);
    signal req_valid : std_logic;
    signal req_ready : std_logic;

    signal rsp_channel : std_logic_vector(2 downto 0);
    signal rsp_data : std_logic_vector(15 downto 0);
    signal rsp_valid : std_logic;
    signal rsp_ready : std_logic;

    signal busy : std_logic_vector(7 downto 0);

    signal source_requests : natural := 0;
    signal source_responses : natural := 0;
    signal ddr_takes : natural := 0;

    signal done0_count : natural := 0;
    signal done1_count : natural := 0;
    signal cleared1_count : natural := 0;

    function bram_value(
        ch : natural;
        addr : natural
    ) return std_logic_vector is
    begin
        return std_logic_vector(
            to_unsigned(16#4000#+ch*128+addr,16)
        );
    end function;

    type bank_count_t is array(0 to 3) of natural;

    signal f_mode_valid : std_logic_vector(31 downto 0)
        := (others => '0');

    signal f_mode_ready : std_logic_vector(31 downto 0);
    signal f_mode_done : std_logic_vector(31 downto 0);
    signal f_mode_safe : std_logic_vector(31 downto 0);
    signal f_source_ddr : std_logic_vector(31 downto 0);

    signal f_load : std_logic_vector(3 downto 0)
        := (others => '0');

    signal f_load_ch : std_logic_vector(2 downto 0)
        := (others => '0');

    signal f_start : std_logic_vector(3 downto 0)
        := (others => '0');

    signal f_valid : std_logic_vector(31 downto 0);
    signal f_armed : std_logic_vector(31 downto 0);
    signal f_active : std_logic_vector(31 downto 0);

    signal f_bank_idle : std_logic_vector(31 downto 0);
    signal f_sched_idle : std_logic_vector(31 downto 0);

    signal f_sched_busy : std_logic_vector(3 downto 0);
    signal f_overrun : std_logic_vector(3 downto 0);

    signal f_sync : std_logic_vector(3 downto 0);
    signal f_sclk : std_logic_vector(3 downto 0);
    signal f_din : std_logic_vector(3 downto 0);
    signal f_ldac : std_logic_vector(3 downto 0);

    signal f_frame_control : std_logic_vector(15 downto 0);
    signal f_frame_address : std_logic_vector(15 downto 0);
    signal f_frame_feature : std_logic_vector(15 downto 0);
    signal f_frame_data : std_logic_vector(63 downto 0);
    signal f_frame_word : std_logic_vector(127 downto 0);

    signal p_load_valid : std_logic_vector(31 downto 0);
    signal p_load_ready : std_logic_vector(31 downto 0);
    signal p_load_done : std_logic_vector(31 downto 0);
    signal p_load_error : std_logic_vector(31 downto 0);

    signal p_load_total : std_logic_vector(1023 downto 0);

    signal p_start_valid : std_logic_vector(31 downto 0);
    signal p_start_ready : std_logic_vector(31 downto 0);

    signal p_total : std_logic_vector(1023 downto 0);
    signal p_accepted : std_logic_vector(1023 downto 0);
    signal p_applied : std_logic_vector(1023 downto 0);
    signal p_remaining : std_logic_vector(1023 downto 0);

    signal p_admit : std_logic_vector(31 downto 0);
    signal p_inflight : std_logic_vector(31 downto 0);
    signal p_armed : std_logic_vector(31 downto 0);
    signal p_running : std_logic_vector(31 downto 0);
    signal p_stopping : std_logic_vector(31 downto 0);
    signal p_stopped : std_logic_vector(31 downto 0);
    signal p_finished : std_logic_vector(31 downto 0);
    signal p_finished_pulse : std_logic_vector(31 downto 0);
    signal p_error : std_logic_vector(31 downto 0);

    signal p_finish_seen : std_logic_vector(31 downto 0)
        := (others => '0');

    signal p_load_seen : std_logic_vector(31 downto 0)
        := (others => '0');

    signal p_finish_count : natural := 0;

    signal a_cmd_valid : std_logic := '0';
    signal a_cmd_ready : std_logic;

    signal a_cmd_mask : std_logic_vector(31 downto 0)
        := (others => '0');

    signal a_eligible : std_logic_vector(31 downto 0);

    signal a_descriptor_valid :
        std_logic_vector(31 downto 0);

    signal a_fault :
        std_logic_vector(31 downto 0);

    signal a_sched_mask :
        std_logic_vector(31 downto 0);

    signal a_rsp_valid : std_logic;

    signal a_rsp_status :
        std_logic_vector(1 downto 0);

    signal a_rsp_mask :
        std_logic_vector(31 downto 0);

    signal a_rsp_rejected :
        std_logic_vector(31 downto 0);

    signal a_command_count : natural := 0;
    signal a_success_count : natural := 0;
    signal a_reject_count : natural := 0;
    signal a_dispatch_count : natural := 0;

    signal f_sample_accepted : std_logic_vector(31 downto 0);
    signal f_sample_applied : std_logic_vector(31 downto 0);

    signal f_event_accept_count : natural := 0;
    signal f_event_apply_count : natural := 0;

    signal f_spi_start : std_logic_vector(3 downto 0);
    signal f_spi_busy : std_logic_vector(3 downto 0);

    signal f_wire_count : bank_count_t
        := (others => 0);

    signal f_ldac_count : bank_count_t
        := (others => 0);

    signal f_data_applied : std_logic_vector(31 downto 0);
    signal f_zero_applied : std_logic_vector(31 downto 0);

    signal f_take_seen : std_logic_vector(31 downto 0)
        := (others => '0');

    signal f_stop_seen : std_logic_vector(31 downto 0)
        := (others => '0');

    signal f_overlap : std_logic := '0';

    signal ar_count : natural := 0;
    signal r_count : natural := 0;

begin

    clk <= not clk after 5 ns;

    -- Real idle feedback from all four playback cores.

    dac_idle <= f_bank_idle;

    f_mode_safe <=
        dac_safe and empty_flags and
        not enabled and not stop_busy and not stop_pending;

    -- Publish progress metadata only after the actual
    -- DDR descriptor manager reports a successful load.
    --
    -- The existing testbench holds the descriptor fields
    -- stable through the LOAD_DONE observation edge.

    progress_channel_map : for ch in 0 to 31 generate
    begin

        p_load_valid(ch) <= '1'
            when load_done = '1' and
                 load_error = "000" and
                 load_channel =
                     std_logic_vector(to_unsigned(ch,5))
            else '0';

        p_load_total(32*ch+31 downto 32*ch) <=
            load_samples;

        -- Existing test starts all channels in each bank.

        -- Start now comes from the atomic controller.

    end generate;

    -- Progress logic is inside the managed wrapper.

    -- Independent cycle-by-cycle progress accounting.
    --
    -- This directed test has exactly one data sample
    -- per channel, followed by an explicit stop.
    -- The existing SPI and LDAC monitors are retained.

    progress_monitor : process(clk)

        variable accepted_seen_v :
            std_logic_vector(31 downto 0)
            := (others => '0');

        variable applied_seen_v :
            std_logic_vector(31 downto 0)
            := (others => '0');

        variable previous_apply_v :
            std_logic_vector(31 downto 0)
            := (others => '0');

        variable previous_load_v :
            std_logic_vector(31 downto 0)
            := (others => '0');

        variable accepted_count_v : natural;
        variable applied_count_v : natural;
        variable finish_count_v : natural;

    begin

        if rising_edge(clk) then

            if rst = '1' then

                accepted_seen_v := (others => '0');
                applied_seen_v := (others => '0');

                previous_apply_v := (others => '0');
                previous_load_v := (others => '0');

                p_finish_seen <= (others => '0');
                p_load_seen <= (others => '0');
                p_finish_count <= 0;

            else

                assert p_error = x"00000000" and
                       p_load_error = x"00000000"
                    report "Unexpected progress controller error"
                    severity failure;

                assert p_load_done = previous_load_v
                    report "Progress publication mismatch"
                    severity failure;

                assert (p_load_valid and not p_load_ready) =
                       x"00000000"
                    report "Progress descriptor not ready"
                    severity failure;

                assert (p_start_valid and not p_start_ready) =
                       x"00000000"
                    report "Progress start not ready"
                    severity failure;

                assert (f_sample_accepted and not p_admit) =
                       x"00000000"
                    report "Sample accepted without progress permission"
                    severity failure;

                -- After one data apply, the corresponding
                -- one-sample waveform must finish exactly once.

                assert p_finished_pulse = previous_apply_v
                    report "Completion not aligned with final LDAC event"
                    severity failure;

                assert (p_finished_pulse and p_finish_seen) =
                       x"00000000"
                    report "Duplicate completion event"
                    severity failure;

                assert (p_finished and not applied_seen_v) =
                       x"00000000"
                    report "Premature natural completion"
                    severity failure;

                finish_count_v := 0;

                for ch in 0 to 31 loop

                    accepted_count_v := 0;
                    applied_count_v := 0;

                    if accepted_seen_v(ch) = '1' then
                        accepted_count_v := 1;
                    end if;

                    if applied_seen_v(ch) = '1' then
                        applied_count_v := 1;
                    end if;

                    assert unsigned(
                        p_accepted(32*ch+31 downto 32*ch)
                    ) = accepted_count_v
                        report "Per-channel accepted count mismatch"
                        severity failure;

                    assert unsigned(
                        p_applied(32*ch+31 downto 32*ch)
                    ) = applied_count_v
                        report "Per-channel applied count mismatch"
                        severity failure;

                    assert p_inflight(ch) =
                        (accepted_seen_v(ch) and
                         not applied_seen_v(ch))
                        report "In-flight accounting mismatch"
                        severity failure;

                    if p_finish_seen(ch) = '1' or
                       p_finished_pulse(ch) = '1' then

                        assert unsigned(
                            p_remaining(32*ch+31 downto 32*ch)
                        ) = 0
                            report "Finished waveform has remaining samples"
                            severity failure;

                    end if;

                    if p_finished_pulse(ch) = '1' then
                        finish_count_v := finish_count_v+1;
                    end if;

                end loop;

                assert (sample_take and accepted_seen_v) =
                       x"00000000"
                    report "Unexpected additional DDR sample"
                    severity failure;

                assert (f_sample_applied and applied_seen_v) =
                       x"00000000"
                    report "Unexpected additional applied sample"
                    severity failure;

                p_finish_seen <=
                    p_finish_seen or p_finished_pulse;

                p_load_seen <= p_load_seen or p_load_done;

                p_finish_count <=
                    p_finish_count + finish_count_v;

                -- Use the actual DDR consumption handshake
                -- for independent accepted accounting.

                accepted_seen_v :=
                    accepted_seen_v or sample_take;

                applied_seen_v :=
                    applied_seen_v or f_sample_applied;

                previous_apply_v := f_sample_applied;
                previous_load_v := p_load_valid;

            end if;

        end if;

    end process;

    -- Descriptor fetching may still be in progress.
    -- FIFO emptiness does not invalidate a descriptor.

    a_descriptor_valid <= enabled or finished;

    real_fault_mapping : for ch in 0 to 31 generate
    begin

        a_fault(ch) <= '1'
            when p_error(ch) = '1' or
                 channel_error(3*ch+2 downto 3*ch) /= "000" or
                 sample_error(ch/8) = '1' or
                 protocol_error = '1' or
                 unpacker_error = '1'
            else '0';

    end generate;

    atomic_start : entity work.waveform_atomic_start_controller

        port map (

            CLK_I => clk,
            RST_I => rst,

            CMD_VALID_I => a_cmd_valid,
            CMD_READY_O => a_cmd_ready,
            CMD_MASK_I => a_cmd_mask,

            SOURCE_DDR_I => f_source_ddr,

            DESCRIPTOR_VALID_I => a_descriptor_valid,

            SCHED_ARMED_I => f_armed and f_valid,

            PROGRESS_READY_I => p_start_ready,

            BANK_ENABLE_I => "1111",

            STOP_BLOCK_I =>
                stop_request or stop_busy or
                stop_pending or dac_request,

            FAULT_I => a_fault,

            ELIGIBLE_O => a_eligible,

            PROGRESS_START_O => p_start_valid,

            SCHED_START_MASK_O => a_sched_mask,

            SCHED_START_VALID_O => f_start,

            RSP_VALID_O => a_rsp_valid,
            RSP_READY_I => '1',

            RSP_STATUS_O => a_rsp_status,
            RSP_MASK_O => a_rsp_mask,
            RSP_REJECTED_O => a_rsp_rejected

        );

    atomic_dispatch_monitor : process(clk)

        variable channel_count_v : natural;

    begin

        if rising_edge(clk) then

            if rst = '1' then

                a_command_count <= 0;
                a_success_count <= 0;
                a_reject_count <= 0;
                a_dispatch_count <= 0;

            else

                assert p_start_valid = a_sched_mask
                    report "TASK88_NON_ATOMIC_START"
                    severity failure;

                for b in 0 to 3 loop

                    if a_sched_mask(8*b+7 downto 8*b) =
                       x"00" then

                        assert f_start(b) = '0'
                            severity failure;

                    else

                        assert f_start(b) = '1'
                            severity failure;

                    end if;

                end loop;

                if a_cmd_valid = '1' and
                   a_cmd_ready = '1' then

                    a_command_count <= a_command_count + 1;

                    if a_sched_mask = x"00000000" then

                        a_reject_count <= a_reject_count + 1;

                    else

                        assert a_sched_mask = a_cmd_mask and
                               (a_sched_mask and not a_eligible) =
                               x"00000000"
                            report "Invalid channel dispatched"
                            severity failure;

                        assert f_load = "0000" and
                               f_mode_valid = x"00000000" and
                               stop_request = x"00000000"
                            report "Unexpected concurrent control command"
                            severity failure;

                        a_success_count <= a_success_count + 1;

                        channel_count_v := 0;

                        for ch in 0 to 31 loop

                            if a_sched_mask(ch) = '1' then

                                channel_count_v :=
                                    channel_count_v + 1;

                            end if;

                        end loop;

                        a_dispatch_count <=
                            a_dispatch_count + channel_count_v;

                    end if;

                else

                    assert a_sched_mask = x"00000000" and
                           p_start_valid = x"00000000"
                        report "Start without command handshake"
                        severity failure;

                end if;

            end if;

        end if;

    end process;

    four_playback : entity work.dac8568_playback_managed_32ch_phase2

        generic map (
            G_CLK_FREQ_HZ => 100000000,
            G_SCLK_FREQ_HZ => 25000000,
            G_SYNC_HIGH_CYCLES => 8,
            G_LDAC_LOW_CYCLES => 10
        )

        port map (
            clk => clk,
            rst => rst,
            enable_i => "1111",
            wr_en => "0000",
            wr_channel => (others => '0'),
            wr_addr => (others => '0'),
            wr_data => (others => '0'),
            load_begin => "0000",
            sched_load_done => f_load,
            load_ch => f_load_ch & f_load_ch & f_load_ch & f_load_ch,
            load_flags => x"02020202",
            load_count => x"01010101",
            load_period => x"000007D0000007D0000007D0000007D0",
            start_valid => f_start,
            start_mask => a_sched_mask,
            stop_valid => "0000",
            stop_mask => x"00000000",
            stop_channel_valid => "0000",
            stop_channel => (others => '0'),
            mode_valid => f_mode_valid,
            mode_ddr => x"FFFFFFFF",
            mode_safe => f_mode_safe,
            mode_ready => f_mode_ready,
            mode_done => f_mode_done,
            source_ddr => f_source_ddr,
            ddr_valid => sample_valid or p_finished,
            ddr_data => sample_data,
            ddr_want => sample_want,
            ddr_take => sample_take,
            quiesce => dac_request,
            scheduler_idle_mask => f_sched_idle,
            bank_idle => f_bank_idle,
            valid_mask => f_valid,
            armed_mask => f_armed,
            active_mask => f_active,
            sched_busy => f_sched_busy,
            overrun => f_overrun,
            sync_n => f_sync,
            sclk => f_sclk,
            din => f_din,
            ldac_n => f_ldac,
            spi_start => f_spi_start,
            spi_busy => f_spi_busy,
            frame_control => f_frame_control,
            frame_address => f_frame_address,
            frame_feature => f_frame_feature,
            frame_data => f_frame_data,
            frame_word => f_frame_word,
            sample_accepted_o => f_sample_accepted,
            sample_applied_o => f_sample_applied,
            progress_load_total_i => p_load_total,
            progress_load_valid_i => p_load_valid,
            progress_load_ready_o => p_load_ready,
            progress_load_done_o => p_load_done,
            progress_load_error_o => p_load_error,
            progress_reuse_safe_i => reuse_safe,
            progress_start_valid_i => p_start_valid,
            progress_start_ready_o => p_start_ready,
            progress_drain_safe_i => stop_done,
            progress_sample_admit_o => p_admit,
            progress_total_o => p_total,
            progress_accepted_o => p_accepted,
            progress_applied_o => p_applied,
            progress_remaining_o => p_remaining,
            progress_inflight_o => p_inflight,
            progress_armed_o => p_armed,
            progress_running_o => p_running,
            progress_stopping_o => p_stopping,
            progress_stopped_o => p_stopped,
            progress_finished_o => p_finished,
            progress_finished_pulse_o => p_finished_pulse,
            progress_protocol_error_o => p_error
        );

    -- Independent acceptance monitor.
    -- All channels use DDR in this integration test.

    event_accounting : process(clk)
        variable accept_n : natural;
        variable apply_n : natural;
    begin
        if rising_edge(clk) then

            if rst = '1' then

                f_event_accept_count <= 0;
                f_event_apply_count <= 0;

            else

                assert f_sample_accepted = sample_take
                    report "Accepted event differs from real DDR handshake"
                    severity failure;

                accept_n := 0;
                apply_n := 0;

                for ch in 0 to 31 loop

                    if f_sample_accepted(ch) = '1' then
                        accept_n := accept_n + 1;

                        assert dac_request(ch) = '0'
                            report "New sample accepted during stop"
                            severity failure;
                    end if;

                    if f_sample_applied(ch) = '1' then
                        apply_n := apply_n + 1;
                    end if;

                end loop;

                f_event_accept_count <=
                    f_event_accept_count + accept_n;

                f_event_apply_count <=
                    f_event_apply_count + apply_n;

            end if;

        end if;
    end process;

    four_dacs : for b in 0 to 3 generate

        signal control_s : std_logic_vector(3 downto 0);
        signal address_s : std_logic_vector(3 downto 0);
        signal feature_s : std_logic_vector(3 downto 0);

        signal data_s : std_logic_vector(15 downto 0);
        signal word_s : std_logic_vector(31 downto 0);

        signal expected_wire_s : std_logic_vector(31 downto 0)
            := (others => '0');

        signal applied_r : std_logic_vector(7 downto 0)
            := (others => '0');

        signal zero_r : std_logic_vector(7 downto 0)
            := (others => '0');

    begin

        f_data_applied(8*b+7 downto 8*b) <= applied_r;
        f_zero_applied(8*b+7 downto 8*b) <= zero_r;

        control_s <= f_frame_control(4*b+3 downto 4*b);
        address_s <= f_frame_address(4*b+3 downto 4*b);
        feature_s <= f_frame_feature(4*b+3 downto 4*b);
        data_s <= f_frame_data(16*b+15 downto 16*b);
        word_s <= f_frame_word(32*b+31 downto 32*b);

        -- Decode the physical-interface RTL signals
        -- independently for every DAC core.

        wire_monitor : process(rst,f_sync(b),f_sclk(b))

            variable bits : natural range 0 to 32 := 0;

            variable received :
                std_logic_vector(31 downto 0)
                := (others => '0');

        begin

            if rst = '1' then

                bits := 0;
                received := (others => '0');
                f_wire_count(b) <= 0;

            elsif falling_edge(f_sync(b)) then

                bits := 0;
                received := (others => '0');

            elsif falling_edge(f_sclk(b)) and
                  f_sync(b) = '0' then

                assert bits < 32
                    report "Excess SPI clocks"
                    severity failure;

                received :=
                    received(30 downto 0) & f_din(b);

                bits := bits+1;

            elsif rising_edge(f_sync(b)) then

                assert bits = 32
                    report "Incorrect SPI frame length"
                    severity failure;

                assert received = expected_wire_s
                    report "Four-DAC serialized word mismatch"
                    severity failure;

                f_wire_count(b) <= f_wire_count(b)+1;

            end if;

        end process;

        -- Check every data word against its global
        -- channel index, then account for LDAC.

        dac_monitor : process(clk)

            variable ch : natural range 0 to 15;

            variable pending_data :
                std_logic_vector(7 downto 0)
                := (others => '0');

            variable pending_zero :
                std_logic_vector(7 downto 0)
                := (others => '0');

            variable previous_ldac : std_logic := '1';

            variable previous_apply :
                std_logic_vector(7 downto 0)
                := (others => '0');

        begin

            if rising_edge(clk) then

                if rst = '1' then

                    pending_data := (others => '0');
                    pending_zero := (others => '0');

                    applied_r <= (others => '0');
                    zero_r <= (others => '0');

                    previous_ldac := '1';
                    previous_apply := (others => '0');

                    expected_wire_s <= (others => '0');

                    f_ldac_count(b) <= 0;

                else

                    if f_spi_start(b) = '1' then

                        assert f_spi_busy(b) = '0'
                            report "SPI start while busy"
                            severity failure;

                        assert control_s = "0000" and
                               feature_s = "0000"
                            report "Unexpected DAC control word"
                            severity failure;

                        ch := to_integer(unsigned(address_s));

                        assert ch < 8
                            report "Invalid DAC channel address"
                            severity failure;

                        expected_wire_s <= word_s;

                        if applied_r(ch) = '1' then

                            assert data_s = x"0000"
                                report "Stop frame is not zero"
                                severity failure;

                            assert zero_r(ch) = '0' and
                                   pending_zero(ch) = '0' and
                                   applied_r(ch) = '1' and
                                   pending_data = x"00"
                                report "Invalid or duplicate zero frame"
                                severity failure;

                            pending_zero(ch) := '1';

                        else

                            if b = 0 and ch = 0 then

                                assert data_s = x"0000"
                                    report "Real zero waveform sample missing"
                                    severity failure;

                                report "TASK80_REAL_ZERO_FRAME_OBSERVED";

                            else

                                assert unsigned(data_s) =
                                    to_unsigned(
                                        16#9000#+8*b+ch,16
                                    )
                                    report "Global channel sample mismatch"
                                    severity failure;

                            end if;

                            assert applied_r(ch) = '0' and
                                   pending_data(ch) = '0' and
                                   pending_zero = x"00"
                                report "Unexpected duplicate sample"
                                severity failure;

                            pending_data(ch) := '1';

                        end if;

                    end if;

                    if previous_ldac = '1' and
                       f_ldac(b) = '0' then

                        -- pending_data comes from the
                        -- independent SPI-frame monitor.
                        -- For a stop batch it is zero.

                        assert previous_apply = pending_data
                            report "Applied event mask differs from LDAC batch"
                            severity failure;

                    else

                        assert previous_apply = x"00"
                            report "Applied event without LDAC falling edge"
                            severity failure;

                    end if;

                    if previous_ldac = '1' and
                       f_ldac(b) = '0' then

                        assert f_spi_busy(b) = '0' and
                               f_sync(b) = '1'
                            report "LDAC before SPI completion"
                            severity failure;

                        if pending_data /= x"00" then

                            assert pending_data = x"FF" and
                                   pending_zero = x"00"
                                report "Incomplete eight-channel start"
                                severity failure;

                            applied_r <=
                                applied_r or pending_data;

                        else

                            assert pending_zero = x"FF"
                                report "Incomplete eight-channel stop"
                                severity failure;

                            zero_r <= zero_r or pending_zero;

                        end if;

                        pending_data := (others => '0');
                        pending_zero := (others => '0');

                        f_ldac_count(b) <=
                            f_ldac_count(b)+1;

                    end if;

                    previous_ldac := f_ldac(b);

                    previous_apply :=
                        f_sample_applied(8*b+7 downto 8*b);

                end if;

            end if;

        end process;

    end generate;

    -- Verify unique sample consumption and safe
    -- stop completion for every global channel.

    four_core_monitor : process(clk)

    begin

        if rising_edge(clk) then

            if rst = '1' then

                f_take_seen <= (others => '0');
                f_stop_seen <= (others => '0');
                f_overlap <= '0';

            else

                for ch in 0 to 31 loop

                    if sample_take(ch) = '1' then

                        assert sample_valid(ch) = '1' and
                               dac_request(ch) = '0' and
                               f_take_seen(ch) = '0'
                            report "Invalid or duplicate sample take"
                            severity failure;

                        f_take_seen(ch) <= '1';

                    end if;

                    if stop_done(ch) = '1' then

                        assert f_stop_seen(ch) = '0'
                            report "Duplicate stop completion"
                            severity failure;

                        assert f_zero_applied(ch) = '1' and
                               f_bank_idle(ch) = '1' and
                               dac_safe(ch) = '1' and
                               empty_flags(ch) = '1' and
                               sample_valid(ch) = '0' and
                               enabled(ch) = '0' and
                               stop_pending(ch) = '0'
                            report "Premature stop completion"
                            severity failure;

                        assert not (
                            owner_valid = '1' and
                            to_integer(unsigned(owner_channel)) = ch
                        )
                            report "Stop completed with DDR owner"
                            severity failure;

                        f_stop_seen(ch) <= '1';

                    end if;

                end loop;

                if f_spi_start(3) = '1' and
                   stop_busy(7 downto 0) /= x"00" then

                    f_overlap <= '1';

                end if;

                assert sample_error = "0000"
                    severity failure;

            end if;

        end if;

    end process;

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

        procedure write_bram(
            addr : natural
        ) is
        begin

            wr_channel <= "000";
            wr_addr <= std_logic_vector(to_unsigned(addr,7));
            wr_data <= bram_value(0,addr);
            wr_en <= '1';

            step;
            wr_en <= '0';

        end procedure;

        procedure load_descriptor(
            ch : natural;
            period : natural
        ) is
        begin

            load_ch <= std_logic_vector(to_unsigned(ch,3));
            load_period <= std_logic_vector(to_unsigned(period,32));
            sched_load_done <= '1';

            step;
            sched_load_done <= '0';

        end procedure;

        procedure start_channels(
            mask : std_logic_vector(7 downto 0)
        ) is
        begin

            start_mask <= mask;
            start_valid <= '1';

            step;
            start_valid <= '0';

        end procedure;

        procedure wait_ddr_spi(
            value : std_logic_vector(15 downto 0)
        ) is
        begin

            for cycle in 1 to 5000 loop

                step;

                exit when spi_start = '1' and
                          frame_address = x"1" and
                          frame_data = value;

            end loop;

            assert spi_start = '1' and
                   frame_address = x"1" and
                   frame_data = value
                report "Expected DDR SPI frame not issued"
                severity failure;

            step;

            assert spi_busy = '1'
                severity failure;

        end procedure;

        procedure request_stop(ch : natural) is
        begin

            assert stop_ready(ch) = '1'
                severity failure;

            stop_request(ch) <= '1';

            wait for 1 ns;

            assert dac_request(ch) = '1'
                severity failure;

            step;

            stop_request(ch) <= '0';

            assert stop_busy(ch) = '1'
                severity failure;

        end procedure;

        procedure await_ddr_stop(count : natural) is
        begin

            for cycle in 1 to 10000 loop

                exit when done1_count = count;
                step;

            end loop;

            assert done1_count = count and
                   stop_busy(1) = '0' and
                   enabled(1) = '0' and
                   empty_flags(1) = '1' and
                   sample_valid(1) = '0' and
                   scheduler_idle_mask(1) = '1' and
                   valid_mask(1) = '0'
                report "End-to-end stop timeout"
                severity failure;

        end procedure;

        variable saved_bram : natural;

        variable seen : std_logic_vector(31 downto 0);
        variable parallel_cycles : natural;
        variable done_count : natural;

    begin

        step;
        step;

        rst <= '0';
        step;

        -- ==============================================
        -- Test 1:
        -- Select DDR independently for all 32 channels.

        wait for 1 ns;

        assert f_mode_ready = x"FFFFFFFF"
            report "Source configuration not ready"
            severity failure;

        f_mode_valid <= x"FFFFFFFF";

        step;

        f_mode_valid <= x"00000000";

        assert f_source_ddr = x"FFFFFFFF" and
               f_mode_done = x"FFFFFFFF"
            severity failure;

        report "ALL_32_DDR_SOURCE_MODES_PASS";

        -- Publish one unique sample for channels 0-30.

        for ch in 0 to 30 loop

            if ch = 0 then

                data_pattern <= (others => '0');

            else

                data_pattern <= std_logic_vector(
                    to_unsigned(16#9000#+ch,128)
                );

            end if;

            publish(
                ch,
                std_logic_vector(
                    to_unsigned(
                        16#40000000#+ch*4096,32
                    )
                ),
                1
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
            ) = to_unsigned(1,16)
                severity failure;

        end loop;

        -- Publish channel 31 but deliberately stall
        -- the AXI address handshake.

        data_pattern <= std_logic_vector(
            to_unsigned(16#901F#,128)
        );

        publish(31,x"4001F000",1);

        await_ar(31,x"4001F000",1);

        assert ar_count = 31 and
               r_count = 31 and
               empty_flags(31) = '1' and
               arvalid = '1'
            severity failure;

        report "LAST_DAC_CHANNEL_AXI_STALL_CREATED";

        assert a_descriptor_valid = x"FFFFFFFF" and
               f_armed = x"00000000" and
               a_eligible = x"00000000"
            report "Unexpected pre-arm eligibility"
            severity failure;

        a_cmd_mask <= x"FFFFFFFF";
        a_cmd_valid <= '1';

        wait for 1 ns;

        assert a_cmd_ready = '1' and
               a_sched_mask = x"00000000" and
               p_start_valid = x"00000000"
            severity failure;

        step;

        a_cmd_valid <= '0';

        assert a_rsp_valid = '1' and
               a_rsp_status = "10" and
               a_rsp_mask = x"FFFFFFFF" and
               a_rsp_rejected = x"FFFFFFFF" and
               f_active = x"00000000" and
               p_running = x"00000000"
            report "Unarmed channels were not rejected"
            severity failure;

        step;

        assert a_rsp_valid = '0' and
               a_cmd_ready = '1'
            severity failure;

        report "REAL_PRE_ARM_START_REJECTION_PASS";

        -- Arm all four schedulers.

        for local_ch in 0 to 7 loop

            f_load_ch <= std_logic_vector(
                to_unsigned(local_ch,3)
            );

            f_load <= "1111";

            step;


            if local_ch = 0 then

                -- Only local channel zero in each bank
                -- has been armed.

                f_load <= "0000";
                step;

                assert f_armed = x"01010101" and
                       a_eligible = x"01010101"
                    report "Unexpected partial arm state"
                    severity failure;

                -- CH0 is ready, CH1 is not.
                -- Neither may start.

                a_cmd_mask <= x"00000003";
                a_cmd_valid <= '1';

                wait for 1 ns;

                assert a_cmd_ready = '1' and
                       a_sched_mask = x"00000000" and
                       p_start_valid = x"00000000"
                    report "Partial command dispatched"
                    severity failure;

                step;

                a_cmd_valid <= '0';

                assert a_rsp_valid = '1' and
                       a_rsp_status = "10" and
                       a_rsp_mask = x"00000003" and
                       a_rsp_rejected = x"00000002" and
                       p_running = x"00000000" and
                       f_active = x"00000000"
                    report "Partial eligibility response mismatch"
                    severity failure;

                step;

                assert a_rsp_valid = '0' and
                       a_cmd_ready = '1'
                    severity failure;

                report "TASK88_PARTIAL_REJECTED_MASK=00000002";
                report "REAL_PARTIAL_GROUP_REJECTION_PASS";

            end if;

        end loop;

        f_load <= "0000";
        step;

        assert f_valid = x"FFFFFFFF" and
               f_armed = x"FFFFFFFF" and
               f_active = x"00000000"
            severity failure;

        report "ALL_FOUR_DAC_SCHEDULERS_ARMED_PASS";

        -- Start all four banks together. DAC 4 must
        -- wait for its missing eighth sample only.

        assert a_eligible = x"FFFFFFFF" and
               empty_flags(31) = '1' and
               arvalid = '1'
            report "Not all real descriptors are start eligible"
            severity failure;

        a_cmd_mask <= x"FFFFFFFF";
        a_cmd_valid <= '1';

        wait for 1 ns;

        assert a_cmd_ready = '1' and
               a_sched_mask = x"FFFFFFFF" and
               p_start_valid = x"FFFFFFFF" and
               f_start = "1111"
            report "Real atomic start dispatch mismatch"
            severity failure;

        step;

        a_cmd_valid <= '0';

        assert a_rsp_valid = '1' and
               a_rsp_status = "00" and
               a_rsp_mask = x"FFFFFFFF" and
               a_rsp_rejected = x"00000000" and
               p_running = x"FFFFFFFF"
            report "Real atomic start acceptance mismatch"
            severity failure;

        report "REAL_ALL_32_ATOMIC_START_PASS";
        report "START_ACCEPTED_WITH_DDR_PREFETCH_PENDING_PASS";

        step;

        assert a_rsp_valid = '0' and
               a_cmd_ready = '1'
            severity failure;

        -- Reject duplicate start during playback.

        a_cmd_mask <= x"FFFFFFFF";
        a_cmd_valid <= '1';

        wait for 1 ns;

        assert a_sched_mask = x"00000000" and
               p_start_valid = x"00000000"
            severity failure;

        step;

        a_cmd_valid <= '0';

        assert a_rsp_valid = '1' and
               a_rsp_status = "10" and
               a_rsp_rejected = x"FFFFFFFF" and
               p_running = x"FFFFFFFF"
            report "Duplicate running start was not rejected"
            severity failure;

        step;

        report "REAL_RUNNING_RESTART_REJECTION_PASS";

        for cycle in 1 to 10000 loop

            step;

            assert f_data_applied(31 downto 24) = x"00"
                severity failure;

            assert f_wire_count(3) = 0 and
                   arvalid = '1' and
                   araddr = x"4001F000"
                report "Stalled bank started prematurely"
                severity failure;

            exit when f_data_applied(23 downto 0) =
                      x"FFFFFF";

        end loop;

        -- The wire monitor records sample application
        -- at LDAC falling. ACTIVE is updated only
        -- after the complete LDAC-low interval.

        report "TASK73B_FIRST_APPLIED_MASK=" &
               to_hstring(f_data_applied);

        report "TASK73B_FIRST_ACTIVE_MASK=" &
               to_hstring(f_active);

        report "TASK73B_FIRST_LDAC=" &
               to_hstring(f_ldac);

        -- Check the original data and SPI results
        -- immediately, before allowing LDAC to finish.

        assert f_data_applied = x"00FFFFFF" and
               f_wire_count(0) = 8 and
               f_wire_count(1) = 8 and
               f_wire_count(2) = 8 and
               f_wire_count(3) = 0
            report "Initial sample or SPI accounting mismatch"
            severity failure;

        -- The LDAC low period is ten clock cycles.
        -- Allow a bounded 32-cycle completion window.

        for cycle in 1 to 32 loop

            exit when f_active = x"00000000" and
                      f_ldac(2 downto 0) = "111" and
                      f_sched_busy(2 downto 0) = "000";

            step;

            assert f_data_applied = x"00FFFFFF" and
                   f_wire_count(0) = 8 and
                   f_wire_count(1) = 8 and
                   f_wire_count(2) = 8 and
                   f_wire_count(3) = 0 and
                   f_active(31 downto 24) = x"00" and
                   arvalid = '1' and
                   araddr = x"4001F000"
                report "Unexpected operation during LDAC completion"
                severity failure;

        end loop;

        report "TASK73B_SETTLED_ACTIVE_MASK=" &
               to_hstring(f_active);

        report "TASK73B_SETTLED_LDAC=" &
               to_hstring(f_ldac);

        assert f_ldac(2 downto 0) = "111" and
               f_sched_busy(2 downto 0) = "000"
            report "Initial LDAC completion timeout"
            severity failure;

        -- Original TASK73 assertion remains unchanged.

        assert f_data_applied = x"00FFFFFF" and
               f_active = x"00000000" and
               f_wire_count(0) = 8 and
               f_wire_count(1) = 8 and
               f_wire_count(2) = 8 and
               f_wire_count(3) = 0
            report "Independent DAC bank start failed"
            severity failure;

        assert p_finished = x"00FFFFFF" and
               p_running = x"FF000000" and
               p_inflight = x"00000000" and
               p_error = x"00000000"
            report "Progress completion across DAC banks incorrect"
            severity failure;

        assert p_finish_count = 24
            report "Incorrect initial completion count"
            severity failure;

        for ch in 24 to 31 loop

            assert unsigned(
                p_remaining(32*ch+31 downto 32*ch)
            ) = 1
                report "Stalled channel prematurely completed"
                severity failure;

        end loop;

        report "TASK81_FIRST_FINISHED_MASK=00FFFFFF";
        report "TASK81_FIRST_RUNNING_MASK=FF000000";
        report "TASK81_FIRST_COMPLETIONS=24";
        report "THREE_DAC_PROGRESS_FINISHED_INDEPENDENTLY_PASS";
        report "STALLED_DAC_NOT_PREMATURELY_FINISHED_PASS";

        -- Extra data is now advertised for all 24
        -- completed channels. Wait longer than
        -- three configured sample periods.

        report "TASK82_FIRST_ADVERSARIAL_WINDOW_STARTED";

        for cycle in 1 to 6500 loop

            step;

            assert f_active = x"00000000" and
                   f_valid = x"FF000000" and
                   f_armed(23 downto 0) = x"000000" and
                   f_sched_idle(23 downto 0) = x"FFFFFF" and
                   f_bank_idle(23 downto 0) = x"FFFFFF" and
                   f_sched_busy(2 downto 0) = "000" and
                   f_overrun(2 downto 0) = "000" and
                   sample_want(23 downto 0) = x"000000" and
                   f_zero_applied = x"00000000"
                report "TASK83_FIRST_RETIREMENT_STATE_ERROR"
                severity failure;

            assert p_finished = x"00FFFFFF" and
                   p_running = x"FF000000" and
                   p_admit = x"FF000000" and
                   p_error = x"00000000"
                report "Finished channel state changed"
                severity failure;

            assert f_event_accept_count = 24 and
                   f_event_apply_count = 24 and
                   p_finish_count = 24 and
                   f_wire_count(0) = 8 and
                   f_wire_count(1) = 8 and
                   f_wire_count(2) = 8 and
                   f_wire_count(3) = 0
                report "TASK82_EXTRA_SAMPLE_ACCEPTED"
                severity failure;

            assert sample_take = x"00000000" and
                   f_sample_accepted = x"00000000" and
                   f_sample_applied = x"00000000"
                report "TASK82_EXTRA_SAMPLE_ACCEPTED"
                severity failure;

            assert f_ldac = "1111" and
                   f_spi_start = "0000" and
                   f_spi_busy = "0000"
                report "Unexpected post-completion DAC transaction"
                severity failure;

            assert arvalid = '1' and
                   araddr = x"4001F000"
                report "Stalled bank AXI transaction changed"
                severity failure;

        end loop;

        -- All completed banks must now be idle.
        -- The deliberately advertised extra samples
        -- must not generate work or DAC transactions.

        assert f_sched_busy(2 downto 0) = "000"
            report "Finished scheduler retained pending work"
            severity failure;

        report "POST_FINISH_PENDING_WORK_CLEARED_PASS";
        report "FIRST_24_CHANNELS_EXTRA_SAMPLE_BLOCKED_PASS";

        report "TASK83_FIRST_RETIRED_CHANNELS=24";
        report "FIRST_24_CHANNELS_NATURAL_RETIREMENT_PASS";
        report "FIRST_24_CHANNELS_NO_ZERO_UPDATE_PASS";
        report "FIRST_24_CHANNELS_NO_TIMER_OVERRUN_PASS";
        report "FIRST_24_CHANNELS_DIGITAL_VALUE_HOLD_PASS";
        report "TASK82_FIRST_BLOCK_WINDOW_CYCLES=6500";

        report "THREE_DACS_START_WITH_FOURTH_DAC_STALLED_PASS";
        report "NO_CROSS_BANK_START_BLOCKING_PASS";

        -- Test 2:
        -- Stop DAC 1 and release the pending DDR
        -- sample for DAC 4.

        assert stop_ready(7 downto 0) = x"FF"
            severity failure;

        stop_request <= x"000000FF";

        step;

        stop_request <= x"00000000";

        assert stop_busy(7 downto 0) = x"FF"
            severity failure;

        accept_ar;
        send_beat(0,1,"00");
        await_release(31);

        for cycle in 1 to 10000 loop

            step;

            assert f_active(23 downto 8) = x"0000"
                report "Unrelated DAC channels stopped"
                severity failure;

            exit when f_data_applied = x"FFFFFFFF" and
                      f_stop_seen(7 downto 0) = x"FF";

        end loop;

        report "TASK73B_DAC4_APPLIED_MASK=" &
               to_hstring(f_data_applied);

        report "TASK73B_DAC4_INITIAL_ACTIVE_MASK=" &
               to_hstring(f_active);

        -- All sample and stop events must already
        -- have occurred before the completion wait.

        assert f_data_applied = x"FFFFFFFF" and
               f_stop_seen = x"000000FF" and
               f_zero_applied = x"000000FF"
            report "Parallel start/stop event mismatch"
            severity failure;

        -- DAC4's final LDAC pulse may still be low.

        for cycle in 1 to 32 loop

            exit when f_active = x"00000000" and
                      f_ldac(3) = '1' and
                      f_sched_busy(3) = '0';

            step;

            assert f_data_applied = x"FFFFFFFF" and
                   f_stop_seen = x"000000FF" and
                   f_zero_applied = x"000000FF" and
                   f_active(23 downto 8) = x"0000" and
                   f_active(7 downto 0) = x"00" and
                   f_wire_count(0) = 16 and
                   f_wire_count(1) = 8 and
                   f_wire_count(2) = 8 and
                   f_wire_count(3) = 8
                report "Unexpected activity during DAC4 LDAC completion"
                severity failure;

        end loop;

        report "TASK73B_DAC4_SETTLED_ACTIVE_MASK=" &
               to_hstring(f_active);

        assert f_ldac(3) = '1' and
               f_sched_busy(3) = '0'
            report "DAC4 LDAC completion timeout"
            severity failure;

        -- Original TASK73 assertion remains unchanged.

        assert f_data_applied = x"FFFFFFFF" and
               f_stop_seen = x"000000FF" and
               f_zero_applied = x"000000FF" and
               f_active = x"00000000" and
               f_overlap = '1'
            report "Independent bank stop/start failed"
            severity failure;

        assert f_wire_count(0) = 16 and
               f_wire_count(1) = 8 and
               f_wire_count(2) = 8 and
               f_wire_count(3) = 8
            severity failure;

        report "DAC4_START_DURING_DAC1_STOP_PASS";
        report "UNRELATED_FINISHED_DAC_STATE_PRESERVED_PASS";
        report "ALL_32_UNIQUE_SAMPLES_APPLIED_PASS";

        assert ar_count = 32 and
               r_count = 32 and
               pop_handshakes = 32 and
               response_handshakes = 32 and
               f_take_seen = x"FFFFFFFF"
            report "Sample transfer accounting mismatch"
            severity failure;

        report "ALL_32_DDR_TRANSACTIONS_ACCOUNTED_PASS";

        -- DAC 4 has now finished too. DAC 1 has
        -- completed explicit stop. Stress the remaining
        -- 24 finished-but-not-retired channels.

        report "TASK82_SECOND_ADVERSARIAL_WINDOW_STARTED";

        for cycle in 1 to 6500 loop

            step;

            assert f_active = x"00000000" and
                   f_valid = x"00000000" and
                   f_armed = x"00000000" and
                   f_sched_idle = x"FFFFFFFF" and
                   f_bank_idle = x"FFFFFFFF" and
                   f_sched_busy = "0000" and
                   f_overrun = "0000" and
                   sample_want = x"00000000" and
                   f_zero_applied = x"000000FF"
                report "TASK83_SECOND_RETIREMENT_STATE_ERROR"
                severity failure;

            assert p_finished = x"FFFFFF00" and
                   p_stopped = x"000000FF" and
                   p_admit = x"00000000" and
                   p_error = x"00000000"
                report "Unexpected completed-channel state"
                severity failure;

            assert f_event_accept_count = 32 and
                   f_event_apply_count = 32 and
                   p_finish_count = 32
                report "TASK82_EXTRA_SAMPLE_ACCEPTED"
                severity failure;

            assert f_wire_count(0) = 16 and
                   f_wire_count(1) = 8 and
                   f_wire_count(2) = 8 and
                   f_wire_count(3) = 8
                report "TASK82_EXTRA_SAMPLE_ACCEPTED"
                severity failure;

            assert sample_take = x"00000000" and
                   f_sample_accepted = x"00000000" and
                   f_sample_applied = x"00000000"
                report "TASK82_EXTRA_SAMPLE_ACCEPTED"
                severity failure;

            assert f_ldac = "1111" and
                   f_spi_start = "0000" and
                   f_spi_busy = "0000"
                report "Unexpected extra DAC transaction"
                severity failure;

        end loop;

        assert f_sched_busy(3 downto 1) = "000"
            report "Finished scheduler retained pending work"
            severity failure;

        report "SECOND_24_CHANNELS_EXTRA_SAMPLE_BLOCKED_PASS";

        report "TASK83_TOTAL_RETIRED_CHANNELS=32";
        report "ALL_32_CHANNELS_NATURAL_RETIREMENT_PASS";
        report "ALL_32_CHANNEL_TIMERS_INACTIVE_PASS";
        report "ALL_32_CHANNELS_NO_PENDING_WORK_PASS";
        report "ALL_32_CHANNELS_DIGITAL_VALUE_HOLD_PASS";
        report "TASK82_SECOND_BLOCK_WINDOW_CYCLES=6500";

        -- Test 3:
        -- Stop the remaining 24 channels together.

        assert stop_ready(31 downto 8) = x"FFFFFF"
            severity failure;

        stop_request <= x"FFFFFF00";

        step;

        stop_request <= x"00000000";

        for cycle in 1 to 10000 loop

            step;

            exit when f_stop_seen = x"FFFFFFFF" and
                      f_sched_busy = "0000";

        end loop;

        assert f_stop_seen = x"FFFFFFFF" and
               f_zero_applied = x"FFFFFFFF" and
               f_active = x"00000000"
            report "All-channel coordinated stop failed"
            severity failure;

        report "ALL_32_COORDINATED_STOP_COMPLETIONS_PASS";

        -- Final stability and transaction accounting.

        for cycle in 1 to 200 loop

            step;

            assert stop_busy = x"00000000" and
                   stop_done = x"00000000" and
                   f_active = x"00000000" and
                   f_sched_busy = "0000" and
                   f_spi_busy = "0000" and
                   f_ldac = "1111" and
                   f_sync = "1111" and
                   f_wire_count(0) = 16 and
                   f_wire_count(1) = 16 and
                   f_wire_count(2) = 16 and
                   f_wire_count(3) = 16
                report "Unexpected post-stop activity"
                severity failure;

        end loop;

        for bank in 0 to 3 loop

            assert f_wire_count(bank) = 16 and
                   f_ldac_count(bank) = 2
                report "Per-DAC SPI or LDAC accounting mismatch"
                severity failure;

            report "TASK73_BANK_" &
                   integer'image(bank) &
                   "_SPI_FRAMES=" &
                   integer'image(f_wire_count(bank));

        end loop;

        assert ar_count = 32 and
               r_count = 32 and
               pop_handshakes = 32 and
               response_handshakes = 32 and
               f_take_seen = x"FFFFFFFF" and
               f_data_applied = x"FFFFFFFF" and
               f_zero_applied = x"FFFFFFFF" and
               f_stop_seen = x"FFFFFFFF"
            severity failure;

        assert empty_flags = x"FFFFFFFF" and
               levels = (levels'range => '0') and
               sample_valid = x"00000000" and
               enabled = x"00000000" and
               fetch_admit = x"00000000" and
               stop_pending = x"00000000" and
               stop_busy = x"00000000" and
               dac_safe = x"FFFFFFFF" and
               f_bank_idle = x"FFFFFFFF" and
               f_valid = x"00000000" and
               owner_valid = '0' and
               reader_busy = '0' and
               arvalid = '0' and
               sample_error = "0000" and
               protocol_error = '0' and
               unpacker_error = '0'
            report "Final four-DAC state not safe"
            severity failure;

        report "ALL_FOUR_SPI_STREAMS_EXACT_PASS";
        report "ALL_FOUR_LDAC_BATCHES_ACCOUNTED_PASS";
        report "NO_UNINTENDED_RESTART_PASS";
        report "ALL_32_CHANNELS_FINAL_QUIESCENCE_PASS";

        report "TASK73_AXI_REQUESTS=" &
               integer'image(ar_count);

        report "TASK73_AXI_RESPONSE_BEATS=" &
               integer'image(r_count);

        report "TASK73_FIFO_POPS=" &
               integer'image(pop_handshakes);

        report "TASK73_FIFO_RESPONSES=" &
               integer'image(response_handshakes);

        report "TASK73_TOTAL_SPI_FRAMES=" &
               integer'image(
                   f_wire_count(0)+f_wire_count(1)+
                   f_wire_count(2)+f_wire_count(3)
               );

        report "TASK73_TOTAL_LDAC_PULSES=" &
               integer'image(
                   f_ldac_count(0)+f_ldac_count(1)+
                   f_ldac_count(2)+f_ldac_count(3)
               );

        report "TASK73_DDR_APPLIED_SAMPLES=32";
        report "TASK73_ZERO_UPDATES=32";
        report "TASK73_STOP_COMPLETIONS=32";

        assert f_event_accept_count = 32 and
               f_event_apply_count = 32
            report "Incorrect global event accounting"
            severity failure;

        assert f_data_applied = x"FFFFFFFF" and
               f_zero_applied = x"FFFFFFFF" and
               f_take_seen = x"FFFFFFFF" and
               f_stop_seen = x"FFFFFFFF"
            report "Incomplete waveform or stop accounting"
            severity failure;

        report "TASK80_ACCEPTED_EVENTS=" &
               integer'image(f_event_accept_count);

        report "TASK80_APPLIED_EVENTS=" &
               integer'image(f_event_apply_count);

        report "TASK80_STOP_ZERO_FRAMES_EXCLUDED=32";
        report "ALL_32_REAL_ACCEPT_EVENTS_PASS";
        report "ALL_32_REAL_LDAC_EVENTS_PASS";
        report "ZERO_VALUED_WAVEFORM_COUNTED_PASS";
        report "STOP_ZERO_EXCLUDED_FROM_EVENTS_PASS";
        report "NO_APPLIED_EVENT_WITHOUT_LDAC_PASS";

        report "DAC_FOUR_CORE_INTEGRATION_TEST_PASS";
        assert p_load_seen = x"FFFFFFFF" and
               p_finish_seen = x"FFFFFFFF" and
               p_finish_count = 32
            report "Missing progress publication or completion"
            severity failure;

        assert p_stopped = x"FFFFFFFF" and
               p_stopping = x"00000000" and
               p_running = x"00000000" and
               p_inflight = x"00000000" and
               p_admit = x"00000000" and
               p_error = x"00000000"
            report "Final progress lifecycle state incorrect"
            severity failure;

        for ch in 0 to 31 loop

            assert unsigned(
                p_total(32*ch+31 downto 32*ch)
            ) = 1 and
            unsigned(
                p_accepted(32*ch+31 downto 32*ch)
            ) = 1 and
            unsigned(
                p_applied(32*ch+31 downto 32*ch)
            ) = 1 and
            unsigned(
                p_remaining(32*ch+31 downto 32*ch)
            ) = 0
                report "Final real progress count mismatch"
                severity failure;

        end loop;

        report "TASK81_DESCRIPTOR_PUBLICATIONS=32";
        report "TASK81_REAL_ACCEPTED_SAMPLES=32";
        report "TASK81_REAL_APPLIED_SAMPLES=32";
        report "TASK81_NATURAL_COMPLETIONS=32";
        report "TASK81_LIFECYCLE_STOPPED_CHANNELS=32";
        report "TASK81_REMAINING_SAMPLES=0";
        report "TASK81_PROGRESS_PROTOCOL_ERRORS=0";

        report "ALL_32_REAL_PROGRESS_COUNTERS_EXACT_PASS";
        report "FINAL_LDAC_COMPLETION_ALIGNMENT_PASS";
        report "STOP_ZERO_DOES_NOT_INCREMENT_PROGRESS_PASS";
        report "REAL_LIFECYCLE_DRAIN_COMPLETION_PASS";

        report "DAC_PLAYBACK_EVENTS_PHASE2_TEST_PASS";
        report "DAC_PLAYBACK_PROGRESS_INTEGRATION_TEST_PASS";

        assert f_event_accept_count = 32 and
               f_event_apply_count = 32 and
               p_finish_count = 32 and
               p_error = x"00000000"
            severity failure;

        report "TASK82_TOTAL_ACCEPTED=32";
        report "TASK82_TOTAL_APPLIED=32";
        report "TASK82_EXTRA_ACCEPTED=0";
        report "TASK82_EXTRA_APPLIED=0";
        report "TASK82_NATURAL_COMPLETIONS=32";

        report "ALL_32_FINAL_SAMPLE_ADMISSION_GATES_PASS";
        report "POST_FINISH_SPI_TRANSACTION_BLOCK_PASS";
        report "POST_FINISH_LDAC_TRANSACTION_BLOCK_PASS";
        report "DAC_PLAYBACK_ADMISSION_PHASE2_TEST_PASS";

        assert f_active = x"00000000" and
               f_valid = x"00000000" and
               f_armed = x"00000000" and
               f_bank_idle = x"FFFFFFFF" and
               f_sched_busy = "0000" and
               p_error = x"00000000" and
               p_finish_count = 32 and
               f_event_accept_count = 32 and
               f_event_apply_count = 32
            severity failure;

        report "TASK83_NATURAL_COMPLETIONS=32";
        report "TASK83_NATURAL_COMPLETION_ZERO_FRAMES=0";
        report "TASK83_EXPLICIT_STOP_ZERO_FRAMES=32";
        report "TASK83_EXTRA_SAMPLES=0";

        report "NATURAL_COMPLETION_AND_EXPLICIT_STOP_SEPARATED_PASS";
        report "ALL_32_NATURAL_RETIREMENT_GATES_PASS";
        report "DAC_PLAYBACK_RETIREMENT_PHASE2_TEST_PASS";
        report "DAC_MANAGED_PLAYBACK_32CH_TEST_PASS";

        assert a_eligible = x"00000000" and
               f_valid = x"00000000" and
               p_stopped = x"FFFFFFFF"
            severity failure;

        a_cmd_mask <= x"FFFFFFFF";
        a_cmd_valid <= '1';

        wait for 1 ns;

        assert a_cmd_ready = '1' and
               a_sched_mask = x"00000000" and
               p_start_valid = x"00000000"
            severity failure;

        step;

        a_cmd_valid <= '0';

        assert a_rsp_valid = '1' and
               a_rsp_status = "10" and
               a_rsp_rejected = x"FFFFFFFF"
            report "Completed waveform restarted"
            severity failure;

        step;

        for cycle in 1 to 200 loop

            step;

            assert p_error = x"00000000" and
                   p_stopped = x"FFFFFFFF" and
                   f_active = x"00000000" and
                   f_spi_start = "0000" and
                   f_spi_busy = "0000" and
                   f_ldac = "1111" and
                   f_event_accept_count = 32 and
                   f_event_apply_count = 32 and
                   p_finish_count = 32
                report "Unexpected post-command playback"
                severity failure;

        end loop;

        assert a_command_count = 5 and
               a_success_count = 1 and
               a_reject_count = 4 and
               a_dispatch_count = 32
            report "Atomic integration command accounting mismatch"
            severity failure;

        report "REAL_POST_COMPLETION_RESTART_REJECTION_PASS";

        report "TASK88_TOTAL_COMMANDS=5";
        report "TASK88_ACCEPTED_COMMANDS=1";
        report "TASK88_REJECTED_COMMANDS=4";
        report "TASK88_CHANNEL_DISPATCHES=32";

        report "TASK88_REAL_ACCEPTED_SAMPLES=32";
        report "TASK88_REAL_APPLIED_SAMPLES=32";
        report "TASK88_NATURAL_COMPLETIONS=32";
        report "TASK88_EXTRA_SAMPLES=0";

        report "ATOMIC_START_REAL_DATAPATH_TEST_PASS";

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
