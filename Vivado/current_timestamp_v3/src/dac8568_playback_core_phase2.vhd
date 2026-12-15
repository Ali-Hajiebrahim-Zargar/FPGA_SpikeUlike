library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity dac8568_playback_core_phase2 is

    generic (
        G_CLK_FREQ_HZ : positive := 100000000;
        G_SCLK_FREQ_HZ : positive := 25000000;
        G_SYNC_HIGH_CYCLES : positive := 8;
        G_LDAC_LOW_CYCLES : positive := 10
    );

    port (
        clk : in std_logic;
        rst : in std_logic;
        enable_i : in std_logic;

        -- Legacy BRAM write interface.
        wr_en : in std_logic;
        wr_channel : in std_logic_vector(2 downto 0);
        wr_addr : in std_logic_vector(6 downto 0);
        wr_data : in std_logic_vector(15 downto 0);

        -- Waveform configuration.
        load_begin : in std_logic;
        sched_load_done : in std_logic;
        load_ch : in std_logic_vector(2 downto 0);
        load_flags : in std_logic_vector(7 downto 0);
        load_count : in std_logic_vector(7 downto 0);
        load_period : in std_logic_vector(31 downto 0);

        -- Start and legacy stop commands.
        start_valid : in std_logic;
        start_mask : in std_logic_vector(7 downto 0);
        stop_valid : in std_logic;
        stop_mask : in std_logic_vector(7 downto 0);
        stop_channel_valid : in std_logic;
        stop_channel : in std_logic_vector(2 downto 0);

        -- Source mode configuration.
        mode_valid : in std_logic_vector(7 downto 0);
        mode_ddr : in std_logic_vector(7 downto 0);
        mode_safe : in std_logic_vector(7 downto 0);
        mode_ready : out std_logic_vector(7 downto 0);
        mode_done : out std_logic_vector(7 downto 0);
        source_ddr : out std_logic_vector(7 downto 0);

        -- External DDR sample staging interface.
        ddr_valid : in std_logic_vector(7 downto 0);
        ddr_data : in std_logic_vector(127 downto 0);
        ddr_want : out std_logic_vector(7 downto 0);
        ddr_take : out std_logic_vector(7 downto 0);

        -- Coordinated lifecycle interface.
        quiesce : in std_logic_vector(7 downto 0);
        scheduler_idle_mask : out std_logic_vector(7 downto 0);
        bank_idle : out std_logic_vector(7 downto 0);

        -- Scheduler status.
        valid_mask : out std_logic_vector(7 downto 0);
        armed_mask : out std_logic_vector(7 downto 0);
        active_mask : out std_logic_vector(7 downto 0);
        sched_busy : out std_logic;
        overrun : out std_logic;

        -- DAC digital pins.
        sync_n : out std_logic;
        sclk : out std_logic;
        din : out std_logic;
        ldac_n : out std_logic;

        -- Diagnostic outputs used by the independent
        -- regression monitors.
        mem_en : out std_logic;
        mem_channel : out std_logic_vector(2 downto 0);
        mem_addr : out std_logic_vector(6 downto 0);
        mem_data : out std_logic_vector(15 downto 0);
        mem_valid : out std_logic;

        want : out std_logic_vector(7 downto 0);

        req_channel : out std_logic_vector(2 downto 0);
        req_addr : out std_logic_vector(6 downto 0);
        req_valid : out std_logic;
        req_ready : out std_logic;

        rsp_channel : out std_logic_vector(2 downto 0);
        rsp_data : out std_logic_vector(15 downto 0);
        rsp_valid : out std_logic;
        rsp_ready : out std_logic;

        busy : out std_logic_vector(7 downto 0);

        spi_start : out std_logic;
        spi_busy : out std_logic;
        spi_done : out std_logic;

        frame_control : out std_logic_vector(3 downto 0);
        frame_address : out std_logic_vector(3 downto 0);
        frame_feature : out std_logic_vector(3 downto 0);
        frame_data : out std_logic_vector(15 downto 0);
        frame_word : out std_logic_vector(31 downto 0);

        sample_accepted_o : out std_logic_vector(7 downto 0)
            := (others => '0');

        sample_applied_o : out std_logic_vector(7 downto 0)
            := (others => '0');

        sample_admit_i : in std_logic_vector(7 downto 0)
            := (others => '1');

        sample_retire_i : in std_logic_vector(7 downto 0)
            := (others => '0');
        ddr_underflow_o : out std_logic_vector(7 downto 0) := (others => '0')
    );

end entity;

architecture rtl of dac8568_playback_core_phase2 is

    signal resetn : std_logic;

