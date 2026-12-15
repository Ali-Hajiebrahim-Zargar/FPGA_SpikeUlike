library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity waveform_dac_subsystem_phase2 is
    port (
        clk : in std_logic;
        rst : in std_logic;
        load_channel : in std_logic_vector(4 downto 0);
        load_addr : in std_logic_vector(31 downto 0);
        load_samples : in std_logic_vector(31 downto 0);
        load_valid : in std_logic;
        load_ready : out std_logic;
        load_done : out std_logic;
        load_error : out std_logic_vector(2 downto 0);
        reuse_safe : in std_logic_vector(31 downto 0);
        M_AXI_ARID : out std_logic_vector(0 downto 0);
        M_AXI_ARADDR : out std_logic_vector(31 downto 0);
        M_AXI_ARLEN : out std_logic_vector(7 downto 0);
        M_AXI_ARSIZE : out std_logic_vector(2 downto 0);
        M_AXI_ARBURST : out std_logic_vector(1 downto 0);
        M_AXI_ARLOCK : out std_logic;
        M_AXI_ARCACHE : out std_logic_vector(3 downto 0);
        M_AXI_ARPROT : out std_logic_vector(2 downto 0);
        M_AXI_ARQOS : out std_logic_vector(3 downto 0);
        M_AXI_ARVALID : out std_logic;
        M_AXI_ARREADY : in std_logic;
        M_AXI_RID : in std_logic_vector(0 downto 0);
        M_AXI_RDATA : in std_logic_vector(127 downto 0);
        M_AXI_RRESP : in std_logic_vector(1 downto 0);
        M_AXI_RLAST : in std_logic;
        M_AXI_RVALID : in std_logic;
        M_AXI_RREADY : out std_logic;
        pop_channels : out std_logic_vector(11 downto 0);
        pop_valid : out std_logic_vector(3 downto 0);
        pop_ready : out std_logic_vector(3 downto 0);
        out_channels : out std_logic_vector(11 downto 0);
        out_data : out std_logic_vector(63 downto 0);
        out_valid : out std_logic_vector(3 downto 0);
        out_ready : out std_logic_vector(3 downto 0);
        clear_channels : out std_logic_vector(11 downto 0);
        clear_valid : out std_logic_vector(3 downto 0);
        clear_ready : out std_logic_vector(3 downto 0);
        levels : out std_logic_vector(511 downto 0);
        empty_flags : out std_logic_vector(31 downto 0);
        dut_full_o : out std_logic_vector(31 downto 0);
        enabled : out std_logic_vector(31 downto 0);
        addresses : out std_logic_vector(1023 downto 0);
        remaining : out std_logic_vector(1023 downto 0);
        dut_desc_base_o : out std_logic_vector(1023 downto 0);
        dut_desc_total_o : out std_logic_vector(1023 downto 0);
        finished : out std_logic_vector(31 downto 0);
        channel_error : out std_logic_vector(95 downto 0);
        owner_valid : out std_logic;
        owner_channel : out std_logic_vector(4 downto 0);
        reader_busy : out std_logic;
        protocol_error : out std_logic;
        unpacker_error : out std_logic;
        stop_request : in std_logic_vector(31 downto 0);
        stop_ready : out std_logic_vector(31 downto 0);
        stop_busy : out std_logic_vector(31 downto 0);
        stop_done : out std_logic_vector(31 downto 0);
        dac_request : out std_logic_vector(31 downto 0);
        dac_safe : out std_logic_vector(31 downto 0);
        fetch_admit : out std_logic_vector(31 downto 0);
        stop_pending : out std_logic_vector(31 downto 0);
        sample_want : out std_logic_vector(31 downto 0);
        sample_data : out std_logic_vector(511 downto 0);
        sample_valid : out std_logic_vector(31 downto 0);
        sample_take : out std_logic_vector(31 downto 0);
        dac_idle : out std_logic_vector(31 downto 0);
        sample_error : out std_logic_vector(3 downto 0);
        bank_enable : in std_logic_vector(3 downto 0);
        four_playback_wr_en : in std_logic_vector(3 downto 0);
        four_playback_wr_channel : in std_logic_vector(11 downto 0);
        four_playback_wr_addr : in std_logic_vector(27 downto 0);
        four_playback_wr_data : in std_logic_vector(63 downto 0);
        four_playback_load_begin : in std_logic_vector(3 downto 0);
        f_load : in std_logic_vector(3 downto 0);
        four_playback_load_ch : in std_logic_vector(11 downto 0);
        four_playback_load_flags : in std_logic_vector(31 downto 0);
        four_playback_load_count : in std_logic_vector(31 downto 0);
        four_playback_load_period : in std_logic_vector(127 downto 0);
        f_start : out std_logic_vector(3 downto 0);
        a_sched_mask : out std_logic_vector(31 downto 0);
        four_playback_stop_valid : in std_logic_vector(3 downto 0);
        four_playback_stop_mask : in std_logic_vector(31 downto 0);
        four_playback_stop_channel_valid : in std_logic_vector(3 downto 0);
        four_playback_stop_channel : in std_logic_vector(11 downto 0);
        f_mode_valid : in std_logic_vector(31 downto 0);
        four_playback_mode_ddr : in std_logic_vector(31 downto 0);
        f_mode_safe : out std_logic_vector(31 downto 0);
        f_mode_ready : out std_logic_vector(31 downto 0);
        f_mode_done : out std_logic_vector(31 downto 0);
        f_source_ddr : out std_logic_vector(31 downto 0);
        f_sched_idle : out std_logic_vector(31 downto 0);
        f_bank_idle : out std_logic_vector(31 downto 0);
        f_valid : out std_logic_vector(31 downto 0);
        f_armed : out std_logic_vector(31 downto 0);
        f_active : out std_logic_vector(31 downto 0);
        f_sched_busy : out std_logic_vector(3 downto 0);
        f_overrun : out std_logic_vector(3 downto 0);
        f_sync : out std_logic_vector(3 downto 0);
        f_sclk : out std_logic_vector(3 downto 0);
        f_din : out std_logic_vector(3 downto 0);
        f_ldac : out std_logic_vector(3 downto 0);
        f_spi_start : out std_logic_vector(3 downto 0);
        f_spi_busy : out std_logic_vector(3 downto 0);
        f_frame_control : out std_logic_vector(15 downto 0);
        f_frame_address : out std_logic_vector(15 downto 0);
        f_frame_feature : out std_logic_vector(15 downto 0);
        f_frame_data : out std_logic_vector(63 downto 0);
        f_frame_word : out std_logic_vector(127 downto 0);
        f_sample_accepted : out std_logic_vector(31 downto 0);
        f_sample_applied : out std_logic_vector(31 downto 0);
        p_load_total : out std_logic_vector(1023 downto 0);
        p_load_valid : out std_logic_vector(31 downto 0);
        p_load_ready : out std_logic_vector(31 downto 0);
        p_load_done : out std_logic_vector(31 downto 0);
        p_load_error : out std_logic_vector(31 downto 0);
        p_start_valid : out std_logic_vector(31 downto 0);
        p_start_ready : out std_logic_vector(31 downto 0);
        p_admit : out std_logic_vector(31 downto 0);
        p_total : out std_logic_vector(1023 downto 0);
        p_accepted : out std_logic_vector(1023 downto 0);
        p_applied : out std_logic_vector(1023 downto 0);
        p_remaining : out std_logic_vector(1023 downto 0);
        p_inflight : out std_logic_vector(31 downto 0);
        p_armed : out std_logic_vector(31 downto 0);
        p_running : out std_logic_vector(31 downto 0);
        p_stopping : out std_logic_vector(31 downto 0);
        p_stopped : out std_logic_vector(31 downto 0);
        p_finished : out std_logic_vector(31 downto 0);
        p_finished_pulse : out std_logic_vector(31 downto 0);
        p_error : out std_logic_vector(31 downto 0);
        a_cmd_valid : in std_logic;
        a_cmd_ready : out std_logic;
        a_cmd_mask : in std_logic_vector(31 downto 0);
        a_descriptor_valid : out std_logic_vector(31 downto 0);
        atomic_start_sched_armed_i : in std_logic_vector(31 downto 0);
        a_fault : out std_logic_vector(31 downto 0);
        a_eligible : out std_logic_vector(31 downto 0);
        a_rsp_valid : out std_logic;
        atomic_start_rsp_ready_i : in std_logic;
        a_rsp_status : out std_logic_vector(1 downto 0);
        a_rsp_mask : out std_logic_vector(31 downto 0);
        a_rsp_rejected : out std_logic_vector(31 downto 0);
        legacy_start_valid_i : in std_logic_vector(3 downto 0);
        legacy_start_mask_i : in std_logic_vector(31 downto 0);
        global_time_i : in std_logic_vector(63 downto 0);
        last_applied_time_o : out std_logic_vector(2047 downto 0);
        last_applied_valid_o : out std_logic_vector(31 downto 0);
        loop_enable_i : in std_logic_vector(31 downto 0) := (others => '0');
        ddr_underflow_o : out std_logic_vector(31 downto 0) := (others => '0')
    );
