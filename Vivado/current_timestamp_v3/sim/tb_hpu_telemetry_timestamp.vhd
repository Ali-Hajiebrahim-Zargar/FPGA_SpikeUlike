library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_hpu_telemetry_timestamp is
end entity;

architecture sim of tb_hpu_telemetry_timestamp is

    signal clk   : std_logic := '0';
    signal rst_n : std_logic := '0';

    signal hpu_data : std_logic_vector(31 downto 0)
        := (others => '0');

    signal hpu_time : std_logic_vector(63 downto 0)
        := (others => '0');

    signal hpu_valid : std_logic := '0';
    signal hpu_event : std_logic := '1';
    signal hpu_ready : std_logic;

    signal rsp_data : std_logic_vector(7 downto 0)
        := x"A1";

    signal rsp_valid : std_logic := '0';
    signal rsp_last  : std_logic := '0';
    signal rsp_ready : std_logic;

    signal out_data : std_logic_vector(7 downto 0);
    signal out_time : std_logic_vector(63 downto 0);

    signal out_valid : std_logic;
    signal out_ready : std_logic := '0';
    signal out_last  : std_logic;
    signal time_valid : std_logic;

    signal out_keep : std_logic_vector(0 downto 0);

    signal level : std_logic_vector(15 downto 0);
    signal full  : std_logic;

    signal accepted_events : natural := 0;
    signal sent_events : natural := 0;

    signal event_sent : std_logic;

    constant TIME_A : std_logic_vector(63 downto 0)
        := x"FEDCBA9876543210";

    constant TIME_B : std_logic_vector(63 downto 0)
        := x"0123456789ABCDEF";

    constant TIME_C : std_logic_vector(63 downto 0)
        := x"8000000100001234";

