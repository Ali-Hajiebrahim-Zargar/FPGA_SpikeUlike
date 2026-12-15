library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_dac_ddr_lifecycle_end_to_end is
end entity;

architecture sim of tb_dac_ddr_lifecycle_end_to_end is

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

    signal ar_count : natural := 0;
    signal r_count : natural := 0;

begin

    clk <= not clk after 5 ns;

    resetn <= not rst;

    -- Real lifecycle request drives the scheduler
    -- and all sample staging interfaces.

    quiesce <= dac_request(7 downto 0);

    ddr_valid <= sample_valid(7 downto 0);
    ddr_data <= sample_data(127 downto 0);

    sample_want <= x"000000" & ddr_want;
    sample_take <= x"000000" & ddr_take;

    -- Bank 0 has the real DAC scheduler.
    -- Banks 1-3 are intentionally inactive.

    dac_idle <=
        x"FFFFFF" &
        (scheduler_idle_mask and not busy);

    mode_safe <=
        dac_safe(7 downto 0) and
        empty_flags(7 downto 0) and
        not enabled(7 downto 0) and
        not stop_busy(7 downto 0) and
        not stop_pending(7 downto 0);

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
            G_LDAC_LOW_CYCLES => 10
        )

        port map (

            CLK_I => clk,
            RESETN_I => resetn,
            ENABLE_I => '1',

            LOAD_BEGIN_I => '0',
            LOAD_DONE_I => sched_load_done,
            LOAD_CHANNEL_I => load_ch,
            LOAD_FLAGS_I => x"02",
            LOAD_SAMPLE_COUNT_I => x"02",
            LOAD_SAMPLE_PERIOD_TICKS_I => load_period,

            STOP_CHANNEL_VALID_I => '0',
            STOP_CHANNEL_I => "000",

            START_MASK_VALID_I => start_valid,
            START_MASK_I => start_mask,

            STOP_MASK_VALID_I => stop_valid,
            STOP_MASK_I => x"03",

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
            DAC_IDLE_O => scheduler_idle_mask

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

            G_CLK_FREQ_HZ => 100000000,
            G_SCLK_FREQ_HZ => 25000000,
            G_SYNC_HIGH_CYCLES => 8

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

    -- Independently decode the actual 32-bit SPI stream.
    -- DAC8568 samples DIN on the falling SCLK edge.

    wire_monitor : process(rst,sync_n,sclk)

        variable bits : natural range 0 to 32 := 0;

        variable word_v : std_logic_vector(31 downto 0)
            := (others => '0');

    begin

        if rst = '1' then

            bits := 0;
            word_v := (others => '0');
            wire_count <= 0;

        elsif falling_edge(sync_n) then

            bits := 0;
            word_v := (others => '0');

        elsif falling_edge(sclk) and sync_n = '0' then

            assert bits < 32
                report "Excess SPI clocks"
                severity failure;

            word_v := word_v(30 downto 0) & din;
            bits := bits+1;

        elsif rising_edge(sync_n) then

            assert bits = 32
                report "Incorrect SPI frame length"
                severity failure;

            assert word_v = expected_wire
                report "Serialized SPI word mismatch"
                severity failure;

            wire_count <= wire_count+1;

        end if;

    end process;

    -- Verify scheduler sample values and associate
    -- transmitted input-register writes with LDAC.

    dac_monitor : process(clk)

        variable ch : natural range 0 to 15;

        variable pending_data : std_logic_vector(7 downto 0)
            := (others => '0');

        variable pending_zero : std_logic_vector(7 downto 0)
            := (others => '0');

        variable previous_ldac : std_logic := '1';

        variable zeros : natural;

    begin

        if rising_edge(clk) then

            if rst = '1' then

                frames0 <= 0;
                frames1 <= 0;

                applied0 <= 0;
                applied1 <= 0;

                zero_frames <= 0;
                zero_applied <= 0;
                ldac_pulses <= 0;

                pending_data := (others => '0');
                pending_zero := (others => '0');

                previous_ldac := '1';

            else

                if spi_start = '1' then

                    assert spi_busy = '0'
                        report "SPI start while busy"
                        severity failure;

                    assert frame_control = "0000" and
                           frame_feature = "0000"
                        report "Unexpected DAC control frame"
                        severity failure;

                    expected_wire <= frame_word;

                    ch := to_integer(unsigned(frame_address));

                    assert ch <= 1
                        report "Unrequested DAC channel"
                        severity failure;

                    assert pending_data(ch) = '0' and
                           pending_zero(ch) = '0'
                        report "Duplicate write before LDAC"
                        severity failure;

                    if frame_data = x"0000" then

                        zero_frames <= zero_frames+1;
                        pending_zero(ch) := '1';

                    elsif ch = 0 then

                        assert frame_data =
                               bram_value(0,frames0 mod 2)
                            report "BRAM waveform sequence mismatch"
                            severity failure;

                        frames0 <= frames0+1;
                        pending_data(ch) := '1';

                    else

                        case frames1 is

                            when 0 =>
                                assert frame_data = x"A001"
                                    severity failure;

                            when 1 =>
                                assert frame_data = x"BEEF"
                                    severity failure;

                            when others =>
                                assert false
                                    report "Unexpected DDR sample"
                                    severity failure;

                        end case;

                        frames1 <= frames1+1;
                        pending_data(ch) := '1';

                    end if;

                end if;

                if previous_ldac = '1' and ldac_n = '0' then

                    assert spi_busy = '0' and sync_n = '1'
                        report "LDAC asserted before SPI completion"
                        severity failure;

                    assert (pending_data or pending_zero) /= x"00"
                        report "Empty LDAC update"
                        severity failure;

                    -- This directed test begins with
                    -- a cancelled synchronized start.

                    ldac_pulses <= ldac_pulses+1;

                    if pending_data(0) = '1' then
                        applied0 <= applied0+1;
                    end if;

                    if pending_data(1) = '1' then
                        applied1 <= applied1+1;
                    end if;

                    zeros := 0;

                    for i in 0 to 7 loop

                        if pending_zero(i) = '1' then
                            zeros := zeros+1;
                        end if;

                    end loop;

                    zero_applied <= zero_applied+zeros;

                    pending_data := (others => '0');
                    pending_zero := (others => '0');

                end if;

                previous_ldac := ldac_n;

            end if;

        end if;

    end process;


    end_to_end_monitor : process(clk)

        variable ch : natural range 0 to 31;

    begin

        if rising_edge(clk) then

            if rst = '1' then

                source_requests <= 0;
                source_responses <= 0;
                ddr_takes <= 0;

                done0_count <= 0;
                done1_count <= 0;
                cleared1_count <= 0;

            else

                if req_valid = '1' and req_ready = '1' then

                    source_requests <= source_requests+1;

                    ch := to_integer(unsigned(req_channel));

                    assert quiesce(ch) = '0'
                        report "Source request accepted during stop"
                        severity failure;

                end if;

                if rsp_valid = '1' and rsp_ready = '1' then

                    source_responses <= source_responses+1;

                end if;

                if ddr_take(1) = '1' then

                    ddr_takes <= ddr_takes+1;

                end if;

                assert (ddr_take and quiesce) = x"00"
                    report "DDR sample consumed during stop"
                    severity failure;

                assert (ddr_want and quiesce) = x"00"
                    severity failure;

                -- Account for actual FIFO clear handshakes.

                if clear_valid(0) = '1' and
                   clear_ready(0) = '1' and
                   clear_channels(2 downto 0) = "001" then

                    assert dac_safe(1) = '1' and
                           scheduler_idle_mask(1) = '1' and
                           busy(1) = '0' and
                           enabled(1) = '0' and
                           stop_pending(1) = '0'
                        report "Clear before full channel quiescence"
                        severity failure;

                    assert not (
                        owner_valid = '1' and
                        owner_channel = "00001"
                    )
                        severity failure;

                    cleared1_count <= cleared1_count +
                        to_integer(unsigned(levels(31 downto 16)));

                end if;

                if stop_done(1) = '1' then

                    done1_count <= done1_count+1;

                    assert empty_flags(1) = '1' and
                           sample_valid(1) = '0' and
                           scheduler_idle_mask(1) = '1' and
                           dac_safe(1) = '1' and
                           busy(1) = '0' and
                           zero_applied = done1_count+1
                        report "Premature DDR/DAC STOP_DONE"
                        severity failure;

                end if;

                if stop_done(0) = '1' then

                    done0_count <= done0_count+1;

                    assert scheduler_idle_mask(0) = '1' and
                           zero_applied = 3
                        report "Premature BRAM STOP_DONE"
                        severity failure;

                end if;

                assert stop_done(31 downto 2) =
                    (31 downto 2 => '0')
                    report "Unrequested stop completion"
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
        -- Stop an active DDR channel while its second
        -- AXI burst is stalled and SPI is transmitting.
        -- ==============================================

        assert stop_ready = x"FFFFFFFF"
            severity failure;

        write_bram(0);
        write_bram(1);

        mode_ddr <= x"02";
        mode_valid <= x"02";

        wait for 1 ns;

        assert mode_ready(1) = '1'
            severity failure;

        step;

        mode_valid <= x"00";

        assert source_ddr = x"02"
            severity failure;

        -- 385 samples: fetch two 128-sample bursts.
        -- The remaining 129 must never be fetched
        -- after the coordinated stop.

        data_pattern <=
            x"A001A001A001A001A001A001A001A001";

        publish(1,x"40050000",385);

        await_ar(1,x"40050000",16);
        accept_ar;

        for b in 0 to 15 loop
            send_beat(b,16,"00");
        end loop;

        await_ar(1,x"40050100",16);

        assert levels(31 downto 16) = x"0080"
            severity failure;

        -- Keep the second AXI address stalled.

        load_descriptor(0,800);
        load_descriptor(1,1200);

        start_channels(x"03");

        wait_ddr_spi(x"A001");

        assert arvalid = '1' and
               araddr = x"40050100" and
               ddr_takes = 1
            severity failure;

        request_stop(1);

        assert scheduler_idle_mask(1) = '0' and
               stop_done(1) = '0' and
               fetch_admit(1) = '0'
            severity failure;

        report "STOP_DURING_REAL_SPI_AND_AXI_STALL_PASS";

        -- Allow the real scheduler to drain its
        -- committed frame and perform stop-to-zero.
        -- DDR is deliberately still stalled.

        for cycle in 1 to 6000 loop

            step;

            assert arvalid = '1' and
                   araddr = x"40050100" and
                   arlen = x"0F" and
                   stop_busy(1) = '1' and
                   stop_done(1) = '0'
                report "Outstanding AXI request corrupted"
                severity failure;

            exit when dac_safe(1) = '1';

        end loop;

        assert dac_safe(1) = '1' and
               scheduler_idle_mask(1) = '1' and
               zero_applied = 1 and
               frames1 = 1 and
               applied1 = 1 and
               ddr_takes = 1 and
               done1_count = 0
            report "Real DAC quiescence failed"
            severity failure;

        report "REAL_DAC_ZERO_LDAC_QUIESCENCE_PASS";
        report "STOP_DONE_WAITS_FOR_DDR_DRAIN_PASS";

        -- The BRAM channel is independent of CH1 stop.

        saved_bram := applied0;

        for cycle in 1 to 3000 loop

            step;

            assert stop_busy(1) = '1' and
                   stop_done(1) = '0' and
                   arvalid = '1' and
                   araddr = x"40050100" and
                   zero_applied = 1 and
                   ddr_takes = 1
                severity failure;

            exit when applied0 > saved_bram;

        end loop;

        assert applied0 > saved_bram
            report "Unrelated BRAM channel blocked"
            severity failure;

        report "BRAM_PROGRESS_DURING_REAL_DDR_STOP_PASS";

        -- Now finish the outstanding second AXI burst.

        accept_ar;

        for b in 0 to 15 loop
            send_beat(b,16,"00");
        end loop;

        await_ddr_stop(1);

        assert ar_count = 2 and
               r_count = 32 and
               remaining(63 downto 32) = x"00000081" and
               pop_handshakes = response_handshakes and
               pop_handshakes+cleared1_count = 256
            report "First waveform cleanup accounting failed"
            severity failure;

        assert arvalid = '0' and
               reader_busy = '0' and
               owner_valid = '0'
            severity failure;

        report "REAL_AUTOMATIC_FIFO_CLEANUP_PASS";
        report "FIRST_WAVEFORM_256_SAMPLES_ACCOUNTED_PASS";
        report "NO_NEW_BURST_AFTER_REAL_STOP_PASS";

        -- ==============================================
        -- Test 2:
        -- Reload the stopped channel with a new waveform.
        -- Old FIFO contents must not survive.
        -- ==============================================

        reuse_safe(1) <= '0';

        load_channel <= "00001";
        load_addr <= x"40060000";
        load_samples <= x"00000001";

        wait for 1 ns;

        assert load_ready = '0'
            severity failure;

        reuse_safe(1) <= '1';

        data_pattern <=
            x"BEEFBEEFBEEFBEEFBEEFBEEFBEEFBEEF";

        publish(1,x"40060000",1);

        await_ar(1,x"40060000",1);
        accept_ar;
        send_beat(0,1,"00");
        await_release(1);

        load_descriptor(1,1200);
        start_channels(x"02");

        wait_ddr_spi(x"BEEF");

        assert ddr_takes = 2 and
               frames1 = 2
            severity failure;

        report "REPLACEMENT_WAVEFORM_EXACT_SPI_DATA_PASS";

        request_stop(1);
        await_ddr_stop(2);

        assert zero_applied = 2 and
               applied1 = 2 and
               frames1 = 2 and
               ar_count = 3 and
               r_count = 33
            severity failure;

        report "SECOND_REAL_LIFECYCLE_STOP_PASS";
        report "NO_STALE_DDR_SAMPLE_AFTER_REPUBLICATION_PASS";

        -- ==============================================
        -- Test 3:
        -- Stop the remaining legacy BRAM channel
        -- through the same lifecycle controller.
        -- ==============================================

        request_stop(0);

        for cycle in 1 to 10000 loop

            step;
            exit when done0_count = 1;

        end loop;

        assert done0_count = 1 and
               zero_applied = 3 and
               active_mask = x"00" and
               scheduler_idle_mask = x"FF"
            severity failure;

        report "LEGACY_BRAM_LIFECYCLE_STOP_PASS";

        saved_bram := applied0;

        for cycle in 1 to 200 loop

            step;

            assert applied0 = saved_bram and
                   applied1 = 2 and
                   zero_applied = 3 and
                   active_mask = x"00" and
                   stop_busy = x"00000000" and
                   stop_done = x"00000000" and
                   arvalid = '0' and
                   owner_valid = '0' and
                   sample_valid = x"00000000"
                severity failure;

        end loop;

        assert source_requests = source_responses and
               source_requests = frames0+frames1 and
               frames0 = applied0 and
               frames1 = applied1 and
               ddr_takes = 2 and
               zero_frames = 3 and
               zero_applied = 3 and
               wire_count = source_requests+3
            report "SPI/source accounting mismatch"
            severity failure;

        assert ar_count = 3 and
               r_count = 33 and
               pop_handshakes = response_handshakes and
               pop_handshakes+cleared1_count = 257 and
               done1_count = 2 and
               done0_count = 1
            report "DDR/FIFO lifecycle accounting mismatch"
            severity failure;

        assert empty_flags = x"FFFFFFFF" and
               levels = (levels'range => '0') and
               sample_valid = x"00000000" and
               enabled = x"00000000" and
               stop_pending = x"00000000" and
               fetch_admit = x"00000000" and
               stop_busy = x"00000000" and
               dac_safe = x"FFFFFFFF" and
               sample_error = "0000" and
               protocol_error = '0' and
               unpacker_error = '0' and
               busy = x"00" and
               sched_busy = '0' and
               spi_busy = '0' and
               ldac_n = '1'
            report "Final end-to-end state is not safe"
            severity failure;

        report "END_TO_END_TRANSACTION_ACCOUNTING_PASS";
        report "ALL_257_DDR_SAMPLES_ACCOUNTED_PASS";
        report "NO_UNINTENDED_RESTART_PASS";

        report "TASK71_AXI_REQUESTS=" &
               integer'image(ar_count);

        report "TASK71_AXI_RESPONSE_BEATS=" &
               integer'image(r_count);

        report "TASK71_FIFO_POPS=" &
               integer'image(pop_handshakes);

        report "TASK71_FIFO_CLEARED_SAMPLES=" &
               integer'image(cleared1_count);

        report "TASK71_DDR_APPLIED_SAMPLES=" &
               integer'image(applied1);

        report "TASK71_BRAM_APPLIED_SAMPLES=" &
               integer'image(applied0);

        report "TASK71_ZERO_UPDATES=" &
               integer'image(zero_applied);

        report "TASK71_STOP_COMPLETIONS=" &
               integer'image(done0_count+done1_count);

        report "TASK71_SPI_FRAMES=" &
               integer'image(wire_count);

        report "DAC_DDR_LIFECYCLE_END_TO_END_TEST_PASS";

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
