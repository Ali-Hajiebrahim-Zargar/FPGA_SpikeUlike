library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_dac_ddr_sample_interface is
end entity;

architecture sim of tb_dac_ddr_sample_interface is

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal want : std_logic_vector(7 downto 0)
        := (others => '0');

    signal fifo_empty : std_logic_vector(7 downto 0)
        := (others => '0');

    signal pop_channel : std_logic_vector(2 downto 0);
    signal pop_valid : std_logic;

    signal pop_ready : std_logic := '0';

    signal out_channel : std_logic_vector(2 downto 0)
        := (others => '0');

    signal out_data : std_logic_vector(15 downto 0)
        := (others => '0');

    signal out_valid : std_logic := '0';
    signal out_ready : std_logic;

    signal sample_data : std_logic_vector(127 downto 0);
    signal sample_valid : std_logic_vector(7 downto 0);

    signal sample_take : std_logic_vector(7 downto 0)
        := (others => '0');

    signal quiesce_req : std_logic_vector(7 downto 0)
        := (others => '0');

    signal dac_idle : std_logic_vector(7 downto 0)
        := (others => '1');

    signal quiescent : std_logic_vector(7 downto 0);
    signal protocol_error : std_logic;

    signal pop_count : natural := 0;
    signal response_count : natural := 0;