begin

    clk <= not clk after 5 ns;

    dut : entity work.axis_hpu_telemetry_adapter

        generic map (
            G_EVENT_FIFO_DEPTH => 2,
            G_EVENT_TYPE       => x"40"
        )

        port map (
            ACLK    => clk,
            ARESETN => rst_n,

            S_HPU_TDATA       => hpu_data,
            S_HPU_TVALID      => hpu_valid,
            S_HPU_TREADY      => hpu_ready,
            S_HPU_TLAST       => '1',

            S_HPU_EVENT_TIME  => hpu_time,
            S_HPU_EVENT_VALID => hpu_event,

            S_RESPONSE_TDATA  => rsp_data,
            S_RESPONSE_TKEEP  => "1",
            S_RESPONSE_TVALID => rsp_valid,
            S_RESPONSE_TREADY => rsp_ready,
            S_RESPONSE_TLAST  => rsp_last,

            M_AXIS_TDATA  => out_data,
            M_AXIS_TKEEP  => out_keep,
            M_AXIS_TVALID => out_valid,
            M_AXIS_TREADY => out_ready,
            M_AXIS_TLAST  => out_last,

            M_EVENT_TIME       => out_time,
            M_EVENT_TIME_VALID => time_valid,

            FIFO_LEVEL_O => level,
            FIFO_FULL_O  => full,
            EVENT_SENT_O => event_sent,
            RESPONSE_SENT_O => open
        );

    scoreboard : process(clk)
    begin
        if rising_edge(clk) then
            if rst_n = '0' then

                accepted_events <= 0;
                sent_events <= 0;

            else

                if hpu_valid = '1' and
                   hpu_ready = '1' and
                   hpu_event = '1' then

                    accepted_events <= accepted_events + 1;

                end if;

                if event_sent = '1' then

                    sent_events <= sent_events + 1;

                end if;

            end if;
        end if;
    end process;

    stimulus : process

        procedure push_word(
            d : std_logic_vector(31 downto 0);
            t : std_logic_vector(63 downto 0);
            q : std_logic
        ) is
        begin

            wait until falling_edge(clk);

            hpu_data  <= d;
            hpu_time  <= t;
            hpu_event <= q;
            hpu_valid <= '1';

            for k in 1 to 50 loop

                wait until rising_edge(clk);

                exit when hpu_ready = '1';

            end loop;

            assert hpu_ready = '1'
                report "INPUT HANDSHAKE TIMEOUT"
                severity failure;

            wait until falling_edge(clk);

            hpu_valid <= '0';

        end procedure;

        procedure check_byte(
            b : std_logic_vector(7 downto 0);
            t : std_logic_vector(63 downto 0);
            tv : std_logic;
            l : std_logic
        ) is
        begin

            for k in 1 to 50 loop

                wait until falling_edge(clk);

                exit when out_valid = '1';

            end loop;

            assert out_valid = '1'
                report "OUTPUT TIMEOUT"
                severity failure;

            -- Verify stability while output is blocked.

            for k in 1 to 3 loop

                assert out_valid = '1' and
                       out_data = b and
                       out_time = t and
                       time_valid = tv and
                       out_last = l and
                       out_keep = "1"
                    report "OUTPUT RECORD OR SIDEBAND MISMATCH"
                    severity failure;

                wait until falling_edge(clk);

            end loop;

            out_ready <= '1';

            wait until rising_edge(clk);

            assert out_valid = '1' and
                   out_data = b and
                   out_time = t and
                   time_valid = tv and
                   out_last = l
                report "OUTPUT HANDSHAKE MISMATCH"
                severity failure;

            wait until falling_edge(clk);

            out_ready <= '0';

        end procedure;

        procedure check_event(
            d : std_logic_vector(31 downto 0);
            t : std_logic_vector(63 downto 0)
        ) is
        begin

            check_byte(x"40", t, '1', '0');
            check_byte(d(31 downto 24), t, '1', '0');
            check_byte(d(23 downto 16), t, '1', '0');
            check_byte(d(15 downto 8), t, '1', '0');
            check_byte(d(7 downto 0), t, '1', '1');

        end procedure;

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        rst_n <= '1';

        wait until falling_edge(clk);

        -- Hold a register response at the output.
        -- The event FIFO must fill independently.

        rsp_valid <= '1';

        push_word(x"00000B51", TIME_A, '1');

        -- Same numeric value as a legacy dummy, but marked
        -- as a genuine event. It must not be discarded.

        push_word(x"F0CACC1A", TIME_B, '1');

        wait for 1 ns;

        assert full = '1' and unsigned(level) = 2
            report "EVENT FIFO CAPACITY FAILURE"
            severity failure;

        assert hpu_ready = '0'
            report "REAL EVENT NOT BLOCKED AT FULL FIFO"
            severity failure;

        report "FULL FIFO BACKPRESSURE: PASS";

        -- A non-event word must be consumed without
        -- occupying a FIFO slot, even while the FIFO is full.

        push_word(x"F0CACC1A", x"FFFFFFFFFFFFFFFF", '0');

        wait for 1 ns;

        assert full = '1' and unsigned(level) = 2
            report "DUMMY DATA MODIFIED FIFO LEVEL"
            severity failure;

        assert accepted_events = 2
            report "DUMMY DATA ACCEPTED AS REAL EVENT"
            severity failure;

        report "DUMMY FILTER AT FULL FIFO: PASS";

        -- Response must precede queued events and carry
        -- no event timestamp.

        check_byte(x"A1", x"0000000000000000", '0', '0');

        rsp_data <= x"5A";
        rsp_last <= '1';

        check_byte(x"5A", x"0000000000000000", '0', '1');

        rsp_valid <= '0';

        report "REGISTER RESPONSE PRIORITY: PASS";

        -- Drain and check all five bytes of each frame.

        check_event(x"00000B51", TIME_A);
        check_event(x"F0CACC1A", TIME_B);

        report "ORIGINAL EVENT TIMESTAMP ASSOCIATION: PASS";
        report "QUALIFIER-BASED DUMMY FILTER: PASS";

        -- Exercise FIFO pointer wrap and reuse.

        push_word(x"12345678", TIME_C, '1');

        check_event(x"12345678", TIME_C);

        wait for 100 ns;

        assert accepted_events = 3 and
               sent_events = 3
            report "EVENT DELIVERY COUNT FAILURE"
            severity failure;

        assert unsigned(level) = 0 and
               full = '0' and
               out_valid = '0'
            report "FINAL FIFO STATE FAILURE"
            severity failure;

        report "FIFO POINTER REUSE: PASS";
        report "ALL THREE EVENTS EXACTLY ONCE: PASS";
        report "HPU_TELEMETRY_TIMESTAMP_TEST_PASS";

        std.env.finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 20 us;

        assert false
            report "TELEMETRY TIMESTAMP WATCHDOG TIMEOUT"
            severity failure;

        wait;

    end process;

end architecture;