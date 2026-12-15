library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

use std.env.all;

entity tb_waveform_prefetch_bank is
end entity;

architecture sim of tb_waveform_prefetch_bank is

    constant DEPTH : positive := 4;

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal push_channel :
        std_logic_vector(2 downto 0) := "000";

    signal push_data :
        std_logic_vector(15 downto 0) :=
        (others => '0');

    signal push_valid : std_logic := '0';
    signal push_ready : std_logic;

    signal pop_channel :
        std_logic_vector(2 downto 0) := "000";

    signal pop_valid : std_logic := '0';
    signal pop_ready : std_logic;

    signal out_channel :
        std_logic_vector(2 downto 0);

    signal out_data :
        std_logic_vector(15 downto 0);

    signal out_valid : std_logic;
    signal out_ready : std_logic := '0';

    signal clear_channel :
        std_logic_vector(2 downto 0) := "000";

    signal clear_valid : std_logic := '0';
    signal clear_ready : std_logic;

    signal levels :
        std_logic_vector(127 downto 0);

    signal empty_flags :
        std_logic_vector(7 downto 0);

    signal full_flags :
        std_logic_vector(7 downto 0);

begin

    clk <= not clk after 5 ns;

    dut : entity work.waveform_prefetch_bank

        generic map (
            G_DEPTH => DEPTH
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

            CLEAR_CHANNEL_I => clear_channel,
            CLEAR_VALID_I => clear_valid,
            CLEAR_READY_O => clear_ready,

            LEVELS_O => levels,
            EMPTY_O => empty_flags,
            FULL_O => full_flags

        );

    stimulus : process

        type model_memory_t is array(
            0 to 7, 0 to DEPTH-1
        ) of natural;

        type model_levels_t is array(0 to 7)
            of natural range 0 to DEPTH;

        variable model_mem : model_memory_t :=
            (others => (others => 0));

        variable model_level : model_levels_t :=
            (others => 0);

        variable model_out_valid : boolean := false;

        variable model_out_data : natural := 0;
        variable model_out_channel : natural := 0;

        variable total_push : natural := 0;
        variable total_pop : natural := 0;
        variable total_output : natural := 0;
        variable total_cleared : natural := 0;

        variable blocked_full : natural := 0;
        variable blocked_empty : natural := 0;
        variable blocked_clear : natural := 0;

        variable stall_cycles : natural := 0;
        variable same_channel_rw : natural := 0;
        variable diff_channel_rw : natural := 0;

        variable clear_operations : natural := 0;

        procedure check_state is
        begin

            assert (out_valid = '1') =
                model_out_valid

                report "Output VALID mismatch"
                severity failure;

            if model_out_valid then

                assert unsigned(out_data) =
                    to_unsigned(model_out_data,16)

                    report "FIFO data/order mismatch"
                    severity failure;

                assert unsigned(out_channel) =
                    to_unsigned(model_out_channel,3)

                    report "FIFO channel tag mismatch"
                    severity failure;

            end if;

            for ch in 0 to 7 loop

                assert unsigned(
                    levels(16*ch+15 downto 16*ch)
                ) = to_unsigned(model_level(ch),16)

                    report "Occupancy mismatch"
                    severity failure;

                assert (empty_flags(ch) = '1') =
                    (model_level(ch) = 0)

                    report "EMPTY flag mismatch"
                    severity failure;

                assert (full_flags(ch) = '1') =
                    (model_level(ch) = DEPTH)

                    report "FULL flag mismatch"
                    severity failure;

            end loop;

        end procedure;


        -- A complete clock-cycle transaction.
        -- Channel -1 means no operation.
        --
        -- The golden model is a shifting queue,
        -- independent of the RTL circular pointers.

        procedure step(
            p : integer := -1;
            value : natural := 0;
            r : integer := -1;
            ready : boolean := true;
            c : integer := -1
        ) is

            variable can_push : boolean := false;
            variable can_pop : boolean := false;
            variable can_clear : boolean := false;

        begin

            can_push := false;
            can_pop := false;
            can_clear := false;

            push_valid <= '0';
            pop_valid <= '0';
            clear_valid <= '0';

            out_ready <= '0';

            if ready then
                out_ready <= '1';
            end if;

            if p >= 0 then

                push_channel <= std_logic_vector(
                    to_unsigned(p,3)
                );

                push_data <= std_logic_vector(
                    to_unsigned(value,16)
                );

                push_valid <= '1';

                can_push :=
                    model_level(p) < DEPTH and
                    p /= c;

            end if;

            if r >= 0 then

                pop_channel <= std_logic_vector(
                    to_unsigned(r,3)
                );

                pop_valid <= '1';

                can_pop :=
                    model_level(r) > 0 and
                    (
                        not model_out_valid or ready
                    ) and r /= c;

            end if;

            if c >= 0 then

                clear_channel <= std_logic_vector(
                    to_unsigned(c,3)
                );

                clear_valid <= '1';

                can_clear :=
                    not model_out_valid or
                    model_out_channel /= c;

            end if;

            wait until rising_edge(clk);

            check_state;

            if p >= 0 then

                assert (push_ready = '1') =
                    can_push

                    report "PUSH READY mismatch"
                    severity failure;

                if model_level(p) = DEPTH and
                   not can_push then

                    blocked_full := blocked_full+1;

                end if;

            end if;

            if r >= 0 then

                assert (pop_ready = '1') =
                    can_pop

                    report "POP READY mismatch"
                    severity failure;

                if model_level(r) = 0 and
                   not can_pop then

                    blocked_empty := blocked_empty+1;

                end if;

            end if;

            if c >= 0 then

                assert (clear_ready = '1') =
                    can_clear

                    report "CLEAR READY mismatch"
                    severity failure;

                if not can_clear then

                    blocked_clear :=
                        blocked_clear+1;

                end if;

            end if;

            if model_out_valid then

                if ready then

                    total_output := total_output+1;

                    model_out_valid := false;

                else

                    stall_cycles := stall_cycles+1;

                end if;

            end if;

            if can_pop then

                model_out_valid := true;
                model_out_channel := r;

                model_out_data := model_mem(r,0);

                for k in 0 to DEPTH-2 loop

                    model_mem(r,k) :=
                        model_mem(r,k+1);

                end loop;

                model_level(r) :=
                    model_level(r)-1;

                total_pop := total_pop+1;

            end if;

            if can_push then

                model_mem(p,model_level(p)) :=
                    value;

                model_level(p) :=
                    model_level(p)+1;

                total_push := total_push+1;

            end if;

            if can_push and can_pop then

                if p = r then

                    same_channel_rw :=
                        same_channel_rw+1;

                else

                    diff_channel_rw :=
                        diff_channel_rw+1;

                end if;

            end if;

            if can_clear then

                total_cleared :=
                    total_cleared+model_level(c);

                model_level(c) := 0;

                clear_operations :=
                    clear_operations+1;

            end if;

            wait until falling_edge(clk);

            check_state;

        end procedure;

        variable p : integer;
        variable r : integer;
        variable c : integer;

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        check_state;

        assert empty_flags = x"FF"
            severity failure;

        rst <= '0';

        wait until falling_edge(clk);

        -- Fill all eight logical FIFOs.

        for ch in 0 to 7 loop

            for n in 0 to DEPTH-1 loop

                step(
                    p => ch,
                    value => 1000+ch*100+n
                );

            end loop;

        end loop;

        assert full_flags = x"FF"
            severity failure;

        -- Attempt to write to every full FIFO.

        for ch in 0 to 7 loop

            step(p => ch,value => 65535);

        end loop;

        assert blocked_full = 8
            severity failure;

        report "ALL_EIGHT_FIFO_FULL_STATES_PASS";
        report "FULL_FIFO_BACKPRESSURE_PASS";

        -- Drain round-robin across all channels.

        for n in 0 to DEPTH-1 loop

            for ch in 0 to 7 loop

                step(r => ch);

            end loop;

        end loop;

        step;

        assert empty_flags = x"FF"
            severity failure;

        assert total_push = 32 and
               total_pop = 32 and
               total_output = 32
            severity failure;

        report "EIGHT_CHANNEL_DATA_ISOLATION_PASS";
        report "FIFO_ORDER_AND_WRAPAROUND_PASS";

        -- Attempt to read every empty channel.

        for ch in 0 to 7 loop

            step(r => ch);

        end loop;

        assert blocked_empty = 8
            severity failure;

        report "EMPTY_FIFO_READ_REJECTION_PASS";

        -- Same-channel simultaneous write/read.

        step(p => 0,value => 100);
        step(p => 0,value => 101);

        for n in 0 to 15 loop

            step(
                p => 0,
                value => 200+n,
                r => 0
            );

        end loop;

        assert model_level(0) = 2
            severity failure;

        step(r => 0);
        step(r => 0);
        step;

        assert same_channel_rw = 16
            severity failure;

        report "SAME_CHANNEL_SIMULTANEOUS_RW_PASS";

        -- Different-channel simultaneous write/read.

        step(p => 1,value => 300);
        step(p => 1,value => 301);

        step(p => 2,value => 400,r => 1);
        step(p => 2,value => 401,r => 1);

        step(p => 1,value => 302,r => 2);
        step(p => 1,value => 303,r => 2);

        step(r => 1);
        step(r => 1);
        step;

        assert diff_channel_rw = 4
            severity failure;

        report "DIFFERENT_CHANNEL_SIMULTANEOUS_RW_PASS";

        -- Backpressure on a registered response.
        -- Clearing channel 3 must wait until its
        -- outstanding response has been consumed.

        step(p => 3,value => 500);
        step(p => 3,value => 501);
        step(p => 3,value => 502);

        step(p => 4,value => 600);
        step(p => 4,value => 601);

        step(r => 3,ready => false);

        for n in 0 to 19 loop

            step(
                r => 4,
                ready => false,
                c => 3
            );

        end loop;

        assert blocked_clear = 20
            severity failure;

        assert model_out_valid
            severity failure;

        assert model_out_data = 500
            severity failure;

        -- Consume outstanding sample.

        step(ready => true,c => 3);

        -- Clear now completes.

        step(c => 3);

        assert model_level(3) = 0 and
               model_level(4) = 2
            severity failure;

        step(r => 4);
        step(r => 4);
        step;

        report "REGISTERED_OUTPUT_BACKPRESSURE_PASS";
        report "SAFE_CLEAR_WITH_PENDING_RESPONSE_PASS";
        report "INDEPENDENT_CHANNEL_CLEAR_PASS";

        -- Repeated mixed operation stress test.

        for n in 0 to 511 loop

            p := (n*5+3) mod 8;
            r := (n/3+2) mod 8;
            c := -1;

            if n mod 7 = 0 then
                p := -1;
            end if;

            if n mod 5 = 0 then
                r := -1;
            end if;

            if n mod 31 = 0 then

                c := (n/31) mod 8;

            end if;

            step(
                p => p,
                value => 10000+n,
                r => r,
                ready => n mod 11 < 8,
                c => c
            );

        end loop;

        report "MIXED_OPERATION_STRESS_TEST_PASS";

        -- Drain all retained samples.

        for ch in 0 to 7 loop

            for n in 0 to DEPTH loop

                step(r => ch);

            end loop;

        end loop;

        step;

        assert empty_flags = x"FF"
            severity failure;

        assert out_valid = '0'
            severity failure;

        assert total_push =
               total_output+total_cleared

            report "Sample conservation mismatch"
            severity failure;

        assert total_pop = total_output

            report "Outstanding output accounting mismatch"
            severity failure;

        assert stall_cycles >= 20
            severity failure;

        assert clear_operations > 0
            severity failure;

        report "ALL_CHANNELS_DRAINED_PASS";
        report "EXACT_SAMPLE_ACCOUNTING_PASS";

        report "TOTAL_ACCEPTED_WRITES=" &
            integer'image(total_push);

        report "TOTAL_READ_REQUESTS=" &
            integer'image(total_pop);

        report "TOTAL_OUTPUT_SAMPLES=" &
            integer'image(total_output);

        report "TOTAL_INTENTIONALLY_CLEARED=" &
            integer'image(total_cleared);

        report "TOTAL_FULL_WRITE_STALLS=" &
            integer'image(blocked_full);

        report "TOTAL_EMPTY_READ_STALLS=" &
            integer'image(blocked_empty);

        report "TOTAL_CLEAR_STALLS=" &
            integer'image(blocked_clear);

        report "TOTAL_OUTPUT_STALL_CYCLES=" &
            integer'image(stall_cycles);

        report "TOTAL_SAME_CHANNEL_RW=" &
            integer'image(same_channel_rw);

        report "TOTAL_DIFFERENT_CHANNEL_RW=" &
            integer'image(diff_channel_rw);

        report "TOTAL_CLEAR_OPERATIONS=" &
            integer'image(clear_operations);

        report "WAVEFORM_PREFETCH_BANK_TEST_PASS";

        finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 100 us;

        assert false
            report "Prefetch bank watchdog expired"
            severity failure;

        wait;

    end process;

end architecture;