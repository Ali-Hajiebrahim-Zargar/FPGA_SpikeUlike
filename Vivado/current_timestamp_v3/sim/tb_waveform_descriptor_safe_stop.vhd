library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_waveform_descriptor_safe_stop is
end entity;

architecture sim of tb_waveform_descriptor_safe_stop is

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

    signal owner_valid : std_logic := '0';

    signal owner_channel : std_logic_vector(4 downto 0)
        := (others => '0');

    signal comp_valid : std_logic := '0';
    signal comp_ready : std_logic;

    signal comp_channel : std_logic_vector(4 downto 0)
        := (others => '0');

    signal comp_samples : std_logic_vector(7 downto 0)
        := (others => '0');

    signal comp_error : std_logic_vector(2 downto 0)
        := "000";

    signal enabled : std_logic_vector(31 downto 0);

    signal addresses : std_logic_vector(1023 downto 0);
    signal remaining : std_logic_vector(1023 downto 0);

    signal finished : std_logic_vector(31 downto 0);
    signal channel_error : std_logic_vector(95 downto 0);

    signal protocol_error : std_logic;

    signal stop_mask : std_logic_vector(31 downto 0)
        := (others => '0');

    signal fetch_admit : std_logic_vector(31 downto 0);
    signal stop_pending : std_logic_vector(31 downto 0);