begin

    clk <= not clk after 5 ns;

    dut : entity work.dac_ddr_sample_interface

        port map (

            CLK_I => clk,
            RST_I => rst,

            FETCH_WANT_I => want,
            FIFO_EMPTY_I => fifo_empty,

            POP_CHANNEL_O => pop_channel,
            POP_VALID_O => pop_valid,
            POP_READY_I => pop_ready,

            OUT_CHANNEL_I => out_channel,
            OUT_DATA_I => out_data,
            OUT_VALID_I => out_valid,
            OUT_READY_O => out_ready,

            SAMPLE_DATA_O => sample_data,
            SAMPLE_VALID_O => sample_valid,
            SAMPLE_TAKE_I => sample_take,

            QUIESCE_REQ_I => quiesce_req,
            DAC_IDLE_I => dac_idle,
            QUIESCENT_O => quiescent,

            PROTOCOL_ERROR_O => protocol_error

        );

    monitor : process(clk)
    begin

        if rising_edge(clk) then

            if rst = '1' then

                pop_count <= 0;
                response_count <= 0;

            else

                if pop_valid = '1' and pop_ready = '1' then

                    assert quiesce_req(
                        to_integer(unsigned(pop_channel))
                    ) = '0'
                        report "Pop accepted during stop"
                        severity failure;

                    pop_count <= pop_count+1;

                end if;

                if out_valid = '1' and out_ready = '1' then
                    response_count <= response_count+1;
                end if;

                assert (sample_valid and quiesce_req) = x"00"
                    report "Sample exposed during stop"
                    severity failure;

                assert (quiescent and not dac_idle) = x"00"
                    report "Premature DAC quiescence"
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

        procedure await_pop(ch : natural) is
        begin

            wait for 1 ns;

            for cycle in 1 to 100 loop
                exit when pop_valid = '1';
                step;
            end loop;

            assert pop_valid = '1'
                report "Pop request timeout"
                severity failure;

            assert to_integer(unsigned(pop_channel)) = ch
                report "Unexpected selected channel"
                severity failure;

        end procedure;

        procedure accept_pop is
        begin

            pop_ready <= '1';
            step;
            pop_ready <= '0';

            assert out_ready = '1'
                report "Response path not armed"
                severity failure;

        end procedure;

        procedure respond(
            ch : natural;
            value : std_logic_vector(15 downto 0)
        ) is
        begin

            out_channel <= std_logic_vector(
                to_unsigned(ch,3)
            );

            out_data <= value;
            out_valid <= '1';

            wait for 1 ns;

            assert out_ready = '1'
                report "Expected response readiness"
                severity failure;

            step;

            out_valid <= '0';

        end procedure;

    begin

        step;
        step;

        rst <= '0';
        step;

        assert sample_valid = x"00" and
               quiescent = x"FF" and
               protocol_error = '0'
            severity failure;

        report "SAMPLE_INTERFACE_INITIAL_STATE_PASS";

        -- ==================================================
        -- Test 1:
        -- CH0 is empty. CH1 must proceed independently.
        -- ==================================================

        fifo_empty(0) <= '1';
        want <= x"03";

        await_pop(1);

        for cycle in 1 to 12 loop

            step;

            assert pop_valid = '1' and
                   pop_channel = "001" and
                   out_ready = '0'
                report "Pop changed while stalled"
                severity failure;

        end loop;

        report "EMPTY_CHANNEL_SKIP_PASS";
        report "POP_BACKPRESSURE_STABILITY_PASS";

        accept_pop;

        want(1) <= '0';

        for cycle in 1 to 8 loop

            step;

            assert pop_valid = '0' and
                   out_ready = '1' and
                   quiescent(1) = '0'
                severity failure;

        end loop;

        respond(1,x"1111");

        assert sample_valid = x"02" and
               sample_data(31 downto 16) = x"1111"
            severity failure;

        -- CH0 becomes available.

        fifo_empty(0) <= '0';

        await_pop(0);
        accept_pop;

        want(0) <= '0';

        respond(0,x"000A");

        assert sample_valid = x"03" and
               sample_data(15 downto 0) = x"000A" and
               sample_data(31 downto 16) = x"1111"
            severity failure;

        for cycle in 1 to 20 loop

            step;

            assert sample_valid = x"03" and
                   sample_data(15 downto 0) = x"000A" and
                   sample_data(31 downto 16) = x"1111" and
                   pop_valid = '0'
                severity failure;

        end loop;

        report "INDEPENDENT_SAMPLE_REGISTERS_PASS";
        report "STAGED_SAMPLE_STABILITY_PASS";

        sample_take(1) <= '1';
        step;
        sample_take <= x"00";

        assert sample_valid = x"01"
            severity failure;

        report "INDEPENDENT_SAMPLE_CONSUMPTION_PASS";

        -- Stop CH0 with an existing staged sample.

        quiesce_req(0) <= '1';

        wait for 1 ns;

        assert sample_valid(0) = '0' and
               quiescent(0) = '0'
            severity failure;

        step;

        assert sample_valid = x"00" and
               quiescent(0) = '1'
            severity failure;

        quiesce_req(0) <= '0';

        report "STOP_DISCARDS_STAGED_SAMPLE_PASS";

        -- ==================================================
        -- Test 2:
        -- Stop an unaccepted pop request.
        -- ==================================================

        want(2) <= '1';

        await_pop(2);

        quiesce_req(2) <= '1';

        wait for 1 ns;

        assert pop_valid = '0' and
               quiescent(2) = '0'
            severity failure;

        step;

        assert quiescent(2) = '1' and
               out_ready = '0' and
               pop_count = 2
            severity failure;

        want(2) <= '0';
        quiesce_req(2) <= '0';

        report "UNACCEPTED_POP_CANCEL_PASS";

        -- ==================================================
        -- Test 3:
        -- An accepted pop must still receive its response.
        -- DAC physical idle is independently required.
        -- ==================================================

        want(3) <= '1';

        await_pop(3);
        accept_pop;

        quiesce_req(3) <= '1';
        dac_idle(3) <= '0';

        for cycle in 1 to 15 loop

            step;

            assert out_ready = '1' and
                   quiescent(3) = '0' and
                   pop_valid = '0' and
                   sample_valid(3) = '0'
                severity failure;

        end loop;

        respond(3,x"DEAD");

        assert sample_valid(3) = '0' and
               quiescent(3) = '0'
            report "Stopped response was published"
            severity failure;

        report "ACCEPTED_POP_RESPONSE_DRAIN_PASS";

        for cycle in 1 to 10 loop

            step;

            assert quiescent(3) = '0'
                severity failure;

        end loop;

        dac_idle(3) <= '1';

        wait for 1 ns;

        assert quiescent(3) = '1'
            severity failure;

        want(3) <= '0';
        quiesce_req(3) <= '0';

        assert pop_count = 3 and
               response_count = 3
            severity failure;

        report "DAC_PHYSICAL_IDLE_GUARD_PASS";
        report "FIRST_PHASE_POP_COUNT=3";
        report "FIRST_PHASE_RESPONSE_COUNT=3";

        -- ==================================================
        -- Test 4:
        -- Reset and request samples from all eight channels.
        -- ==================================================

        rst <= '1';
        step;

        rst <= '0';
        step;

        want <= x"FF";
        fifo_empty <= x"00";

        for ch in 0 to 7 loop

            await_pop(ch);
            accept_pop;

            respond(
                ch,
                std_logic_vector(to_unsigned(16#1000#+ch,16))
            );

            assert sample_valid(ch) = '1'
                severity failure;

            assert unsigned(
                sample_data(16*ch+15 downto 16*ch)
            ) = to_unsigned(16#1000#+ch,16)
                severity failure;

        end loop;

        assert sample_valid = x"FF" and
               pop_count = 8 and
               response_count = 8
            severity failure;

        -- All staging registers are occupied.
        -- Continued refill requests must not overwrite data.

        for cycle in 1 to 20 loop

            step;

            assert pop_valid = '0' and
                   sample_valid = x"FF"
                severity failure;

            for ch in 0 to 7 loop

                assert unsigned(
                    sample_data(16*ch+15 downto 16*ch)
                ) = to_unsigned(16#1000#+ch,16)
                    severity failure;

            end loop;

        end loop;

        report "ALL_EIGHT_CHANNELS_EXACT_DATA_PASS";
        report "ROUND_ROBIN_CHANNEL_ORDER_PASS";
        report "FULL_STAGING_OVERWRITE_PROTECTION_PASS";

        want <= x"00";
        sample_take <= x"FF";

        step;

        sample_take <= x"00";

        assert sample_valid = x"00" and
               quiescent = x"FF"
            severity failure;

        report "PARALLEL_EIGHT_CHANNEL_TAKE_PASS";

        -- Refill CH6 and stop on the response edge.

        want(6) <= '1';

        await_pop(6);
        accept_pop;

        quiesce_req(6) <= '1';

        respond(6,x"CAFE");

        assert sample_valid(6) = '0' and
               quiescent(6) = '1'
            severity failure;

        want(6) <= '0';
        quiesce_req(6) <= '0';

        report "STOP_RESPONSE_RACE_PASS";

        assert pop_count = 9 and
               response_count = 9
            severity failure;

        -- ==================================================
        -- Test 5:
        -- Incorrect FIFO response channel.
        -- ==================================================

        want(4) <= '1';

        await_pop(4);
        accept_pop;

        -- Return an invalid channel tag.

        respond(5,x"FFFF");

        assert protocol_error = '1' and
               sample_valid = x"00" and
               quiescent = x"00"
            severity failure;

        want <= x"FF";

        for cycle in 1 to 15 loop

            step;

            assert protocol_error = '1' and
                   pop_valid = '0' and
                   sample_valid = x"00" and
                   quiescent = x"00"
                severity failure;

        end loop;

        report "WRONG_CHANNEL_RESPONSE_FAIL_STOP_PASS";

        assert pop_count = 10 and
               response_count = 10
            severity failure;

        report "SECOND_PHASE_POP_COUNT=10";
        report "SECOND_PHASE_RESPONSE_COUNT=10";
        report "TOTAL_ACCEPTED_POP_REQUESTS=13";
        report "TOTAL_RETIRED_FIFO_RESPONSES=13";

        -- Coordinated reset restores the unit.

        rst <= '1';
        want <= x"00";

        step;

        rst <= '0';
        step;

        assert protocol_error = '0' and
               sample_valid = x"00" and
               quiescent = x"FF"
            severity failure;

        report "SAMPLE_INTERFACE_RESET_RECOVERY_PASS";
        report "DAC_DDR_SAMPLE_INTERFACE_TEST_PASS";

        std.env.stop;
        wait;

    end process;

    watchdog : process
    begin

        wait for 100 us;

        assert false
            report "Sample interface test timeout"
            severity failure;

        wait;

    end process;

end architecture;
