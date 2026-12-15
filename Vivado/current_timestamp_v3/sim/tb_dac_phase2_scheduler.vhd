library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_dac_phase2_scheduler is
end entity;

architecture sim of tb_dac_phase2_scheduler is

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';
    signal resetn : std_logic;

    -- Real legacy memory write interface.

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

    -- Real DDR prefetch bank push interface.

    signal push_channel : std_logic_vector(2 downto 0)
        := (others => '0');

    signal push_data : std_logic_vector(15 downto 0)
        := (others => '0');

    signal push_valid : std_logic := '0';
    signal push_ready : std_logic;

    signal pop_channel : std_logic_vector(2 downto 0);
    signal pop_valid : std_logic;
    signal pop_ready : std_logic;

    signal out_channel : std_logic_vector(2 downto 0);
    signal out_data : std_logic_vector(15 downto 0);
    signal out_valid : std_logic;
    signal out_ready : std_logic;

    signal empty_flags : std_logic_vector(7 downto 0);

    signal levels : std_logic_vector(127 downto 0);

    -- Actual DDR sample staging interface.

    signal ddr_want : std_logic_vector(7 downto 0);
    signal ddr_take : std_logic_vector(7 downto 0);
    signal ddr_valid : std_logic_vector(7 downto 0);
    signal ddr_data : std_logic_vector(127 downto 0);

    signal quiescent : std_logic_vector(7 downto 0);

    signal physical_idle : std_logic_vector(7 downto 0)
        := (others => '1');

    signal scheduler_idle : std_logic_vector(7 downto 0);

    signal sample_error : std_logic;

    -- Source configuration and scheduler requests.

    signal mode_valid : std_logic_vector(7 downto 0)
        := (others => '0');

    signal mode_ddr : std_logic_vector(7 downto 0)
        := (others => '0');

    signal mode_safe : std_logic_vector(7 downto 0)
        := (others => '1');

    signal mode_ready : std_logic_vector(7 downto 0);
    signal mode_done : std_logic_vector(7 downto 0);
    signal source_ddr : std_logic_vector(7 downto 0);

    signal quiesce : std_logic_vector(7 downto 0)
        := (others => '0');

    signal want : std_logic_vector(7 downto 0)
        := (others => '0');

    signal req_channel : std_logic_vector(2 downto 0)
        := (others => '0');

    signal req_addr : std_logic_vector(6 downto 0)
        := (others => '0');

    signal req_valid : std_logic := '0';
    signal req_ready : std_logic;

    signal rsp_channel : std_logic_vector(2 downto 0);
    signal rsp_data : std_logic_vector(15 downto 0);
    signal rsp_valid : std_logic;

    signal rsp_ready : std_logic := '0';

    signal busy : std_logic_vector(7 downto 0);

    -- Independent transaction accounting.

    signal load_done : std_logic := '0';

    signal load_ch : std_logic_vector(2 downto 0)
        := (others => '0');

    signal load_period : std_logic_vector(31 downto 0)
        := (others => '0');

    signal start_valid : std_logic := '0';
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

    signal req_count : natural := 0;
    signal rsp_count : natural := 0;
    signal bram_count : natural := 0;
    signal ddr_count : natural := 0;

    signal push_count : natural := 0;
    signal pop_count : natural := 0;
    signal fifo_rsp_count : natural := 0;

    function bram_value(
        ch : natural;
        addr : natural
    ) return std_logic_vector is

    begin

        return std_logic_vector(
            to_unsigned(
                16#4000#+ch*128+addr,
                16
            )
        );

    end function;

    function first_ddr(
        ch : natural
    ) return std_logic_vector is

    begin

        return std_logic_vector(
            to_unsigned(16#9000#+ch,16)
        );

    end function;

    function second_ddr(
        ch : natural
    ) return std_logic_vector is

    begin

        return std_logic_vector(
            to_unsigned(16#A000#+ch,16)
        );

    end function;

begin

    clk <= not clk after 5 ns;
    resetn <= not rst;

    -- Model scheduler inactivity conservatively:
    -- a pending source response is not physically idle.

    scheduler_idle <= physical_idle and not busy;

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

    fifo : entity work.waveform_prefetch_bank

        generic map (
            G_DEPTH => 256
        )

        port map (

            CLK_I => clk,
            RST_I => rst,

            PUSH_CHANNEL_I => push_channel,
            PUSH_DATA_I => push_data,
            PUSH_VALID_I => push_valid,
            PUSH_READY_O => push_ready,

            POP_CHANNEL_I => pop_channel,
            POP_VALID_I => pop_valid,
            POP_READY_O => pop_ready,

            OUT_CHANNEL_O => out_channel,
            OUT_DATA_O => out_data,
            OUT_VALID_O => out_valid,
            OUT_READY_I => out_ready,

            CLEAR_CHANNEL_I => "000",
            CLEAR_VALID_I => '0',
            CLEAR_READY_O => open,

            LEVELS_O => levels,
            EMPTY_O => empty_flags,
            FULL_O => open

        );

    staging : entity work.dac_ddr_sample_interface

        port map (

            CLK_I => clk,
            RST_I => rst,

            FETCH_WANT_I => ddr_want,
            FIFO_EMPTY_I => empty_flags,

            POP_CHANNEL_O => pop_channel,
            POP_VALID_O => pop_valid,
            POP_READY_I => pop_ready,

            OUT_CHANNEL_I => out_channel,
            OUT_DATA_I => out_data,
            OUT_VALID_I => out_valid,
            OUT_READY_O => out_ready,

            SAMPLE_DATA_O => ddr_data,
            SAMPLE_VALID_O => ddr_valid,
            SAMPLE_TAKE_I => ddr_take,

            QUIESCE_REQ_I => quiesce,
            DAC_IDLE_I => scheduler_idle,

            QUIESCENT_O => quiescent,

            PROTOCOL_ERROR_O => sample_error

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
            LOAD_DONE_I => load_done,
            LOAD_CHANNEL_I => load_ch,
            LOAD_FLAGS_I => x"02",
            LOAD_SAMPLE_COUNT_I => x"02",
            LOAD_SAMPLE_PERIOD_TICKS_I => load_period,

            STOP_CHANNEL_VALID_I => '0',
            STOP_CHANNEL_I => "000",

            START_MASK_VALID_I => start_valid,
            START_MASK_I => x"03",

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

            FETCH_WANT_O => want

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
                                assert frame_data = x"9001"
                                    severity failure;

                            when 1 =>
                                assert frame_data = x"A001"
                                    severity failure;

                            when 2 =>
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

                    if ldac_pulses = 0 then

                        assert pending_data = x"03"
                            report "First samples not synchronized"
                            severity failure;

                    end if;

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

    monitor : process(clk)

        variable takes : natural;
        variable ch : natural range 0 to 7;

    begin

        if rising_edge(clk) then

            if rst = '1' then

                req_count <= 0;
                rsp_count <= 0;
                bram_count <= 0;
                ddr_count <= 0;

                push_count <= 0;
                pop_count <= 0;
                fifo_rsp_count <= 0;

            else

                assert sample_error = '0'
                    report "Unexpected real FIFO protocol error"
                    severity failure;

                takes := 0;

                for i in 0 to 7 loop

                    if ddr_take(i) = '1' then

                        takes := takes+1;

                        assert ddr_valid(i) = '1' and
                               source_ddr(i) = '1' and
                               quiesce(i) = '0'
                            severity failure;

                    end if;

                end loop;

                if req_valid = '1' and req_ready = '1' then

                    req_count <= req_count+1;

                    ch := to_integer(unsigned(req_channel));

                    if source_ddr(ch) = '1' then

                        assert takes = 1 and
                               ddr_take(ch) = '1' and
                               mem_en = '0'
                            severity failure;

                    else

                        assert takes = 0 and
                               mem_en = '1'
                            severity failure;

                    end if;

                else

                    assert takes = 0 and mem_en = '0'
                        severity failure;

                end if;

                if mem_en = '1' then
                    bram_count <= bram_count+1;
                end if;

                ddr_count <= ddr_count+takes;

                if rsp_valid = '1' and rsp_ready = '1' then
                    rsp_count <= rsp_count+1;
                end if;

                if push_valid = '1' and push_ready = '1' then
                    push_count <= push_count+1;
                end if;

                if pop_valid = '1' and pop_ready = '1' then

                    assert quiesce(
                        to_integer(unsigned(pop_channel))
                    ) = '0'
                        severity failure;

                    pop_count <= pop_count+1;

                end if;

                if out_valid = '1' and out_ready = '1' then

                    fifo_rsp_count <= fifo_rsp_count+1;

                end if;

            end if;

        end if;

    end process;

    stimulus : process

        procedure step is
        begin

            wait until rising_edge(clk);
            wait for 1 ns;

        end procedure;

        procedure write_bram(
            ch : natural;
            addr : natural
        ) is

        begin

            wr_channel <= std_logic_vector(to_unsigned(ch,3));
            wr_addr <= std_logic_vector(to_unsigned(addr,7));
            wr_data <= bram_value(ch,addr);
            wr_en <= '1';

            step;

            wr_en <= '0';

        end procedure;

        procedure push_sample(
            ch : natural;
            value : std_logic_vector(15 downto 0)
        ) is

        begin

            push_channel <= std_logic_vector(to_unsigned(ch,3));
            push_data <= value;
            push_valid <= '1';

            wait for 1 ns;

            for cycle in 1 to 100 loop
                exit when push_ready = '1';
                step;
            end loop;

            assert push_ready = '1'
                severity failure;

            step;

            push_valid <= '0';

        end procedure;

        procedure load_descriptor(
            ch : natural;
            period : natural
        ) is

        begin

            load_ch <= std_logic_vector(to_unsigned(ch,3));
            load_period <= std_logic_vector(to_unsigned(period,32));
            load_done <= '1';

            step;

            load_done <= '0';

        end procedure;

        variable stable_frames : natural;
        variable stable_wire : natural;

    begin

        step;
        step;

        rst <= '0';
        step;

        -- CH0 uses the original two-sample BRAM waveform.

        write_bram(0,0);
        write_bram(0,1);

        -- Configure CH1 as DDR. Other channels remain BRAM.

        mode_ddr <= x"02";
        mode_valid <= x"02";

        wait for 1 ns;

        assert mode_ready(1) = '1'
            severity failure;

        step;

        mode_valid <= x"00";
        mode_safe <= x"00";

        assert source_ddr = x"02"
            severity failure;

        -- Initially provide only two DDR samples.

        push_sample(1,x"9001");
        push_sample(1,x"A001");

        load_descriptor(0,800);
        load_descriptor(1,1200);

        assert valid_mask = x"03" and
               armed_mask = x"03" and
               active_mask = x"00"
            severity failure;

        assert req_count = 0
            severity failure;

        report "REAL_MIXED_DESCRIPTORS_ARMED_PASS";

        -- Both channels must start on one LDAC update.

        start_valid <= '1';
        step;
        start_valid <= '0';

        for cycle in 1 to 2000 loop

            step;
            exit when applied0 = 1 and applied1 = 1;

        end loop;

        assert applied0 = 1 and
               applied1 = 1 and
               ldac_pulses = 1 and
               wire_count = 2 and
               req_count = 2 and
               rsp_count = 2
            report "Synchronized mixed-source start failed"
            severity failure;

        report "REAL_MIXED_SOURCE_SYNCHRONIZED_START_PASS";
        report "REAL_SPI_FIRST_BATCH_PASS";

        -- The second DDR sample must be applied in order.

        for cycle in 1 to 4000 loop

            step;
            exit when applied1 = 2;

        end loop;

        assert applied1 = 2 and
               frames1 = 2 and
               ddr_count = 2
            severity failure;

        report "REAL_DDR_SCHEDULED_SECOND_SAMPLE_PASS";

        -- DDR is now starved. BRAM must continue running.

        for cycle in 1 to 5000 loop

            step;

            assert frames1 = 2 and
                   applied1 = 2 and
                   ddr_count = 2
                report "Invalid DDR consumption during starvation"
                severity failure;

            exit when applied0 >= 5;

        end loop;

        assert applied0 >= 5 and
               applied1 = 2 and
               empty_flags(1) = '1' and
               ddr_valid(1) = '0' and
               active_mask(1) = '1'
            severity failure;

        report "BRAM_PROGRESS_DURING_DDR_STARVATION_PASS";
        report "NO_DDR_TO_BRAM_FALLBACK_IN_SCHEDULER_PASS";

        -- Deliver a third sample after the DDR stall.

        push_sample(1,x"BEEF");

        for cycle in 1 to 3000 loop

            step;
            exit when applied1 = 3;

        end loop;

        assert applied1 = 3 and
               frames1 = 3 and
               ddr_count = 3
            report "DDR scheduler did not recover"
            severity failure;

        report "REAL_DDR_SCHEDULER_STARVATION_RECOVERY_PASS";

        -- Wait for the current batch to finish.
        -- This is a legacy scheduler stop test, not yet
        -- the coordinated DDR lifecycle stop handshake.

        for cycle in 1 to 3000 loop

            step;
            exit when sched_busy = '0';

        end loop;

        assert sched_busy = '0' and
               spi_busy = '0' and
               ldac_n = '1'
            severity failure;

        stop_valid <= '1';
        step;
        stop_valid <= '0';

        for cycle in 1 to 3000 loop

            step;

            exit when zero_applied = 2 and
                      sched_busy = '0';

        end loop;

        assert zero_frames = 2 and
               zero_applied = 2 and
               active_mask = x"00" and
               spi_busy = '0' and
               ldac_n = '1'
            report "Legacy stop-to-zero operation failed"
            severity failure;

        report "REAL_SPI_STOP_TO_ZERO_PASS";

        stable_frames := req_count;
        stable_wire := wire_count;

        for cycle in 1 to 200 loop

            step;

            assert req_count = stable_frames and
                   wire_count = stable_wire and
                   sched_busy = '0' and
                   active_mask = x"00"
                severity failure;

        end loop;

        assert req_count = rsp_count and
               req_count = bram_count+ddr_count and
               bram_count = frames0 and
               frames0 = applied0 and
               frames1 = applied1 and
               ddr_count = 3 and
               push_count = 3 and
               pop_count = 3 and
               fifo_rsp_count = 3 and
               wire_count = req_count+2 and
               sample_error = '0'
            report "Final scheduler transaction mismatch"
            severity failure;

        assert empty_flags = x"FF" and
               ddr_valid = x"00" and
               busy = x"00"
            severity failure;

        report "REAL_SPI_SERIAL_WORDS_EXACT_PASS";
        report "REAL_LDAC_BATCH_ACCOUNTING_PASS";
        report "SCHEDULER_NO_DUPLICATED_SAMPLE_PASS";
        report "LEGACY_STOP_NO_RESTART_PASS";

        report "TASK69_BRAM_APPLIED_SAMPLES=" &
               integer'image(applied0);

        report "TASK69_DDR_APPLIED_SAMPLES=" &
               integer'image(applied1);

        report "TASK69_SOURCE_REQUESTS=" &
               integer'image(req_count);

        report "TASK69_SOURCE_RESPONSES=" &
               integer'image(rsp_count);

        report "TASK69_SPI_FRAMES=" &
               integer'image(wire_count);

        report "TASK69_LDAC_PULSES=" &
               integer'image(ldac_pulses);

        report "TASK69_ZERO_UPDATES=" &
               integer'image(zero_applied);

        report "DAC_PHASE2_SCHEDULER_TEST_PASS";

        std.env.stop;
        wait;

    end process;

    watchdog : process
    begin

        wait for 1 ms;

        assert false
            report "Real sample sources watchdog timeout"
            severity failure;

        wait;

    end process;

end architecture;
