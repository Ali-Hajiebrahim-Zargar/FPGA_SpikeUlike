library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_waveform_atomic_start_controller is
end entity;

architecture sim of tb_waveform_atomic_start_controller is

    constant ZERO32 : std_logic_vector(31 downto 0)
        := x"00000000";

    constant ALL32 : std_logic_vector(31 downto 0)
        := x"FFFFFFFF";

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal cmd_valid : std_logic := '0';
    signal cmd_ready : std_logic;

    signal cmd_mask : std_logic_vector(31 downto 0)
        := ZERO32;

    signal source_ddr : std_logic_vector(31 downto 0)
        := ALL32;

    signal descriptor_valid : std_logic_vector(31 downto 0)
        := ALL32;

    signal armed : std_logic_vector(31 downto 0)
        := ALL32;

    signal progress_ready : std_logic_vector(31 downto 0)
        := ALL32;

    signal bank_enable : std_logic_vector(3 downto 0)
        := "1111";

    signal stop_block : std_logic_vector(31 downto 0)
        := ZERO32;

    signal fault : std_logic_vector(31 downto 0)
        := ZERO32;

    signal eligible : std_logic_vector(31 downto 0);

    signal progress_start : std_logic_vector(31 downto 0);

    signal sched_mask : std_logic_vector(31 downto 0);
    signal sched_valid : std_logic_vector(3 downto 0);

    signal rsp_valid : std_logic;

    signal rsp_ready : std_logic := '0';

    signal rsp_status : std_logic_vector(1 downto 0);

    signal rsp_mask : std_logic_vector(31 downto 0);
    signal rsp_rejected : std_logic_vector(31 downto 0);

    signal accepted_commands : natural := 0;
    signal successful_commands : natural := 0;
    signal rejected_commands : natural := 0;
    signal channel_dispatches : natural := 0;

    function bank_mask(
        mask : std_logic_vector(31 downto 0)
    ) return std_logic_vector is

        variable result : std_logic_vector(3 downto 0)
            := (others => '0');

    begin

        for b in 0 to 3 loop

            if mask(8*b+7 downto 8*b) /= x"00" then
                result(b) := '1';
            end if;

        end loop;

        return result;

    end function;

    function popcount(
        value : std_logic_vector
    ) return natural is

        variable n : natural := 0;

    begin

        for i in value'range loop

            if value(i) = '1' then
                n := n + 1;
            end if;

        end loop;

        return n;

    end function;

