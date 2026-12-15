library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

use std.env.all;

entity tb_waveform_ddr_controller is
end entity;

architecture sim of tb_waveform_ddr_controller is

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal enabled :
        std_logic_vector(31 downto 0) :=
        (others => '0');

    signal addresses :
        std_logic_vector(1023 downto 0) :=
        (others => '0');

    signal remaining :
        std_logic_vector(1023 downto 0) :=
        (others => '0');

    signal levels :
        std_logic_vector(511 downto 0) :=
        (others => '0');

    signal req_addr :
        std_logic_vector(31 downto 0);

    signal req_samples :
        std_logic_vector(31 downto 0);

    signal req_valid : std_logic;
    signal req_ready : std_logic := '0';

    signal reader_done : std_logic := '0';

    signal reader_error :
        std_logic_vector(2 downto 0) := "000";

    signal sample_data :
        std_logic_vector(15 downto 0) :=
        (others => '0');

    signal sample_valid : std_logic := '0';
    signal sample_ready : std_logic;
    signal sample_last : std_logic := '0';

    signal push_channel :
        std_logic_vector(4 downto 0);

    signal push_data :
        std_logic_vector(15 downto 0);

    signal push_valid : std_logic;
    signal push_ready : std_logic := '0';

    signal owner_valid : std_logic;

    signal owner_channel :
        std_logic_vector(4 downto 0);

    signal comp_valid : std_logic;
    signal comp_ready : std_logic := '0';

    signal comp_channel :
        std_logic_vector(4 downto 0);

    signal comp_samples :
        std_logic_vector(7 downto 0);

    signal comp_error :
        std_logic_vector(2 downto 0);

    signal request_count : natural := 0;
    signal push_count : natural := 0;
    signal completion_count : natural := 0;