begin

    clk <= not clk after 5 ns;

    dut : entity work.waveform_descriptor_manager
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

            OWNER_VALID_I => owner_valid,
            OWNER_CHANNEL_I => owner_channel,

            COMP_VALID_I => comp_valid,
            COMP_READY_O => comp_ready,
            COMP_CHANNEL_I => comp_channel,
            COMP_SAMPLES_I => comp_samples,
            COMP_ERROR_I => comp_error,

            DESC_ENABLE_O => enabled,
            DESC_ADDR_O => addresses,
            DESC_REMAIN_O => remaining,
            DESC_BASE_O => open,
            DESC_TOTAL_O => open,

            FETCH_FINISHED_O => finished,
            CHANNEL_ERROR_O => channel_error,
            PROTOCOL_ERROR_O => protocol_error,

            STOP_MASK_I => stop_mask,
            FETCH_ADMIT_O => fetch_admit,
            STOP_PENDING_O => stop_pending
        );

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

            load_channel <= std_logic_vector(
                to_unsigned(ch,5)
            );

            load_addr <= addr;

            load_samples <= std_logic_vector(
                to_unsigned(count,32)
            );

            load_valid <= '1';

            wait for 1 ns;

            assert load_ready = '1'
                report "Expected publication permission"
                severity failure;

            step;

            assert load_done = '1' and
                   load_error = "000"
                report "Descriptor publication failed"
                severity failure;

            load_valid <= '0';

            assert enabled(ch) = '1' and
                   fetch_admit(ch) = '1'
                report "Descriptor not admitted"
                severity failure;

            step;

        end procedure;

        procedure take_owner(ch : natural) is
        begin

            owner_channel <= std_logic_vector(
                to_unsigned(ch,5)
            );

            owner_valid <= '1';

            step;

        end procedure;

        procedure complete(
            ch : natural;
            count : natural;
            err : std_logic_vector(2 downto 0)
        ) is
        begin

            comp_channel <= std_logic_vector(
                to_unsigned(ch,5)
            );

            comp_samples <= std_logic_vector(
                to_unsigned(count,8)
            );

            comp_error <= err;
            comp_valid <= '1';

            wait for 1 ns;

            assert comp_ready = '1'
                severity failure;

            step;

            comp_valid <= '0';

        end procedure;

    begin

        step;
        step;

        rst <= '0';
        step;

        assert enabled = x"00000000" and
               fetch_admit = x"00000000" and
               stop_pending = x"00000000"
            severity failure;

        -- Test 1: stop a channel without outstanding ownership.

        publish(0,x"40000000",257);
        publish(1,x"40001000",129);

        stop_mask(0) <= '1';

        wait for 1 ns;

        assert fetch_admit(0) = '0' and
               enabled(0) = '1'
            report "Immediate admission block failed"
            severity failure;

        assert fetch_admit(1) = '1'
            report "Unrelated channel was blocked"
            severity failure;

        step;

        assert enabled(0) = '0' and
               stop_pending(0) = '0' and
               finished(0) = '0'
            severity failure;

        stop_mask(0) <= '0';
        step;

        report "UNOWNED_STOP_PASS";

        -- Test 2: stop during an owned, non-final burst.

        publish(5,x"40002000",257);
        take_owner(5);

        stop_mask(5) <= '1';

        wait for 1 ns;

        assert fetch_admit(5) = '0' and
               enabled(5) = '1'
            severity failure;

        step;

        stop_mask(5) <= '0';

        for i in 1 to 20 loop

            step;

            assert enabled(5) = '1' and
                   stop_pending(5) = '1' and
                   fetch_admit(5) = '0'
                report "Pending stop lost ownership"
                severity failure;

            assert fetch_admit(1) = '1'
                severity failure;

        end loop;

        -- Normal completion must still update the cursor.

        complete(5,128,"000");

        assert protocol_error = '0'
            report "Valid completion rejected during stop"
            severity failure;

        assert addresses(191 downto 160) = x"40002100"
            report "Stopped descriptor address mismatch"
            severity failure;

        assert remaining(191 downto 160) = x"00000081"
            report "Stopped descriptor remaining count mismatch"
            severity failure;

        assert enabled(5) = '1' and
               stop_pending(5) = '1' and
               fetch_admit(5) = '0'
            severity failure;

        owner_valid <= '0';
        step;

        assert enabled(5) = '0' and
               stop_pending(5) = '0' and
               fetch_admit(5) = '0' and
               finished(5) = '0'
            severity failure;

        report "OWNED_BURST_DRAIN_PASS";
        report "COMPLETION_ACCOUNTING_PASS";

        -- Test 3: external FIFO/DAC safety still controls reuse.

        load_channel <= std_logic_vector(to_unsigned(5,5));
        load_addr <= x"40003000";
        load_samples <= x"00000011";

        reuse_safe(5) <= '0';
        load_valid <= '1';

        wait for 1 ns;

        assert load_ready = '0'
            report "Unsafe replacement admitted"
            severity failure;

        for i in 1 to 4 loop

            step;

            assert load_done = '0'
                severity failure;

        end loop;

        reuse_safe(5) <= '1';

        wait for 1 ns;

        assert load_ready = '1'
            severity failure;

        step;

        assert load_done = '1' and
               load_error = "000" and
               enabled(5) = '1' and
               fetch_admit(5) = '1'
            severity failure;

        load_valid <= '0';
        step;

        report "REUSE_SAFETY_GUARD_PASS";

        -- Test 4: stop and final completion on the same edge.

        take_owner(5);

        stop_mask(5) <= '1';

        complete(5,17,"000");

        assert protocol_error = '0' and
               fetch_admit(5) = '0' and
               stop_pending(5) = '1'
            severity failure;

        stop_mask(5) <= '0';
        owner_valid <= '0';
        step;

        assert enabled(5) = '0' and
               finished(5) = '0' and
               stop_pending(5) = '0'
            severity failure;

        assert remaining(191 downto 160) = x"00000000"
            severity failure;

        report "FINAL_COMPLETION_STOP_RACE_PASS";

        -- Test 5: preserve AXI error status during stop.

        publish(17,x"40004000",257);
        take_owner(17);

        stop_mask(17) <= '1';
        step;

        stop_mask(17) <= '0';

        complete(17,0,"010");

        assert channel_error(53 downto 51) = "010"
            report "AXI error was lost during stop"
            severity failure;

        assert remaining(575 downto 544) = x"00000101"
            severity failure;

        assert protocol_error = '0' and
               stop_pending(17) = '1'
            severity failure;

        owner_valid <= '0';
        step;

        assert stop_pending(17) = '0' and
               enabled(17) = '0' and
               channel_error(53 downto 51) = "010"
            severity failure;

        report "STOP_WITH_AXI_ERROR_PASS";

        -- Test 6: simultaneous stop and publication.

        load_channel <= std_logic_vector(to_unsigned(31,5));
        load_addr <= x"40005000";
        load_samples <= x"00000001";

        stop_mask(31) <= '1';
        load_valid <= '1';

        wait for 1 ns;

        assert load_ready = '0'
            severity failure;

        step;

        assert load_done = '0' and
               enabled(31) = '0'
            severity failure;

        stop_mask(31) <= '0';

        wait for 1 ns;

        assert load_ready = '1'
            severity failure;

        step;

        assert load_done = '1' and
               enabled(31) = '1'
            severity failure;

        load_valid <= '0';
        step;

        report "STOP_LOAD_PRIORITY_PASS";

        -- Test 7: simultaneous stop across all 32 channels.

        stop_mask <= (others => '1');

        wait for 1 ns;

        assert fetch_admit = x"00000000"
            severity failure;

        step;

        assert enabled = x"00000000" and
               stop_pending = x"00000000"
            severity failure;

        stop_mask <= (others => '0');
        step;

        -- Previously stopped descriptors must not restart.

        for i in 1 to 10 loop

            step;

            assert fetch_admit = x"00000000"
                severity failure;

        end loop;

        report "ALL_CHANNEL_STOP_PASS";
        report "NO_UNINTENDED_RESTART_PASS";

        -- Test 8: reset clears stop state.
        -- A real AXI reset must be coordinated system-wide.

        publish(8,x"40006000",129);
        take_owner(8);

        stop_mask(8) <= '1';
        step;

        assert stop_pending(8) = '1'
            severity failure;

        stop_mask <= (others => '0');
        owner_valid <= '0';
        rst <= '1';

        step;

        assert enabled = x"00000000" and
               stop_pending = x"00000000" and
               fetch_admit = x"00000000" and
               protocol_error = '0'
            severity failure;

        rst <= '0';
        step;

        report "SAFE_STOP_RESET_PASS";

        report "TOTAL_DIRECTED_TEST_GROUPS=8";
        report "WAVEFORM_DESCRIPTOR_SAFE_STOP_TEST_PASS";

        std.env.stop;
        wait;

    end process;

    watchdog : process
    begin

        wait for 100 us;

        assert false
            report "Safe stop test timeout"
            severity failure;

        wait;

    end process;

end architecture;
