library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_dac_real_sample_sources is
end entity;

architecture sim of tb_dac_real_sample_sources is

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

        procedure accept_request is
        begin

            wait for 1 ns;

            for cycle in 1 to 100 loop
                exit when req_ready = '1';
                step;
            end loop;

            assert req_ready = '1'
                report "Source request acceptance timeout"
                severity failure;

            step;

            req_valid <= '0';

        end procedure;

        procedure await_response(
            ch : natural;
            value : std_logic_vector(15 downto 0)
        ) is

        begin

            for cycle in 1 to 100 loop
                exit when rsp_valid = '1';
                step;
            end loop;

            assert rsp_valid = '1' and
                   rsp_channel =
                       std_logic_vector(to_unsigned(ch,3)) and
                   rsp_data = value
                report "Real source data mismatch"
                severity failure;

        end procedure;

        procedure retire_response is
        begin

            rsp_ready <= '1';
            step;
            rsp_ready <= '0';

            assert rsp_valid = '0' and busy = x"00"
                severity failure;

        end procedure;

        procedure read_sample(
            ch : natural;
            addr : natural;
            value : std_logic_vector(15 downto 0)
        ) is

        begin

            req_channel <= std_logic_vector(to_unsigned(ch,3));
            req_addr <= std_logic_vector(to_unsigned(addr,7));
            req_valid <= '1';

            accept_request;
            await_response(ch,value);
            retire_response;

        end procedure;

    begin

        step;
        step;

        rst <= '0';
        step;

        assert source_ddr = x"00" and
               empty_flags = x"FF"
            severity failure;

        -- Test 1: write and read actual legacy memory.

        for ch in 0 to 7 loop

            write_bram(ch,0);
            write_bram(ch,127);

        end loop;

        for ch in 0 to 7 loop

            read_sample(
                ch,
                127,
                bram_value(ch,127)
            );

        end loop;

        assert req_count = 8 and
               rsp_count = 8 and
               bram_count = 8 and
               ddr_count = 0 and
               pop_count = 0
            severity failure;

        report "REAL_LEGACY_BRAM_ALL_EIGHT_CHANNELS_PASS";

        -- Test 2: select DDR for odd channels.

        mode_ddr <= x"AA";
        mode_valid <= x"FF";

        wait for 1 ns;

        assert mode_ready = x"FF"
            severity failure;

        step;

        mode_valid <= x"00";

        assert source_ddr = x"AA" and
               mode_done = x"FF"
            severity failure;

        -- Push two uniquely identifiable samples per
        -- DDR channel into the actual prefetch bank.

        for ch in 0 to 7 loop

            if ch mod 2 = 1 then

                push_sample(ch,first_ddr(ch));
                push_sample(ch,second_ddr(ch));

            end if;

        end loop;

        want <= x"FF";

        for cycle in 1 to 100 loop

            step;
            exit when ddr_valid = x"AA";

        end loop;

        assert ddr_valid = x"AA" and
               ddr_want = x"AA" and
               pop_count = 4 and
               fifo_rsp_count = 4
            severity failure;

        for ch in 0 to 7 loop

            if ch mod 2 = 1 then

                assert ddr_data(
                    16*ch+15 downto 16*ch
                ) = first_ddr(ch)
                    severity failure;

            end if;

        end loop;

        report "REAL_DDR_FIRST_SAMPLE_STAGING_PASS";

        -- Interleave all eight channels.

        for ch in 0 to 7 loop

            if ch mod 2 = 0 then

                read_sample(
                    ch,
                    0,
                    bram_value(ch,0)
                );

            else

                read_sample(
                    ch,
                    0,
                    first_ddr(ch)
                );

            end if;

        end loop;

        assert req_count = 16 and
               rsp_count = 16 and
               bram_count = 12 and
               ddr_count = 4
            severity failure;

        report "REAL_MIXED_BRAM_DDR_PLAYBACK_PASS";

        -- Wait for second samples to be staged.

        for cycle in 1 to 100 loop

            step;
            exit when ddr_valid = x"AA";

        end loop;

        assert ddr_valid = x"AA" and
               empty_flags = x"FF" and
               pop_count = 8 and
               fifo_rsp_count = 8
            severity failure;

        want <= x"00";

        for ch in 0 to 7 loop

            if ch mod 2 = 1 then

                read_sample(
                    ch,
                    0,
                    second_ddr(ch)
                );

            end if;

        end loop;

        assert req_count = 20 and
               rsp_count = 20 and
               ddr_count = 8 and
               ddr_valid = x"00" and
               quiescent = x"FF"
            severity failure;

        report "REAL_DDR_SEQUENCE_AND_ORDER_PASS";

        -- Test 3: a DDR request while FIFO is empty.

        req_channel <= "001";
        req_addr <= "1111111";
        req_valid <= '1';

        want(1) <= '1';
        mode_safe(1) <= '0';

        for cycle in 1 to 20 loop

            step;

            assert req_ready = '0' and
                   mem_en = '0' and
                   rsp_valid = '0' and
                   ddr_take = x"00" and
                   pop_count = 8 and
                   req_count = 20
                report "DDR starvation caused invalid consumption"
                severity failure;

        end loop;

        report "REAL_DDR_STARVATION_NO_FALLBACK_PASS";

        -- Supply a new sample after starvation.

        push_sample(1,x"BEEF");

        accept_request;

        want(1) <= '0';

        await_response(1,x"BEEF");

        assert ddr_count = 9 and
               req_count = 21 and
               bram_count = 12
            severity failure;

        report "REAL_DDR_STARVATION_RECOVERY_PASS";

        -- Test 4: stop after source acceptance.
        -- Hold the response under scheduler backpressure.

        quiesce(1) <= '1';
        physical_idle(1) <= '0';

        mode_ddr(1) <= '0';
        mode_valid(1) <= '1';

        for cycle in 1 to 16 loop

            step;

            assert rsp_valid = '1' and
                   rsp_channel = "001" and
                   rsp_data = x"BEEF" and
                   busy(1) = '1' and
                   quiescent(1) = '0' and
                   mode_ready(1) = '0'
                report "Committed source response corrupted"
                severity failure;

        end loop;

        report "REAL_COMMITTED_RESPONSE_STOP_STABILITY_PASS";

        retire_response;

        assert quiescent(1) = '0'
            severity failure;

        physical_idle(1) <= '1';

        wait for 1 ns;

        assert quiescent(1) = '1' and
               mode_ready(1) = '0'
            severity failure;

        report "SOURCE_RESPONSE_AND_PHYSICAL_IDLE_GUARD_PASS";

        -- External lifecycle permission becomes safe.

        quiesce(1) <= '0';
        mode_safe(1) <= '1';

        wait for 1 ns;

        assert mode_ready(1) = '1'
            severity failure;

        step;

        mode_valid <= x"00";

        assert source_ddr = x"A8" and
               mode_done(1) = '1'
            severity failure;

        read_sample(
            1,
            127,
            bram_value(1,127)
        );

        report "REAL_DDR_TO_BRAM_SWITCH_PASS";

        -- Test 5: an unconsumed staged DDR sample.
        -- Stop must discard it without a selector take.

        push_sample(3,x"CAFE");

        want(3) <= '1';

        for cycle in 1 to 100 loop

            step;
            exit when ddr_valid(3) = '1';

        end loop;

        assert ddr_valid(3) = '1' and
               ddr_data(63 downto 48) = x"CAFE" and
               empty_flags(3) = '1'
            severity failure;

        quiesce(3) <= '1';
        want(3) <= '0';

        wait for 1 ns;

        assert ddr_valid(3) = '0' and
               quiescent(3) = '0'
            severity failure;

        step;

        assert ddr_valid = x"00" and
               quiescent(3) = '1'
            severity failure;

        quiesce(3) <= '0';

        for cycle in 1 to 20 loop
            step;
        end loop;

        assert req_count = 22 and
               rsp_count = 22 and
               bram_count = 13 and
               ddr_count = 9 and
               push_count = 10 and
               pop_count = 10 and
               fifo_rsp_count = 10 and
               empty_flags = x"FF" and
               levels = (levels'range => '0') and
               ddr_valid = x"00" and
               sample_error = '0' and
               busy = x"00" and
               quiescent = x"FF"
            report "Final real source accounting mismatch"
            severity failure;

        report "REAL_STAGED_SAMPLE_STOP_DISCARD_PASS";
        report "NO_STALE_OR_DUPLICATED_SAMPLE_PASS";

        report "TASK68_TOTAL_REQUESTS=" &
               integer'image(req_count);

        report "TASK68_TOTAL_RESPONSES=" &
               integer'image(rsp_count);

        report "TASK68_TOTAL_BRAM_READS=" &
               integer'image(bram_count);

        report "TASK68_TOTAL_DDR_TAKES=" &
               integer'image(ddr_count);

        report "TASK68_TOTAL_FIFO_PUSHES=" &
               integer'image(push_count);

        report "TASK68_TOTAL_FIFO_POPS=" &
               integer'image(pop_count);

        report "TASK68_TOTAL_FIFO_RESPONSES=" &
               integer'image(fifo_rsp_count);

        report "TASK68_INTENTIONALLY_DISCARDED_SAMPLES=1";

        report "DAC_REAL_SAMPLE_SOURCES_TEST_PASS";

        std.env.stop;
        wait;

    end process;

    watchdog : process
    begin

        wait for 100 us;

        assert false
            report "Real sample sources watchdog timeout"
            severity failure;

        wait;

    end process;

end architecture;