end entity;

architecture rtl of waveform_dac_subsystem_phase2 is

    signal control_block_s : std_logic_vector(31 downto 0);

    signal scheduler_start_valid_s :
        std_logic_vector(3 downto 0);

    signal scheduler_start_mask_s :
        std_logic_vector(31 downto 0);

    signal legacy_mask_s :
        std_logic_vector(31 downto 0);

    signal last_time_r :
        std_logic_vector(2047 downto 0)
        := (others => '0');

    signal last_valid_r :
        std_logic_vector(31 downto 0)
        := (others => '0');

begin

    dac_idle <= f_bank_idle;

    f_mode_safe <=
        dac_safe and empty_flags and
        not enabled and not stop_busy and not stop_pending;

    a_descriptor_valid <= enabled or finished;

    -- Serialize START against descriptor and mode updates.
    -- STOP requests also inhibit atomic start.

    control_block_s <= (others => '1')
        when load_valid = '1' or
             load_done = '1' or
             f_load /= "0000" or
             f_mode_valid /= x"00000000"
        else (others => '0');

    channels : for ch in 0 to 31 generate
    begin

        a_fault(ch) <= '1'
            when p_error(ch) = '1' or
                 channel_error(3*ch+2 downto 3*ch) /= "000" or
                 sample_error(ch/8) = '1' or
                 protocol_error = '1' or
                 unpacker_error = '1'
            else '0';

        p_load_total(32*ch+31 downto 32*ch) <= load_samples;

        p_load_valid(ch) <= '1'
            when load_done = '1' and
                 load_error = "000" and
                 unsigned(load_channel) = to_unsigned(ch,5)
            else '0';

        legacy_mask_s(ch) <=
            legacy_start_mask_i(ch) and
            legacy_start_valid_i(ch/8) and
            bank_enable(ch/8) and
            not f_source_ddr(ch) and
            not f_mode_valid(ch) and
            not stop_request(ch) and
            not dac_request(ch);

    end generate;

    scheduler_start_mask_s <= a_sched_mask or legacy_mask_s;

    banks : for b in 0 to 3 generate
    begin

        scheduler_start_valid_s(b) <= '1'
            when scheduler_start_mask_s(8*b+7 downto 8*b)
                 /= x"00"
            else '0';

    end generate;

    -- Capture the shared global clock on the actual
    -- sample-application edge, not packet transmission.

    process(clk)
    begin
        if rising_edge(clk) then
            if rst = '1' then

                last_time_r <= (others => '0');
                last_valid_r <= (others => '0');

            else

                for ch in 0 to 31 loop
                    if f_sample_applied(ch) = '1' then

                        last_time_r(64*ch+63 downto 64*ch)
                            <= global_time_i;

                        last_valid_r(ch) <= '1';

                    end if;
                end loop;

            end if;
        end if;
    end process;

    last_applied_time_o <= last_time_r;
    last_applied_valid_o <= last_valid_r;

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
            M_AXI_ARID => M_AXI_ARID,
            M_AXI_ARADDR => M_AXI_ARADDR,
            M_AXI_ARLEN => M_AXI_ARLEN,
            M_AXI_ARSIZE => M_AXI_ARSIZE,
            M_AXI_ARBURST => M_AXI_ARBURST,
            M_AXI_ARLOCK => M_AXI_ARLOCK,
            M_AXI_ARCACHE => M_AXI_ARCACHE,
            M_AXI_ARPROT => M_AXI_ARPROT,
            M_AXI_ARQOS => M_AXI_ARQOS,
            M_AXI_ARVALID => M_AXI_ARVALID,
            M_AXI_ARREADY => M_AXI_ARREADY,
            M_AXI_RID => M_AXI_RID,
            M_AXI_RDATA => M_AXI_RDATA,
            M_AXI_RRESP => M_AXI_RRESP,
            M_AXI_RLAST => M_AXI_RLAST,
            M_AXI_RVALID => M_AXI_RVALID,
            M_AXI_RREADY => M_AXI_RREADY,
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
            FULL_O => dut_full_o,
            DESC_ENABLE_O => enabled,
            DESC_ADDR_O => addresses,
            DESC_REMAIN_O => remaining,
            DESC_BASE_O => dut_desc_base_o,
            DESC_TOTAL_O => dut_desc_total_o,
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
            STOP_PENDING_O => stop_pending,
            LOOP_ENABLE_I => loop_enable_i
        );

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
            enable_i => bank_enable,
            wr_en => four_playback_wr_en,
            wr_channel => four_playback_wr_channel,
            wr_addr => four_playback_wr_addr,
            wr_data => four_playback_wr_data,
            load_begin => four_playback_load_begin,
            sched_load_done => f_load,
            load_ch => four_playback_load_ch,
            load_flags => four_playback_load_flags,
            load_count => four_playback_load_count,
            load_period => four_playback_load_period,
            start_valid => scheduler_start_valid_s,
            start_mask => scheduler_start_mask_s,
            stop_valid => four_playback_stop_valid,
            stop_mask => four_playback_stop_mask,
            stop_channel_valid => four_playback_stop_channel_valid,
            stop_channel => four_playback_stop_channel,
            mode_valid => f_mode_valid,
            mode_ddr => four_playback_mode_ddr,
            mode_safe => f_mode_safe,
            mode_ready => f_mode_ready,
            mode_done => f_mode_done,
            source_ddr => f_source_ddr,
            ddr_valid => sample_valid,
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
            progress_protocol_error_o => p_error,
            loop_enable_i => loop_enable_i,
            ddr_underflow_o => ddr_underflow_o
        );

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
            BANK_ENABLE_I => bank_enable,
            STOP_BLOCK_I => stop_request or stop_busy or stop_pending or dac_request or control_block_s,
            FAULT_I => a_fault,
            ELIGIBLE_O => a_eligible,
            PROGRESS_START_O => p_start_valid,
            SCHED_START_MASK_O => a_sched_mask,
            SCHED_START_VALID_O => f_start,
            RSP_VALID_O => a_rsp_valid,
            RSP_READY_I => atomic_start_rsp_ready_i,
            RSP_STATUS_O => a_rsp_status,
            RSP_MASK_O => a_rsp_mask,
            RSP_REJECTED_O => a_rsp_rejected
        );

end architecture;
