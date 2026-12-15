library ieee;
use ieee.std_logic_1164.all;

-- Managed single-shot DDR playback.
-- Caller coordinates descriptor publication, scheduler
-- arm-only configuration, start and external reuse.
-- DDR stop must use the coordinated quiesce interface.
-- Mode changes are allowed only after safe cleanup.

entity dac8568_playback_managed_32ch_phase2 is

    generic (

        G_CLK_FREQ_HZ : positive := 100000000;
        G_SCLK_FREQ_HZ : positive := 25000000;
        G_SYNC_HIGH_CYCLES : positive := 8;
        G_LDAC_LOW_CYCLES : positive := 10
    );

    port (
        clk : in std_logic;
        rst : in std_logic;
        enable_i : in std_logic_vector(3 downto 0);
        wr_en : in std_logic_vector(3 downto 0);
        wr_channel : in std_logic_vector(11 downto 0);
        wr_addr : in std_logic_vector(27 downto 0);
        wr_data : in std_logic_vector(63 downto 0);
        load_begin : in std_logic_vector(3 downto 0);
        sched_load_done : in std_logic_vector(3 downto 0);
        load_ch : in std_logic_vector(11 downto 0);
        load_flags : in std_logic_vector(31 downto 0);
        load_count : in std_logic_vector(31 downto 0);
        load_period : in std_logic_vector(127 downto 0);
        start_valid : in std_logic_vector(3 downto 0);
        start_mask : in std_logic_vector(31 downto 0);
        stop_valid : in std_logic_vector(3 downto 0);
        stop_mask : in std_logic_vector(31 downto 0);
        stop_channel_valid : in std_logic_vector(3 downto 0);
        stop_channel : in std_logic_vector(11 downto 0);
        mode_valid : in std_logic_vector(31 downto 0);
        mode_ddr : in std_logic_vector(31 downto 0);
        mode_safe : in std_logic_vector(31 downto 0);
        mode_ready : out std_logic_vector(31 downto 0);
        mode_done : out std_logic_vector(31 downto 0);
        source_ddr : out std_logic_vector(31 downto 0);
        ddr_valid : in std_logic_vector(31 downto 0);
        ddr_data : in std_logic_vector(511 downto 0);
        ddr_want : out std_logic_vector(31 downto 0);
        ddr_take : out std_logic_vector(31 downto 0);
        quiesce : in std_logic_vector(31 downto 0);
        scheduler_idle_mask : out std_logic_vector(31 downto 0);
        bank_idle : out std_logic_vector(31 downto 0);
        valid_mask : out std_logic_vector(31 downto 0);
        armed_mask : out std_logic_vector(31 downto 0);
        active_mask : out std_logic_vector(31 downto 0);
        sched_busy : out std_logic_vector(3 downto 0);
        overrun : out std_logic_vector(3 downto 0);
        sync_n : out std_logic_vector(3 downto 0);
        sclk : out std_logic_vector(3 downto 0);
        din : out std_logic_vector(3 downto 0);
        ldac_n : out std_logic_vector(3 downto 0);
        spi_start : out std_logic_vector(3 downto 0);
        spi_busy : out std_logic_vector(3 downto 0);
        frame_control : out std_logic_vector(15 downto 0);
        frame_address : out std_logic_vector(15 downto 0);
        frame_feature : out std_logic_vector(15 downto 0);
        frame_data : out std_logic_vector(63 downto 0);
        frame_word : out std_logic_vector(127 downto 0);
        sample_accepted_o : out std_logic_vector(31 downto 0) := (others => '0');
        sample_applied_o : out std_logic_vector(31 downto 0) := (others => '0');
        progress_load_total_i : in std_logic_vector(1023 downto 0);
        progress_load_valid_i : in std_logic_vector(31 downto 0);
        progress_load_ready_o : out std_logic_vector(31 downto 0);
        progress_load_done_o : out std_logic_vector(31 downto 0);
        progress_load_error_o : out std_logic_vector(31 downto 0);
        progress_reuse_safe_i : in std_logic_vector(31 downto 0);
        progress_start_valid_i : in std_logic_vector(31 downto 0);
        progress_start_ready_o : out std_logic_vector(31 downto 0);
        progress_drain_safe_i : in std_logic_vector(31 downto 0);
        progress_sample_admit_o : out std_logic_vector(31 downto 0);
        progress_total_o : out std_logic_vector(1023 downto 0);
        progress_accepted_o : out std_logic_vector(1023 downto 0);
        progress_applied_o : out std_logic_vector(1023 downto 0);
        progress_remaining_o : out std_logic_vector(1023 downto 0);
        progress_inflight_o : out std_logic_vector(31 downto 0);
        progress_armed_o : out std_logic_vector(31 downto 0);
        progress_running_o : out std_logic_vector(31 downto 0);
        progress_stopping_o : out std_logic_vector(31 downto 0);
        progress_stopped_o : out std_logic_vector(31 downto 0);
        progress_finished_o : out std_logic_vector(31 downto 0);
        progress_finished_pulse_o : out std_logic_vector(31 downto 0);
        progress_protocol_error_o : out std_logic_vector(31 downto 0);
        loop_enable_i : in std_logic_vector(31 downto 0) := (others => '0');
        ddr_underflow_o : out std_logic_vector(31 downto 0) := (others => '0')
    );

