library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

library HPU_lib;
use HPU_lib.aer_pkg.all;

library datapath_lib;

entity tb_paer_timestamp_arbiter is
end entity;

architecture sim of tb_paer_timestamp_arbiter is

    constant N : positive := 4;
    constant EVENTS_PER_CH : positive := 5;

    signal clk   : std_logic := '0';
    signal rst_n : std_logic := '0';

    signal src : t_PaerSrc_array(0 to N-1);
    signal dst : t_PaerDst_array(0 to N-1);

    signal times : std_logic_vector(N*64-1 downto 0);

    signal out_data : std_logic_vector(31 downto 0);
    signal out_time : std_logic_vector(63 downto 0);

    signal out_valid : std_logic;
    signal out_ready : std_logic := '0';

    type count_array is array (0 to N-1) of natural;

    signal offered : count_array := (others => 0);
    signal sent    : count_array := (others => 0);

    signal total_received : natural := 0;

    signal single_src : t_PaerSrc_array(0 to 0);
    signal single_dst : t_PaerDst_array(0 to 0);

    signal single_time_in : std_logic_vector(63 downto 0)
        := x"FEDCBA9876543210";

    signal single_data : std_logic_vector(31 downto 0);
    signal single_time : std_logic_vector(63 downto 0);

    signal single_valid : std_logic;
    signal single_ready : std_logic := '0';

    function event_word(
        channel : natural;
        seq     : natural
    ) return std_logic_vector is
    begin

        return std_logic_vector(
            to_unsigned(channel*65536 + seq, 32)
        );

    end function;

    function time_word(
        channel : natural;
        seq     : natural
    ) return std_logic_vector is
    begin

        return x"ABCDEF12" &
            std_logic_vector(
                to_unsigned(channel*100000 + seq*17, 32)
            );

    end function;

