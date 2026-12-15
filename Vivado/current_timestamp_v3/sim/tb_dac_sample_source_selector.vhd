library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_dac_sample_source_selector is
end entity;

architecture sim of tb_dac_sample_source_selector is

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal mode_valid : std_logic_vector(7 downto 0)
        := (others => '0');

    signal mode_ddr : std_logic_vector(7 downto 0)
        := (others => '0');

    signal mode_safe : std_logic_vector(7 downto 0)
        := (others => '1');

    signal mode_ready : std_logic_vector(7 downto 0);
    signal mode_done  : std_logic_vector(7 downto 0);
    signal source_ddr : std_logic_vector(7 downto 0);

    signal quiesce : std_logic_vector(7 downto 0)
        := (others => '0');

    signal req_channel : std_logic_vector(2 downto 0)
        := (others => '0');

    signal req_addr : std_logic_vector(6 downto 0)
        := (others => '0');

    signal req_valid : std_logic := '0';
    signal req_ready : std_logic;

    signal mem_en : std_logic;
    signal mem_channel : std_logic_vector(2 downto 0);
    signal mem_addr : std_logic_vector(6 downto 0);

    signal mem_data : std_logic_vector(15 downto 0)
        := (others => '0');

    signal mem_valid : std_logic := '0';

    signal want : std_logic_vector(7 downto 0)
        := (others => '0');

    signal ddr_want : std_logic_vector(7 downto 0);

    signal ddr_data : std_logic_vector(127 downto 0)
        := (others => '0');

    signal ddr_valid : std_logic_vector(7 downto 0)
        := (others => '0');

    signal ddr_take : std_logic_vector(7 downto 0);

    signal rsp_channel : std_logic_vector(2 downto 0);
    signal rsp_data : std_logic_vector(15 downto 0);
    signal rsp_valid : std_logic;

    signal rsp_ready : std_logic := '0';

    signal busy : std_logic_vector(7 downto 0);

    signal req_count : natural := 0;
    signal rsp_count : natural := 0;
    signal bram_count : natural := 0;
    signal ddr_count : natural := 0;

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

    function ddr_value(
        ch : natural
    ) return std_logic_vector is

    begin

        return std_logic_vector(
            to_unsigned(16#9000#+ch,16)
        );

    end function;

begin

    clk <= not clk after 5 ns;

    dut : entity work.dac_sample_source_selector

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

    -- Model the original one-cycle synchronous BRAM.

    bram_model : process(clk)
    begin

        if rising_edge(clk) then

            if rst = '1' then

                mem_valid <= '0';
                mem_data <= (others => '0');

            else

                mem_valid <= mem_en;

                if mem_en = '1' then

                    mem_data <= bram_value(
                        to_integer(unsigned(mem_channel)),
                        to_integer(unsigned(mem_addr))
                    );

                end if;

            end if;

        end if;

    end process;

    -- Independent handshake accounting.

    monitor : process(clk)

        variable take_n : natural;
        variable ch : natural range 0 to 7;

    begin

        if rising_edge(clk) then

            if rst = '1' then

                req_count <= 0;
                rsp_count <= 0;
                bram_count <= 0;
                ddr_count <= 0;

            else

                take_n := 0;

                for i in 0 to 7 loop

                    if ddr_take(i) = '1' then

                        take_n := take_n+1;

                        assert ddr_valid(i) = '1' and
                               source_ddr(i) = '1'
                            report "Invalid DDR take"
                            severity failure;

                    end if;

                end loop;

                assert take_n <= 1
                    report "Multiple DDR samples consumed"
                    severity failure;

                if req_valid = '1' and req_ready = '1' then

                    req_count <= req_count+1;

                    ch := to_integer(unsigned(req_channel));

                    assert quiesce(ch) = '0'
                        report "Request accepted during stop"
                        severity failure;

                    if source_ddr(ch) = '0' then

                        assert mem_en = '1' and
                               take_n = 0 and
                               mem_channel = req_channel and
                               mem_addr = req_addr
                            report "Incorrect BRAM routing"
                            severity failure;

                    else

                        assert mem_en = '0' and
                               take_n = 1 and
                               ddr_take(ch) = '1'
                            report "Incorrect DDR routing"
                            severity failure;

                    end if;

                else

                    assert mem_en = '0' and take_n = 0
                        report "Unsolicited memory consumption"
                        severity failure;

                end if;

                if mem_en = '1' then
                    bram_count <= bram_count+1;
                end if;

                ddr_count <= ddr_count+take_n;

                if rsp_valid = '1' and rsp_ready = '1' then
                    rsp_count <= rsp_count+1;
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

        procedure request_sample(
            ch : natural;
            addr : natural
        ) is

        begin

            req_channel <= std_logic_vector(
                to_unsigned(ch,3)
            );

            req_addr <= std_logic_vector(
                to_unsigned(addr,7)
            );

            req_valid <= '1';

            wait for 1 ns;

            for cycle in 1 to 100 loop
                exit when req_ready = '1';
                step;
            end loop;

            assert req_ready = '1'
                report "Request acceptance timeout"
                severity failure;

            step;

            req_valid <= '0';

            assert busy(ch) = '1'
                severity failure;

        end procedure;

        procedure await_response(
            ch : natural;
            expected : std_logic_vector(15 downto 0)
        ) is

        begin

            for cycle in 1 to 100 loop
                exit when rsp_valid = '1';
                step;
            end loop;

            assert rsp_valid = '1'
                report "Sample response timeout"
                severity failure;

            assert rsp_channel =
                   std_logic_vector(to_unsigned(ch,3)) and
                   rsp_data = expected
                report "Incorrect selected sample"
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

    begin

        for ch in 0 to 7 loop

            ddr_data(16*ch+15 downto 16*ch) <=
                ddr_value(ch);

        end loop;

        step;
        step;

        rst <= '0';
        step;

        assert source_ddr = x"00" and
               mode_ready = x"FF" and
               busy = x"00"
            severity failure;

        report "DEFAULT_LEGACY_BRAM_MODE_PASS";

        -- ==================================================
        -- Test 1: all eight channels retain BRAM operation.
        -- DDR valid data must never override BRAM selection.
        -- ==================================================

        ddr_valid <= x"FF";

        for ch in 0 to 7 loop

            request_sample(ch,11+ch);

            await_response(
                ch,
                bram_value(ch,11+ch)
            );

            retire_response;

        end loop;

        assert req_count = 8 and
               rsp_count = 8 and
               bram_count = 8 and
               ddr_count = 0
            severity failure;

        report "ALL_EIGHT_LEGACY_BRAM_CHANNELS_PASS";

        -- ==================================================
        -- Test 2: independent mixed BRAM / DDR source mode.
        -- ==================================================

        mode_valid <= x"FF";
        mode_ddr <= x"AA";

        wait for 1 ns;

        assert mode_ready = x"FF"
            severity failure;

        step;

        mode_valid <= x"00";

        assert source_ddr = x"AA" and
               mode_done = x"FF"
            severity failure;

        step;

        assert mode_done = x"00"
            severity failure;

        want <= x"FF";

        wait for 1 ns;

        assert ddr_want = x"AA"
            report "Prefetch routed to incorrect source"
            severity failure;

        want <= x"00";
        step;

        for ch in 0 to 7 loop

            request_sample(ch,73);

            if ch mod 2 = 0 then

                await_response(
                    ch,
                    bram_value(ch,73)
                );

            else

                await_response(
                    ch,
                    ddr_value(ch)
                );

            end if;

            retire_response;

        end loop;

        assert req_count = 16 and
               rsp_count = 16 and
               bram_count = 12 and
               ddr_count = 4
            severity failure;

        report "INDEPENDENT_CHANNEL_SOURCE_SELECTION_PASS";
        report "MIXED_BRAM_DDR_EXACT_DATA_PASS";
        report "DDR_PREFETCH_SOURCE_FILTER_PASS";

        -- ==================================================
        -- Test 3: DDR unavailable.
        -- No legacy fallback and no premature take.
        -- A requested mode change is unsafe while active.
        -- ==================================================

        req_channel <= "001";
        req_addr <= "1010101";

        ddr_valid(1) <= '0';
        req_valid <= '1';

        mode_safe(1) <= '0';
        mode_valid(1) <= '1';
        mode_ddr(1) <= '0';

        want(1) <= '1';

        for cycle in 1 to 20 loop

            step;

            assert req_ready = '0' and
                   mem_en = '0' and
                   ddr_take = x"00" and
                   rsp_valid = '0' and
                   source_ddr(1) = '1' and
                   mode_ready(1) = '0' and
                   mode_done(1) = '0' and
                   ddr_want(1) = '1'
                report "DDR starvation or unsafe mode switch"
                severity failure;

        end loop;

        assert req_count = 16
            severity failure;

        report "DDR_NOT_READY_NO_BRAM_FALLBACK_PASS";
        report "ACTIVE_MODE_SWITCH_BLOCK_PASS";

        -- Original mode is still DDR when data arrives.

        ddr_valid(1) <= '1';

        wait for 1 ns;

        assert req_ready = '1' and
               ddr_take = x"02" and
               mem_en = '0'
            severity failure;

        step;

        req_valid <= '0';
        want(1) <= '0';

        -- Model removal of the consumed staged sample.

        ddr_valid(1) <= '0';

        await_response(1,ddr_value(1));

        -- Make the external safety input permissive,
        -- but a pending response must still block switching.

        mode_safe(1) <= '1';

        for cycle in 1 to 20 loop

            step;

            assert rsp_valid = '1' and
                   rsp_channel = "001" and
                   rsp_data = ddr_value(1) and
                   busy = x"02" and
                   source_ddr(1) = '1' and
                   mode_ready(1) = '0' and
                   mode_done(1) = '0'
                report "Pending response was corrupted"
                severity failure;

        end loop;

        report "PENDING_RESPONSE_MODE_SWITCH_BLOCK_PASS";
        report "RESPONSE_BACKPRESSURE_STABILITY_PASS";

        retire_response;

        -- Hold the requested mode change until accepted.
        -- A read targeting the same channel must wait.

        req_channel <= "001";
        req_addr <= "0001001";
        req_valid <= '1';

        wait for 1 ns;

        assert mode_ready(1) = '1' and
               req_ready = '0' and
               mem_en = '0' and
               ddr_take = x"00"
            report "Source change lost priority"
            severity failure;

        step;

        mode_valid <= x"00";

        assert source_ddr(1) = '0' and
               mode_done(1) = '1'
            severity failure;

        wait for 1 ns;

        assert req_ready = '1' and
               mem_en = '1'
            severity failure;

        step;

        req_valid <= '0';

        await_response(1,bram_value(1,9));
        retire_response;

        report "MODE_CHANGE_READ_PRIORITY_PASS";
        report "SAFE_DDR_TO_BRAM_SWITCH_PASS";

        -- ==================================================
        -- Test 4: stop before request acceptance.
        -- ==================================================

        quiesce(3) <= '1';
        want(3) <= '1';

        req_channel <= "011";
        req_valid <= '1';

        wait for 1 ns;

        assert req_ready = '0' and
               ddr_take = x"00" and
               ddr_want(3) = '0' and
               mem_en = '0'
            severity failure;

        for cycle in 1 to 8 loop

            step;

            assert req_ready = '0' and
                   rsp_valid = '0'
                severity failure;

        end loop;

        -- Coordinated stop cancels this unaccepted request.

        req_valid <= '0';
        want(3) <= '0';
        quiesce(3) <= '0';

        step;

        report "STOP_BLOCKS_NEW_SOURCE_REQUEST_PASS";
        report "STOP_BLOCKS_DDR_PREFETCH_PASS";

        -- ==================================================
        -- Test 5: stop after DDR sample acceptance.
        -- Already committed responses must remain visible.
        -- ==================================================

        request_sample(3,0);
        ddr_valid(3) <= '0';

        await_response(3,ddr_value(3));

        quiesce(3) <= '1';

        mode_ddr(3) <= '0';
        mode_valid(3) <= '1';

        -- An unrelated channel can change source safely.

        mode_ddr(5) <= '0';
        mode_valid(5) <= '1';

        step;

        mode_valid(5) <= '0';

        assert source_ddr(5) = '0' and
               mode_done(5) = '1' and
               source_ddr(3) = '1' and
               mode_ready(3) = '0'
            severity failure;

        for cycle in 1 to 12 loop

            step;

            assert rsp_valid = '1' and
                   rsp_channel = "011" and
                   rsp_data = ddr_value(3) and
                   busy(3) = '1' and
                   mode_ready(3) = '0'
                severity failure;

        end loop;

        retire_response;

        assert mode_ready(3) = '0'
            severity failure;

        quiesce(3) <= '0';

        wait for 1 ns;

        assert mode_ready(3) = '1'
            severity failure;

        step;

        mode_valid <= x"00";

        assert source_ddr(3) = '0' and
               mode_done(3) = '1'
            severity failure;

        report "COMMITTED_RESPONSE_DRAIN_ON_STOP_PASS";
        report "UNRELATED_CHANNEL_MODE_CHANGE_PASS";
        report "QUIESCENCE_MODE_SWITCH_PROTECTION_PASS";

        -- ==================================================
        -- Final accounting.
        -- 19 requests, 19 responses, one source per request.
        -- ==================================================

        assert req_count = 19 and
               rsp_count = 19 and
               bram_count = 13 and
               ddr_count = 6 and
               req_count = bram_count+ddr_count
            report "Final source transaction mismatch"
            severity failure;

        report "TOTAL_SCHEDULER_REQUESTS=" &
               integer'image(req_count);

        report "TOTAL_SCHEDULER_RESPONSES=" &
               integer'image(rsp_count);

        report "TOTAL_BRAM_READS=" &
               integer'image(bram_count);

        report "TOTAL_DDR_SAMPLE_TAKES=" &
               integer'image(ddr_count);

        report "EXACTLY_ONE_SOURCE_PER_REQUEST_PASS";

        rst <= '1';
        step;

        assert source_ddr = x"00" and
               mode_ready = x"00" and
               mode_done = x"00" and
               busy = x"00" and
               rsp_valid = '0' and
               mem_en = '0' and
               ddr_take = x"00"
            severity failure;

        rst <= '0';
        step;

        assert source_ddr = x"00" and
               mode_ready = x"FF"
            severity failure;

        report "SOURCE_SELECTOR_RESET_RECOVERY_PASS";
        report "DAC_SAMPLE_SOURCE_SELECTOR_TEST_PASS";

        std.env.stop;
        wait;

    end process;

    watchdog : process
    begin

        wait for 100 us;

        assert false
            report "Source selector watchdog timeout"
            severity failure;

        wait;

    end process;

end architecture;