begin

    clk <= not clk after 5 ns;

    dut : entity work.waveform_ddr_controller

        generic map (
            G_FIFO_DEPTH => 256
        )

        port map (

            CLK_I => clk,
            RST_I => rst,

            DESC_ENABLE_I => enabled,
            DESC_ADDR_I => addresses,
            DESC_REMAIN_I => remaining,
            LEVELS_I => levels,

            REQ_ADDR_O => req_addr,
            REQ_SAMPLES_O => req_samples,
            REQ_VALID_O => req_valid,
            REQ_READY_I => req_ready,

            READER_DONE_I => reader_done,
            READER_ERROR_I => reader_error,

            SAMPLE_DATA_I => sample_data,
            SAMPLE_VALID_I => sample_valid,
            SAMPLE_READY_O => sample_ready,
            SAMPLE_LAST_I => sample_last,

            PUSH_CHANNEL_O => push_channel,
            PUSH_DATA_O => push_data,
            PUSH_VALID_O => push_valid,
            PUSH_READY_I => push_ready,

            OWNER_VALID_O => owner_valid,
            OWNER_CHANNEL_O => owner_channel,

            COMP_VALID_O => comp_valid,
            COMP_READY_I => comp_ready,
            COMP_CHANNEL_O => comp_channel,
            COMP_SAMPLES_O => comp_samples,
            COMP_ERROR_O => comp_error

        );

    monitor : process(clk)
    begin

        if rising_edge(clk) then

            if rst = '1' then

                request_count <= 0;
                push_count <= 0;
                completion_count <= 0;

            else

                if req_valid = '1' and
                   req_ready = '1' then

                    request_count <= request_count+1;

                end if;

                if push_valid = '1' and
                   push_ready = '1' then

                    assert owner_valid = '1'
                        severity failure;

                    assert push_channel = owner_channel
                        report "Sample channel ownership lost"
                        severity failure;

                    push_count <= push_count+1;

                end if;

                if comp_valid = '1' and
                   comp_ready = '1' then

                    completion_count <=
                        completion_count+1;

                end if;

            end if;

        end if;

    end process;


    stimulus : process

        procedure set_descriptor(
            ch : natural;
            address : std_logic_vector(31 downto 0);
            count : natural;
            level : natural
        ) is
        begin

            enabled(ch) <= '1';

            addresses(32*ch+31 downto 32*ch) <=
                address;

            remaining(32*ch+31 downto 32*ch) <=
                std_logic_vector(
                    to_unsigned(count,32)
                );

            levels(16*ch+15 downto 16*ch) <=
                std_logic_vector(
                    to_unsigned(level,16)
                );

        end procedure;


        procedure accept_request(
            ch : natural;
            address : std_logic_vector(31 downto 0);
            count : natural
        ) is

            variable found : boolean := false;

        begin

            -- Bounded wait for round-robin grant.

            for k in 0 to 100 loop

                if req_valid = '1' then

                    found := true;
                    exit;

                end if;

                wait until falling_edge(clk);

            end loop;

            assert found
                report "Channel selection timed out"
                severity failure;

            -- Delay reader acceptance.

            for k in 1 to 5 loop

                assert req_valid = '1' and
                       req_addr = address and
                       unsigned(req_samples) =
                           to_unsigned(count,32)

                    report "Incorrect or unstable request"
                    severity failure;

                assert owner_valid = '1' and
                       unsigned(owner_channel) =
                           to_unsigned(ch,5)

                    report "Incorrect selected channel"
                    severity failure;

                assert push_valid = '0'
                    severity failure;

                wait until falling_edge(clk);

            end loop;

            req_ready <= '1';

            wait until rising_edge(clk);

            assert req_valid = '1'
                severity failure;

            wait until falling_edge(clk);

            req_ready <= '0';

            assert req_valid = '0'
                severity failure;

        end procedure;


        procedure send_samples(
            ch : natural;
            count : positive;
            seed : natural
        ) is

            variable value :
                std_logic_vector(15 downto 0);

        begin

            -- Send a synthetic validated burst.
            -- Reader DONE precedes the final sample.

            for i in 1 to count loop

                if i = count then

                    reader_done <= '1';

                    wait until rising_edge(clk);
                    wait until falling_edge(clk);

                    reader_done <= '0';

                    assert comp_valid = '0'
                        report "Premature burst completion"
                        severity failure;

                    assert owner_valid = '1'
                        severity failure;

                end if;

                value := std_logic_vector(
                    to_unsigned(seed+i,16)
                );

                sample_data <= value;
                sample_valid <= '1';

                sample_last <= '0';

                if i = count then
                    sample_last <= '1';
                end if;

                push_ready <= '0';

                -- Stall first and last samples.

                if i = 1 or i = count then

                    for k in 1 to 4 loop

                        wait until rising_edge(clk);

                        assert sample_ready = '0'
                            severity failure;

                        assert push_valid = '1' and
                               push_data = value and
                               unsigned(push_channel) =
                                   to_unsigned(ch,5)

                            report "Stalled sample routing mismatch"
                            severity failure;

                        assert comp_valid = '0'
                            severity failure;

                        wait until falling_edge(clk);

                    end loop;

                end if;

                push_ready <= '1';

                wait until rising_edge(clk);

                assert sample_ready = '1' and
                       push_valid = '1' and
                       push_data = value

                    report "Sample handshake mismatch"
                    severity failure;

                assert unsigned(push_channel) =
                    to_unsigned(ch,5)

                    report "Sample routed to wrong channel"
                    severity failure;

                wait until falling_edge(clk);

                sample_valid <= '0';
                sample_last <= '0';
                push_ready <= '0';

            end loop;

        end procedure;


        procedure accept_completion(
            ch : natural;
            count : natural;
            err : std_logic_vector(2 downto 0);
            disable_channel : boolean := true
        ) is

            variable found : boolean := false;

        begin

            for k in 0 to 100 loop

                if comp_valid = '1' then

                    found := true;
                    exit;

                end if;

                wait until falling_edge(clk);

            end loop;

            assert found
                report "Completion timeout"
                severity failure;

            -- Stall descriptor manager.

            for k in 1 to 5 loop

                assert comp_valid = '1' and
                       unsigned(comp_channel) =
                           to_unsigned(ch,5) and
                       unsigned(comp_samples) =
                           to_unsigned(count,8) and
                       comp_error = err

                    report "Completion metadata mismatch"
                    severity failure;

                assert owner_valid = '1' and
                       unsigned(owner_channel) =
                           to_unsigned(ch,5)

                    report "Ownership released too early"
                    severity failure;

                assert req_valid = '0' and
                       push_valid = '0'

                    report "New activity before completion"
                    severity failure;

                wait until falling_edge(clk);

            end loop;

            comp_ready <= '1';

            if disable_channel then

                enabled(ch) <= '0';

            end if;

            wait until rising_edge(clk);
            wait until falling_edge(clk);

            comp_ready <= '0';

            assert comp_valid = '0'
                severity failure;

        end procedure;


        procedure inject_reader_error is
        begin

            reader_error <= "010";
            reader_done <= '1';

            wait until rising_edge(clk);
            wait until falling_edge(clk);

            reader_done <= '0';
            reader_error <= "000";

        end procedure;

        variable before_push : natural;

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        -- CH0: completely full.
        -- CH1: only six free samples.
        -- CH8: exactly 32 free samples,
        --      first burst limited by 4 KiB boundary.
        -- CH17 and CH31: available.

        set_descriptor(
            0,x"40000000",128,256
        );

        set_descriptor(
            1,x"40002000",129,250
        );

        set_descriptor(
            8,x"40000FC0",129,224
        );

        set_descriptor(
            17,x"40003000",9,0
        );

        set_descriptor(
            31,x"40004000",1,0
        );

        rst <= '0';

        wait until falling_edge(clk);

        -- Full or insufficient-capacity channels
        -- must be skipped.

        accept_request(
            8,x"40000FC0",129
        );

        report "FULL_CHANNEL_SKIP_PASS";
        report "INSUFFICIENT_CAPACITY_SKIP_PASS";
        report "EXACT_FREE_SPACE_ADMISSION_PASS";
        report "REQUEST_BACKPRESSURE_STABILITY_PASS";

        send_samples(
            8,32,1000
        );

        -- CH8 retains a second eligible burst.
        -- Update the external descriptor on completion.

        accept_completion(
            8,32,"000",false
        );

        addresses(32*8+31 downto 32*8) <=
            x"40001000";

        remaining(32*8+31 downto 32*8) <=
            std_logic_vector(to_unsigned(97,32));

        levels(16*8+15 downto 16*8) <=
            (others => '0');

        report "DONE_BEFORE_FINAL_SAMPLE_PASS";
        report "ACTIVE_CHANNEL_OWNERSHIP_PASS";
        report "COMPLETION_BACKPRESSURE_PASS";

        -- Round-robin must serve CH17 before
        -- returning to CH8.

        accept_request(
            17,x"40003000",9
        );

        before_push := push_count;

        inject_reader_error;

        accept_completion(
            17,0,"010"
        );

        assert push_count = before_push
            report "Failed burst generated FIFO write"
            severity failure;

        report "AXI_ERROR_WITHOUT_FIFO_WRITE_PASS";

        accept_request(
            31,x"40004000",1
        );

        send_samples(
            31,1,2000
        );

        accept_completion(
            31,1,"000"
        );

        report "ROUND_ROBIN_FAIRNESS_PASS";

        -- Cursor wraps and returns to CH8.

        accept_request(
            8,x"40001000",97
        );

        send_samples(
            8,97,3000
        );

        accept_completion(
            8,97,"000"
        );

        report "ROUND_ROBIN_WRAPAROUND_PASS";

        -- Simulate free space becoming available
        -- in the previously blocked channels.

        levels(15 downto 0) <=
            std_logic_vector(to_unsigned(128,16));

        levels(31 downto 16) <=
            std_logic_vector(to_unsigned(128,16));

        accept_request(
            0,x"40000000",128
        );

        send_samples(
            0,128,4000
        );

        accept_completion(
            0,128,"000"
        );

        accept_request(
            1,x"40002000",129
        );

        send_samples(
            1,128,5000
        );

        accept_completion(
            1,128,"000"
        );

        report "PREVIOUSLY_BLOCKED_CHANNEL_RECOVERY_PASS";

        -- Invalid descriptor must not generate
        -- a reader request.

        set_descriptor(
            3,x"60000000",16,0
        );

        accept_completion(
            3,0,"001"
        );

        report "INVALID_DESCRIPTOR_NO_AXI_REQUEST_PASS";

        -- All channels are now disabled.

        for k in 1 to 70 loop

            wait until falling_edge(clk);

            assert req_valid = '0' and
                   push_valid = '0' and
                   comp_valid = '0'

                report "Activity with no enabled channels"
                severity failure;

        end loop;

        assert request_count = 6
            report "Unexpected request count"
            severity failure;

        assert push_count = 386
            report "Unexpected delivered sample count"
            severity failure;

        assert completion_count = 7
            report "Unexpected completion count"
            severity failure;

        report "ALL_CHANNELS_DISABLED_IDLE_PASS";
        report "CONTROLLER_SAMPLE_ACCOUNTING_PASS";

        report "TOTAL_READER_REQUESTS=" &
            integer'image(request_count);

        report "TOTAL_FIFO_WRITES=" &
            integer'image(push_count);

        report "TOTAL_COMPLETIONS=" &
            integer'image(completion_count);

        report "WAVEFORM_DDR_CONTROLLER_TEST_PASS";

        finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 200 us;

        assert false
            report "DDR controller watchdog expired"
            severity failure;

        wait;

    end process;

end architecture;