begin

    resetn <= not rst;

    -- Scheduler inactivity alone is insufficient:
    -- the source selector must also be quiescent.

    bank_idle <= scheduler_idle_mask and not busy;

    memory : entity work.dac8568_waveform_memory

        port map (

            CLK_I => clk,
            RESETN_I => resetn,

            WR_EN_I => wr_en,
            WR_CHANNEL_I => wr_channel,
            WR_ADDR_I => wr_addr,
            WR_DATA_I => wr_data,

            RD_EN_I => mem_en,
            RD_CHANNEL_I => mem_channel,
            RD_ADDR_I => mem_addr,
            RD_DATA_O => mem_data,
            RD_VALID_O => mem_valid

        );


    selector : entity work.dac_sample_source_selector

        port map (

            CLK_I => clk,
            RST_I => rst,

            MODE_VALID_I => mode_valid,
            MODE_DDR_I => mode_ddr,
            MODE_SAFE_I => mode_safe,

            MODE_READY_O => mode_ready,
            MODE_DONE_O => mode_done,
            SOURCE_DDR_O => source_ddr,

            QUIESCE_REQ_I => quiesce,

            REQ_CHANNEL_I => req_channel,
            REQ_ADDR_I => req_addr,
            REQ_VALID_I => req_valid,
            REQ_READY_O => req_ready,

            MEM_RD_EN_O => mem_en,
            MEM_RD_CHANNEL_O => mem_channel,
            MEM_RD_ADDR_O => mem_addr,
            MEM_RD_DATA_I => mem_data,
            MEM_RD_VALID_I => mem_valid,

            FETCH_WANT_I => want,
            DDR_FETCH_WANT_O => ddr_want,

            DDR_SAMPLE_DATA_I => ddr_data,
            DDR_SAMPLE_VALID_I => ddr_valid,
            DDR_SAMPLE_TAKE_O => ddr_take,

            RSP_CHANNEL_O => rsp_channel,
            RSP_DATA_O => rsp_data,
            RSP_VALID_O => rsp_valid,
            RSP_READY_I => rsp_ready,

            CHANNEL_BUSY_O => busy

        );

    scheduler : entity work.dac8568_channel_scheduler_phase2

        generic map (
            G_LDAC_LOW_CYCLES => G_LDAC_LOW_CYCLES
        )

        port map (

            CLK_I => clk,
            RESETN_I => resetn,
            ENABLE_I => enable_i,

            LOAD_BEGIN_I => load_begin,
            LOAD_DONE_I => sched_load_done,
            LOAD_CHANNEL_I => load_ch,
            LOAD_FLAGS_I => load_flags,
            LOAD_SAMPLE_COUNT_I => load_count,
            LOAD_SAMPLE_PERIOD_TICKS_I => load_period,

            STOP_CHANNEL_VALID_I => stop_channel_valid,
            STOP_CHANNEL_I => stop_channel,

            START_MASK_VALID_I => start_valid,
            START_MASK_I => start_mask,

            STOP_MASK_VALID_I => stop_valid,
            STOP_MASK_I => stop_mask,

            MEM_RD_EN_O => req_valid,
            MEM_RD_CHANNEL_O => req_channel,
            MEM_RD_ADDR_O => req_addr,
            MEM_RD_DATA_I => rsp_data,
            MEM_RD_VALID_I => rsp_valid,

            SPI_BUSY_I => spi_busy,
            SPI_DONE_I => spi_done,
            SPI_START_O => spi_start,

            FRAME_CONTROL_O => frame_control,
            FRAME_ADDRESS_O => frame_address,
            FRAME_DATA_O => frame_data,
            FRAME_FEATURE_O => frame_feature,

            DAC_LDAC_N_O => ldac_n,

            VALID_MASK_O => valid_mask,
            ARMED_MASK_O => armed_mask,
            ACTIVE_MASK_O => active_mask,

            BUSY_O => sched_busy,
            SCHEDULE_OVERRUN_O => overrun,

            MEM_REQ_READY_I => req_ready,
            MEM_RSP_READY_O => rsp_ready,

            DDR_MODE_I => source_ddr,
            DDR_SAMPLE_VALID_I => ddr_valid,

            FETCH_WANT_O => want,

            QUIESCE_REQ_I => quiesce,
            DAC_IDLE_O => scheduler_idle_mask,

            SAMPLE_ACCEPTED_O => sample_accepted_o,
            SAMPLE_APPLIED_O => sample_applied_o,
            SAMPLE_ADMIT_I => sample_admit_i,
            SAMPLE_RETIRE_I => sample_retire_i,
            DDR_UNDERFLOW_O => ddr_underflow_o
        );

    frame_builder : entity work.dac8568_frame_builder

        port map (

            CONTROL_I => frame_control,
            ADDRESS_I => frame_address,
            DATA_I => frame_data,
            FEATURE_I => frame_feature,
            FRAME_O => frame_word

        );

    spi_master : entity work.dac8568_spi_master

        generic map (

            G_CLK_FREQ_HZ => G_CLK_FREQ_HZ,
            G_SCLK_FREQ_HZ => G_SCLK_FREQ_HZ,
            G_SYNC_HIGH_CYCLES => G_SYNC_HIGH_CYCLES

        )

        port map (

            CLK_I => clk,
            RESETN_I => resetn,

            START_I => spi_start,
            FRAME_I => frame_word,

            BUSY_O => spi_busy,
            DONE_O => spi_done,

            DAC_SYNC_N_O => sync_n,
            DAC_SCLK_O => sclk,
            DAC_DIN_O => din

        );


end architecture;
