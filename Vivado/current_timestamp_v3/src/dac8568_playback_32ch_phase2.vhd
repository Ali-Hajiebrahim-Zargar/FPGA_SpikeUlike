library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity dac8568_playback_32ch_phase2 is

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

        sample_accepted_o : out std_logic_vector(31 downto 0)
            := (others => '0');

        sample_applied_o : out std_logic_vector(31 downto 0)
            := (others => '0');

        sample_admit_i : in std_logic_vector(31 downto 0)
            := (others => '1');

        sample_retire_i : in std_logic_vector(31 downto 0)
            := (others => '0');
        ddr_underflow_o : out std_logic_vector(31 downto 0) := (others => '0')
    );

end entity;

architecture rtl of dac8568_playback_32ch_phase2 is

begin

    -- Bank 0 occupies the least-significant slice.
    -- Global channel = 8*bank + local_channel.

    four_cores : for b in 0 to 3 generate

    begin

        playback : entity work.dac8568_playback_core_phase2

            generic map (
                G_CLK_FREQ_HZ => G_CLK_FREQ_HZ,
                G_SCLK_FREQ_HZ => G_SCLK_FREQ_HZ,
                G_SYNC_HIGH_CYCLES => G_SYNC_HIGH_CYCLES,
                G_LDAC_LOW_CYCLES => G_LDAC_LOW_CYCLES
            )

            port map (
                clk => clk,
                rst => rst,
                enable_i => enable_i(b),
                wr_en => wr_en(b),
                wr_channel => wr_channel(3*b+2 downto 3*b),
                wr_addr => wr_addr(7*b+6 downto 7*b),
                wr_data => wr_data(16*b+15 downto 16*b),
                load_begin => load_begin(b),
                sched_load_done => sched_load_done(b),
                load_ch => load_ch(3*b+2 downto 3*b),
                load_flags => load_flags(8*b+7 downto 8*b),
                load_count => load_count(8*b+7 downto 8*b),
                load_period => load_period(32*b+31 downto 32*b),
                start_valid => start_valid(b),
                start_mask => start_mask(8*b+7 downto 8*b),
                stop_valid => stop_valid(b),
                stop_mask => stop_mask(8*b+7 downto 8*b),
                stop_channel_valid => stop_channel_valid(b),
                stop_channel => stop_channel(3*b+2 downto 3*b),
                mode_valid => mode_valid(8*b+7 downto 8*b),
                mode_ddr => mode_ddr(8*b+7 downto 8*b),
                mode_safe => mode_safe(8*b+7 downto 8*b),
                mode_ready => mode_ready(8*b+7 downto 8*b),
                mode_done => mode_done(8*b+7 downto 8*b),
                source_ddr => source_ddr(8*b+7 downto 8*b),
                ddr_valid => ddr_valid(8*b+7 downto 8*b),
                ddr_data => ddr_data(128*b+127 downto 128*b),
                ddr_want => ddr_want(8*b+7 downto 8*b),
                ddr_take => ddr_take(8*b+7 downto 8*b),
                quiesce => quiesce(8*b+7 downto 8*b),
                scheduler_idle_mask => scheduler_idle_mask(8*b+7 downto 8*b),
                bank_idle => bank_idle(8*b+7 downto 8*b),
                valid_mask => valid_mask(8*b+7 downto 8*b),
                armed_mask => armed_mask(8*b+7 downto 8*b),
                active_mask => active_mask(8*b+7 downto 8*b),
                sched_busy => sched_busy(b),
                overrun => overrun(b),
                sync_n => sync_n(b),
                sclk => sclk(b),
                din => din(b),
                ldac_n => ldac_n(b),
                mem_en => open,
                mem_channel => open,
                mem_addr => open,
                mem_data => open,
                mem_valid => open,
                want => open,
                req_channel => open,
                req_addr => open,
                req_valid => open,
                req_ready => open,
                rsp_channel => open,
                rsp_data => open,
                rsp_valid => open,
                rsp_ready => open,
                busy => open,
                spi_start => spi_start(b),
                spi_busy => spi_busy(b),
                spi_done => open,
                frame_control => frame_control(4*b+3 downto 4*b),
                frame_address => frame_address(4*b+3 downto 4*b),
                frame_feature => frame_feature(4*b+3 downto 4*b),
                frame_data => frame_data(16*b+15 downto 16*b),
                frame_word => frame_word(32*b+31 downto 32*b),

                sample_accepted_o =>
                    sample_accepted_o(8*b+7 downto 8*b),

                sample_applied_o =>
                    sample_applied_o(8*b+7 downto 8*b),

                sample_admit_i =>
                    sample_admit_i(8*b+7 downto 8*b),

                sample_retire_i =>
                    sample_retire_i(8*b+7 downto 8*b),
            ddr_underflow_o => ddr_underflow_o(8*b+7 downto 8*b)
            );

    end generate;

end architecture;