end entity;

architecture rtl of dac8568_playback_managed_32ch_phase2 is

    signal s_source_ddr : std_logic_vector(31 downto 0);
    signal s_accepted : std_logic_vector(31 downto 0);
    signal s_applied : std_logic_vector(31 downto 0);
    signal s_admit : std_logic_vector(31 downto 0);
    signal s_finished_pulse : std_logic_vector(31 downto 0);

begin

    source_ddr <= s_source_ddr;
    sample_accepted_o <= s_accepted;
    sample_applied_o <= s_applied;

    progress_sample_admit_o <= s_admit;
    progress_finished_pulse_o <= s_finished_pulse;

    playback : entity work.dac8568_playback_32ch_phase2

        generic map (
            G_CLK_FREQ_HZ => G_CLK_FREQ_HZ,
            G_SCLK_FREQ_HZ => G_SCLK_FREQ_HZ,
            G_SYNC_HIGH_CYCLES => G_SYNC_HIGH_CYCLES,
            G_LDAC_LOW_CYCLES => G_LDAC_LOW_CYCLES
        )

        port map (
            clk => clk,
            rst => rst,
            enable_i => enable_i,
            wr_en => wr_en,
            wr_channel => wr_channel,
            wr_addr => wr_addr,
            wr_data => wr_data,
            load_begin => load_begin,
            sched_load_done => sched_load_done,
            load_ch => load_ch,
            load_flags => load_flags,
            load_count => load_count,
            load_period => load_period,
            start_valid => start_valid,
            start_mask => start_mask,
            stop_valid => stop_valid,
            stop_mask => stop_mask,
            stop_channel_valid => stop_channel_valid,
            stop_channel => stop_channel,
            mode_valid => mode_valid,
            mode_ddr => mode_ddr,
            mode_safe => mode_safe,
            mode_ready => mode_ready,
            mode_done => mode_done,
            source_ddr => s_source_ddr,
            ddr_valid => ddr_valid,
            ddr_data => ddr_data,
            ddr_want => ddr_want,
            ddr_take => ddr_take,
            quiesce => quiesce,
            scheduler_idle_mask => scheduler_idle_mask,
            bank_idle => bank_idle,
            valid_mask => valid_mask,
            armed_mask => armed_mask,
            active_mask => active_mask,
            sched_busy => sched_busy,
            overrun => overrun,
            sync_n => sync_n,
            sclk => sclk,
            din => din,
            ldac_n => ldac_n,
            spi_start => spi_start,
            spi_busy => spi_busy,
            frame_control => frame_control,
            frame_address => frame_address,
            frame_feature => frame_feature,
            frame_data => frame_data,
            frame_word => frame_word,
            sample_accepted_o => s_accepted,
            sample_applied_o => s_applied,
            sample_admit_i => s_admit,
            sample_retire_i => s_finished_pulse,
            ddr_underflow_o => ddr_underflow_o
        );

    progress : entity work.waveform_playback_progress_32ch

        port map (
            CLK_I => clk,
            RST_I => rst,
            LOAD_TOTAL_I => progress_load_total_i,
            LOAD_VALID_I => progress_load_valid_i,
            LOAD_READY_O => progress_load_ready_o,
            LOAD_DONE_O => progress_load_done_o,
            LOAD_ERROR_O => progress_load_error_o,
            REUSE_SAFE_I => progress_reuse_safe_i,
            START_VALID_I => progress_start_valid_i,
            START_READY_O => progress_start_ready_o,
            STOP_REQUEST_I => quiesce and s_source_ddr,
            SAMPLE_ACCEPT_I => s_accepted and s_source_ddr,
            SAMPLE_APPLIED_I => s_applied and s_source_ddr,
            DRAIN_SAFE_I => progress_drain_safe_i,
            SAMPLE_ADMIT_O => s_admit,
            TOTAL_O => progress_total_o,
            ACCEPTED_O => progress_accepted_o,
            APPLIED_O => progress_applied_o,
            REMAINING_O => progress_remaining_o,
            INFLIGHT_O => progress_inflight_o,
            ARMED_O => progress_armed_o,
            RUNNING_O => progress_running_o,
            STOPPING_O => progress_stopping_o,
            STOPPED_O => progress_stopped_o,
            FINISHED_O => progress_finished_o,
            FINISHED_PULSE_O => s_finished_pulse,
            PROTOCOL_ERROR_O => progress_protocol_error_o,
            LOOP_ENABLE_I => loop_enable_i
        );

end architecture;