begin

    clk <= not clk after 5 ns;

    dut : entity work.waveform_atomic_start_controller

        port map (

            CLK_I => clk,
            RST_I => rst,

            CMD_VALID_I => cmd_valid,
            CMD_READY_O => cmd_ready,
            CMD_MASK_I => cmd_mask,

            SOURCE_DDR_I => source_ddr,

            DESCRIPTOR_VALID_I => descriptor_valid,

            SCHED_ARMED_I => armed,
            PROGRESS_READY_I => progress_ready,

            BANK_ENABLE_I => bank_enable,

            STOP_BLOCK_I => stop_block,
            FAULT_I => fault,

            ELIGIBLE_O => eligible,

            PROGRESS_START_O => progress_start,

            SCHED_START_MASK_O => sched_mask,
            SCHED_START_VALID_O => sched_valid,

            RSP_VALID_O => rsp_valid,
            RSP_READY_I => rsp_ready,

            RSP_STATUS_O => rsp_status,

            RSP_MASK_O => rsp_mask,
            RSP_REJECTED_O => rsp_rejected

        );

    -- Independent clock-edge dispatch monitor.

    monitor : process(clk)
    begin

        if rising_edge(clk) then

            assert progress_start = sched_mask
                report "Non-atomic destination dispatch"
                severity failure;

            assert sched_valid = bank_mask(sched_mask)
                report "Incorrect scheduler bank mapping"
                severity failure;

            if rst = '1' then

                assert progress_start = ZERO32 and
                       sched_valid = "0000"
                    report "Dispatch during reset"
                    severity failure;

            else

                if cmd_valid = '1' and cmd_ready = '1' then

                    accepted_commands <= accepted_commands + 1;

                    if progress_start = ZERO32 then

                        rejected_commands <=
                            rejected_commands + 1;

                    else

                        successful_commands <=
                            successful_commands + 1;

                        channel_dispatches <=
                            channel_dispatches +
                            popcount(progress_start);

                    end if;

                else

                    assert progress_start = ZERO32
                        report "Dispatch without command handshake"
                        severity failure;

                end if;

            end if;

        end if;

    end process;

    stimulus : process

        variable bit_mask : std_logic_vector(31 downto 0);
        variable bad_bank : std_logic_vector(31 downto 0);

        procedure step is
        begin

            wait until rising_edge(clk);
            wait for 1 ns;

        end procedure;

        procedure restore_eligibility is
        begin

            source_ddr <= ALL32;
            descriptor_valid <= ALL32;
            armed <= ALL32;
            progress_ready <= ALL32;
            bank_enable <= "1111";
            stop_block <= ZERO32;
            fault <= ZERO32;

            wait for 1 ns;

        end procedure;

        procedure issue_command(

            constant request_mask :
                in std_logic_vector(31 downto 0);

            constant expected_status :
                in std_logic_vector(1 downto 0);

            constant expected_rejected :
                in std_logic_vector(31 downto 0)

        ) is

            variable expected_dispatch :
                std_logic_vector(31 downto 0);

        begin

            expected_dispatch := ZERO32;

            if expected_status = "00" then
                expected_dispatch := request_mask;
            end if;

            wait until falling_edge(clk);

            cmd_mask <= request_mask;
            cmd_valid <= '1';
            rsp_ready <= '0';

            wait for 1 ns;

            assert cmd_ready = '1'
                report "Unexpected command backpressure"
                severity failure;

            assert progress_start = expected_dispatch and
                   sched_mask = expected_dispatch and
                   sched_valid = bank_mask(expected_dispatch)
                report "Incorrect atomic command dispatch"
                severity failure;

            step;

            cmd_valid <= '0';
            wait for 1 ns;

            assert rsp_valid = '1' and
                   rsp_status = expected_status and
                   rsp_mask = request_mask and
                   rsp_rejected = expected_rejected
                report "Incorrect command response"
                severity failure;

            assert cmd_ready = '0'
                report "Accepted command while response pending"
                severity failure;

            -- Hold the response for multiple clock cycles.
            -- Change an unrelated input to prove the response
            -- is registered rather than combinational.

            cmd_mask <= not request_mask;

            for cycle in 1 to 3 loop

                step;

                assert rsp_valid = '1' and
                       rsp_status = expected_status and
                       rsp_mask = request_mask and
                       rsp_rejected = expected_rejected
                    report "Response changed under backpressure"
                    severity failure;

                assert progress_start = ZERO32 and
                       sched_valid = "0000" and
                       cmd_ready = '0'
                    report "Repeated or unintended dispatch"
                    severity failure;

            end loop;

            rsp_ready <= '1';

            step;

            rsp_ready <= '0';
            wait for 1 ns;

            assert rsp_valid = '0' and cmd_ready = '1'
                report "Response did not retire"
                severity failure;

        end procedure;

    begin

        step;
        step;

        rst <= '0';
        step;

        restore_eligibility;

        assert eligible = ALL32
            severity failure;

        -- All 32 channels in a single atomic transaction.

        issue_command(ALL32, "00", ZERO32);

        report "ALL_32_CHANNEL_ATOMIC_START_PASS";

        -- Every channel independently.

        for ch in 0 to 31 loop

            bit_mask := ZERO32;
            bit_mask(ch) := '1';

            issue_command(bit_mask, "00", ZERO32);

        end loop;

        report "ALL_32_SINGLE_CHANNEL_STARTS_PASS";

        -- Non-contiguous channels across four DAC banks.

        issue_command(x"81008181", "00", ZERO32);

        report "CROSS_BANK_SPARSE_MASK_PASS";

        -- Empty request is explicitly rejected.

        issue_command(ZERO32, "01", ZERO32);

        report "EMPTY_COMMAND_REJECTION_PASS";

        -- Each eligibility condition is independently
        -- removed from every one of the 32 channels.

        for ch in 0 to 31 loop

            bit_mask := ZERO32;
            bit_mask(ch) := '1';

            for condition in 0 to 5 loop

                restore_eligibility;

                case condition is

                    when 0 =>
                        source_ddr(ch) <= '0';

                    when 1 =>
                        descriptor_valid(ch) <= '0';

                    when 2 =>
                        armed(ch) <= '0';

                    when 3 =>
                        progress_ready(ch) <= '0';

                    when 4 =>
                        stop_block(ch) <= '1';

                    when others =>
                        fault(ch) <= '1';

                end case;

                wait for 1 ns;

                assert eligible = (ALL32 and not bit_mask)
                    report "Eligibility mask mismatch"
                    severity failure;

                -- One invalid member must block all 32.

                issue_command(
                    ALL32,
                    "10",
                    bit_mask
                );

            end loop;

        end loop;

        report "TASK87_CHANNEL_ELIGIBILITY_CASES=192";
        report "ALL_CHANNEL_ELIGIBILITY_CONDITIONS_PASS";
        report "ALL_OR_NOTHING_REJECTION_PASS";

        -- Disable each physical DAC bank.

        for b in 0 to 3 loop

            restore_eligibility;

            bank_enable(b) <= '0';

            bad_bank := ZERO32;

            bad_bank(8*b+7 downto 8*b) :=
                (others => '1');

            wait for 1 ns;

            assert eligible = (ALL32 and not bad_bank)
                report "Disabled bank eligibility mismatch"
                severity failure;

            issue_command(ALL32, "10", bad_bank);

        end loop;

        report "ALL_FOUR_BANK_DISABLE_CASES_PASS";

        restore_eligibility;

        assert accepted_commands = 231 and
               successful_commands = 34 and
               rejected_commands = 197
            report "Directed command accounting mismatch"
            severity failure;

        -- The sparse mask contains six selected channels.
        -- 32 group + 32 singleton + 6 sparse = 70.

        assert channel_dispatches = 70
            report "Unexpected channel dispatch count"
            severity failure;

        -- Submit a second valid command while the first
        -- response is pending. The second command must
        -- wait and execute only after CMD_READY returns.

        wait until falling_edge(clk);

        cmd_mask <= x"00000001";
        cmd_valid <= '1';
        rsp_ready <= '0';

        wait for 1 ns;

        assert progress_start = x"00000001"
            severity failure;

        step;

        cmd_mask <= x"80000000";

        for cycle in 1 to 5 loop

            wait for 1 ns;

            assert cmd_ready = '0' and
                   progress_start = ZERO32 and
                   rsp_valid = '1' and
                   rsp_mask = x"00000001"
                report "Pending command escaped backpressure"
                severity failure;

            step;

        end loop;

        rsp_ready <= '1';

        step;

        rsp_ready <= '0';

        wait for 1 ns;

        assert cmd_ready = '1' and
               progress_start = x"80000000" and
               sched_valid = "1000"
            report "Queued command did not become eligible"
            severity failure;

        step;

        cmd_valid <= '0';

        wait for 1 ns;

        assert rsp_valid = '1' and
               rsp_status = "00" and
               rsp_mask = x"80000000"
            report "Queued command response mismatch"
            severity failure;

        rsp_ready <= '1';

        step;

        rsp_ready <= '0';

        report "COMMAND_BACKPRESSURE_PASS";
        report "RESPONSE_STABILITY_PASS";
        report "NO_DUPLICATE_DISPATCH_PASS";

        assert accepted_commands = 233 and
               successful_commands = 36 and
               rejected_commands = 197 and
               channel_dispatches = 72
            report "Final command accounting mismatch"
            severity failure;

        report "TASK87_TOTAL_COMMANDS=233";
        report "TASK87_SUCCESSFUL_COMMANDS=36";
        report "TASK87_REJECTED_COMMANDS=197";
        report "TASK87_CHANNEL_DISPATCHES=72";

        -- Reset while a response is pending and another
        -- command is presented.

        wait until falling_edge(clk);

        cmd_mask <= x"00000100";
        cmd_valid <= '1';

        step;

        cmd_mask <= x"00010000";
        rst <= '1';

        wait for 1 ns;

        assert cmd_ready = '0' and
               rsp_valid = '0' and
               progress_start = ZERO32 and
               sched_valid = "0000"
            report "Reset failed to suppress dispatch"
            severity failure;

        step;

        cmd_valid <= '0';
        rst <= '0';

        step;

        assert rsp_valid = '0' and
               cmd_ready = '1' and
               progress_start = ZERO32
            report "Stale transaction survived reset"
            severity failure;

        report "RESET_PENDING_COMMAND_AND_RESPONSE_PASS";

        report "ATOMIC_START_CONTROLLER_TEST_PASS";

        std.env.stop;

        wait;

    end process;

    watchdog : process
    begin

        wait for 1 ms;

        assert false
            report "TASK87_SIMULATION_TIMEOUT"
            severity failure;

        wait;

    end process;

end architecture;