begin

    clk <= not clk after 5 ns;

    -- Each source retains its current event until accepted.

    sources : for i in 0 to N-1 generate

        src(i).idx <= event_word(i, sent(i)+1);

        src(i).vld <= '1'
            when sent(i) < offered(i)
            else '0';

        times((i+1)*64-1 downto i*64) <=
            time_word(i, sent(i)+1);

    end generate;

    dut : entity datapath_lib.neuserial_PAER_arbiter
        generic map (
            C_NUM_CHAN    => N,
            C_ODATA_WIDTH => 32
        )
        port map (
            Clk               => clk,
            nRst              => rst_n,
            SplittedPaerSrc_i => src,
            SplittedPaerDst_o => dst,
            PaerTimes_i       => times,
            PaerTime_o        => out_time,
            PaerData_o        => out_data,
            PaerSrcRdy_o      => out_valid,
            PaerDstRdy_i      => out_ready
        );

    single_dut : entity datapath_lib.neuserial_PAER_arbiter
        generic map (
            C_NUM_CHAN    => 1,
            C_ODATA_WIDTH => 32
        )
        port map (
            Clk               => clk,
            nRst              => rst_n,
            SplittedPaerSrc_i => single_src,
            SplittedPaerDst_o => single_dst,
            PaerTimes_i       => single_time_in,
            PaerTime_o        => single_time,
            PaerData_o        => single_data,
            PaerSrcRdy_o      => single_valid,
            PaerDstRdy_i      => single_ready
        );

    scoreboard : process(clk)

        variable accepted : natural;

        variable stalled : boolean := false;

        variable held_data :
            std_logic_vector(31 downto 0);

        variable held_time :
            std_logic_vector(63 downto 0);

    begin

        if rising_edge(clk) then

            if rst_n = '0' then

                sent <= (others => 0);
                total_received <= 0;

                stalled := false;

            else

                -- A stalled output must remain stable.

                if stalled then

                    assert out_valid = '1'
                        report "VALID LOST DURING STALL"
                        severity failure;

                    assert out_data = held_data
                        report "EVENT CHANGED DURING STALL"
                        severity failure;

                    assert out_time = held_time
                        report "TIMESTAMP CHANGED DURING STALL"
                        severity failure;

                end if;

                accepted := 0;

                for i in 0 to N-1 loop

                    if src(i).vld = '1' and
                       dst(i).rdy = '1' then

                        accepted := accepted + 1;

                        assert out_valid = '1' and
                               out_ready = '1'
                            report "UNEXPECTED INPUT HANDSHAKE"
                            severity failure;

                        assert out_data =
                            event_word(i, sent(i)+1)
                            report "WRONG EVENT SELECTED"
                            severity failure;

                        assert out_time =
                            time_word(i, sent(i)+1)
                            report "WRONG TIMESTAMP SELECTED"
                            severity failure;

                        assert sent(i) < offered(i)
                            report "DUPLICATE EVENT"
                            severity failure;

                        report "CHANNEL " &
                            integer'image(i) &
                            " EVENT " &
                            integer'image(sent(i)+1) &
                            " TIMESTAMP: PASS";

                        sent(i) <= sent(i)+1;

                    end if;

                end loop;

                if out_valid = '1' and out_ready = '1' then

                    assert accepted = 1
                        report "INVALID ARBITER HANDSHAKE"
                        severity failure;

                    total_received <= total_received+1;

                else

                    assert accepted = 0
                        report "INPUT ACCEPTED WITHOUT OUTPUT"
                        severity failure;

                end if;

                stalled := out_valid = '1' and
                           out_ready = '0';

                held_data := out_data;
                held_time := out_time;

            end if;

        end if;

    end process;

    stimulus : process
    begin

        single_src(0).idx <= x"12345678";
        single_src(0).vld <= '0';

        wait for 50 ns;
        wait until falling_edge(clk);

        rst_n <= '1';

        -- Test single-channel bypass.

        single_src(0).vld <= '1';
        single_ready <= '0';

        wait for 1 ns;

        assert single_valid = '1'
            report "SINGLE CHANNEL VALID FAILURE"
            severity failure;

        assert single_data = x"12345678"
            report "SINGLE CHANNEL DATA FAILURE"
            severity failure;

        assert single_time = x"FEDCBA9876543210"
            report "SINGLE CHANNEL TIME FAILURE"
            severity failure;

        assert single_dst(0).rdy = '0'
            report "SINGLE CHANNEL READY FAILURE"
            severity failure;

        wait until falling_edge(clk);

        single_ready <= '1';

        wait for 1 ns;

        assert single_dst(0).rdy = '1'
            report "SINGLE CHANNEL HANDSHAKE FAILURE"
            severity failure;

        wait until rising_edge(clk);
        wait until falling_edge(clk);

        single_src(0).vld <= '0';
        single_ready <= '0';

        report "SINGLE CHANNEL BYPASS: PASS";

        -- First activate one channel while output is blocked.

        offered(2) <= EVENTS_PER_CH;
        out_ready <= '0';

        for k in 1 to 5 loop
            wait until falling_edge(clk);
        end loop;

        assert out_valid = '1'
            report "INITIAL EVENT NOT AVAILABLE"
            severity failure;

        assert total_received = 0
            report "EVENT ACCEPTED DURING BACKPRESSURE"
            severity failure;

        -- Additional channels become active during the stall.

        offered(0) <= EVENTS_PER_CH;
        offered(1) <= EVENTS_PER_CH;
        offered(3) <= EVENTS_PER_CH;

        for k in 1 to 10 loop
            wait until falling_edge(clk);
        end loop;

        assert total_received = 0
            report "UNEXPECTED TRANSFER DURING STALL"
            severity failure;

        report "MULTI-CHANNEL BACKPRESSURE: PASS";

        -- Repeatedly enable and disable downstream readout.

        for k in 0 to 199 loop

            wait until falling_edge(clk);

            if (k mod 5) = 0 or (k mod 5) = 1 then
                out_ready <= '0';
            else
                out_ready <= '1';
            end if;

            exit when total_received =
                N*EVENTS_PER_CH;

        end loop;

        wait until falling_edge(clk);

        out_ready <= '1';

        for k in 1 to 10 loop
            wait until falling_edge(clk);
        end loop;

        assert total_received = N*EVENTS_PER_CH
            report "INCORRECT TOTAL EVENT COUNT"
            severity failure;

        for i in 0 to N-1 loop

            assert sent(i) = EVENTS_PER_CH
                report "CHANNEL EVENT COUNT FAILURE"
                severity failure;

        end loop;

        assert out_valid = '0'
            report "UNEXPECTED PENDING OUTPUT"
            severity failure;

        report "ALL FOUR CHANNELS SERVED: PASS";
        report "ALL 20 EVENTS EXACTLY ONCE: PASS";
        report "64-BIT TIMESTAMP ASSOCIATION: PASS";
        report "PAER_TIMESTAMP_ARBITER_TEST_PASS";

        std.env.finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 10 us;

        assert false
            report "ARBITER WATCHDOG TIMEOUT"
            severity failure;

        wait;

    end process;

end architecture;