library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

use std.env.all;

entity tb_waveform_descriptor_manager is
end entity;

architecture sim of tb_waveform_descriptor_manager is

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal load_channel :
        std_logic_vector(4 downto 0) :=
        (others => '0');

    signal load_addr :
        std_logic_vector(31 downto 0) :=
        (others => '0');

    signal load_samples :
        std_logic_vector(31 downto 0) :=
        (others => '0');

    signal load_valid : std_logic := '0';
    signal load_ready : std_logic;
    signal load_done : std_logic;

    signal load_error :
        std_logic_vector(2 downto 0);

    signal reuse_safe :
        std_logic_vector(31 downto 0) :=
        (others => '1');

    signal owner_valid : std_logic := '0';

    signal owner_channel :
        std_logic_vector(4 downto 0) :=
        (others => '0');

    signal comp_valid : std_logic := '0';
    signal comp_ready : std_logic;

    signal comp_channel :
        std_logic_vector(4 downto 0) :=
        (others => '0');

    signal comp_samples :
        std_logic_vector(7 downto 0) :=
        (others => '0');

    signal comp_error :
        std_logic_vector(2 downto 0) := "000";

    signal enabled :
        std_logic_vector(31 downto 0);

    signal finished :
        std_logic_vector(31 downto 0);

    signal addresses :
        std_logic_vector(1023 downto 0);

    signal remaining :
        std_logic_vector(1023 downto 0);

    signal bases :
        std_logic_vector(1023 downto 0);

    signal totals :
        std_logic_vector(1023 downto 0);

    signal channel_errors :
        std_logic_vector(95 downto 0);

    signal protocol_error : std_logic;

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

            DESC_BASE_O => bases,
            DESC_TOTAL_O => totals,

            FETCH_FINISHED_O => finished,

            CHANNEL_ERROR_O => channel_errors,

            PROTOCOL_ERROR_O => protocol_error

        );

    stimulus : process

        procedure check_channel(
            ch : natural;
            address : std_logic_vector(31 downto 0);
            count : natural;
            active : std_logic;
            complete : std_logic;
            err : std_logic_vector(2 downto 0)
        ) is
        begin

            assert addresses(
                32*ch+31 downto 32*ch
            ) = address
                report "Descriptor address mismatch"
                severity failure;

            assert unsigned(remaining(
                32*ch+31 downto 32*ch
            )) = to_unsigned(count,32)
                report "Remaining count mismatch"
                severity failure;

            assert enabled(ch) = active and
                   finished(ch) = complete
                report "Descriptor state mismatch"
                severity failure;

            assert channel_errors(
                3*ch+2 downto 3*ch
            ) = err
                report "Descriptor error mismatch"
                severity failure;

        end procedure;


        procedure publish(
            ch : natural;
            address : std_logic_vector(31 downto 0);
            count : std_logic_vector(31 downto 0);
            err : std_logic_vector(2 downto 0) := "000"
        ) is
        begin

            load_channel <= std_logic_vector(
                to_unsigned(ch,5)
            );

            load_addr <= address;
            load_samples <= count;
            load_valid <= '1';

            wait until rising_edge(clk);

            assert load_ready = '1'
                report "Descriptor publication blocked"
                severity failure;

            wait until falling_edge(clk);

            load_valid <= '0';

            assert load_done = '1' and
                   load_error = err
                report "Publication response mismatch"
                severity failure;

            wait until falling_edge(clk);

            assert load_done = '0'
                report "LOAD_DONE pulse repeated"
                severity failure;

        end procedure;


        procedure blocked_publish(
            ch : natural
        ) is
        begin

            load_channel <= std_logic_vector(
                to_unsigned(ch,5)
            );

            load_addr <= x"40008000";

            load_samples <= x"00000020";

            load_valid <= '1';

            for n in 1 to 5 loop

                wait until rising_edge(clk);

                assert load_ready = '0'
                    report "Unsafe replacement accepted"
                    severity failure;

                wait until falling_edge(clk);

                assert load_done = '0'
                    severity failure;

            end loop;

            load_valid <= '0';

        end procedure;


        procedure complete_burst(
            ch : natural;
            count : natural;
            err : std_logic_vector(2 downto 0) := "000";
            valid_owner : boolean := true
        ) is
        begin

            owner_valid <= '1';

            if not valid_owner then
                owner_valid <= '0';
            end if;

            owner_channel <= std_logic_vector(
                to_unsigned(ch,5)
            );

            comp_channel <= std_logic_vector(
                to_unsigned(ch,5)
            );

            comp_samples <= std_logic_vector(
                to_unsigned(count,8)
            );

            comp_error <= err;
            comp_valid <= '1';

            wait until rising_edge(clk);

            assert comp_ready = '1'
                severity failure;

            wait until falling_edge(clk);

            comp_valid <= '0';
            comp_error <= "000";
            owner_valid <= '0';

        end procedure;

        variable address :
            std_logic_vector(31 downto 0);

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        assert enabled = x"00000000" and
               finished = x"00000000" and
               protocol_error = '0'
            severity failure;

        rst <= '0';

        wait until falling_edge(clk);

        -- Invalid descriptor publication.

        publish(
            0,x"60000000",x"00000001","001"
        );

        publish(
            0,x"40000010",x"00000001","001"
        );

        publish(
            0,x"40000000",x"00000000","001"
        );

        publish(
            0,x"40000000",x"FFFFFFFF","001"
        );

        publish(
            0,x"5FFFFFC0",x"00000021","001"
        );

        check_channel(
            0,x"00000000",0,'0','0',"000"
        );

        assert enabled = x"00000000"
            severity failure;

        report "INVALID_DESCRIPTOR_PUBLICATION_PASS";

        -- Two independent channels.

        publish(
            8,x"40000FC0",x"00000081"
        );

        publish(
            31,x"40004000",x"00000001"
        );

        check_channel(
            8,x"40000FC0",129,'1','0',"000"
        );

        check_channel(
            31,x"40004000",1,'1','0',"000"
        );

        -- Active descriptor must not be overwritten.

        blocked_publish(8);

        check_channel(
            8,x"40000FC0",129,'1','0',"000"
        );

        report "ACTIVE_DESCRIPTOR_PROTECTION_PASS";

        -- Complete first boundary-limited burst.

        complete_burst(8,32);

        check_channel(
            8,x"40001000",97,'1','0',"000"
        );

        assert bases(
            32*8+31 downto 32*8
        ) = x"40000FC0"
            severity failure;

        assert totals(
            32*8+31 downto 32*8
        ) = x"00000081"
            severity failure;

        report "BOUNDARY_BURST_CURSOR_UPDATE_PASS";
        report "ORIGINAL_DESCRIPTOR_METADATA_PASS";

        -- Finish channel 31 independently.

        complete_burst(31,1);

        check_channel(
            31,x"40004000",0,'0','1',"000"
        );

        check_channel(
            8,x"40001000",97,'1','0',"000"
        );

        report "INDEPENDENT_CHANNEL_PROGRESS_PASS";

        -- Final partial burst.

        complete_burst(8,97);

        check_channel(
            8,x"40001000",0,'0','1',"000"
        );

        report "FINAL_PARTIAL_BURST_COMPLETION_PASS";

        -- Fetch finished does not mean safe reuse.

        reuse_safe(8) <= '0';

        blocked_publish(8);

        check_channel(
            8,x"40001000",0,'0','1',"000"
        );

        report "UNSAFE_BUFFER_REUSE_REJECTION_PASS";

        -- Even a finished channel cannot be
        -- replaced while controller ownership holds.

        reuse_safe(8) <= '1';
        owner_valid <= '1';
        owner_channel <= "01000";

        blocked_publish(8);

        owner_valid <= '0';

        report "OWNED_DESCRIPTOR_PROTECTION_PASS";

        -- New descriptor accepted once reuse is safe.

        publish(
            8,x"40008000",x"00000008"
        );

        check_channel(
            8,x"40008000",8,'1','0',"000"
        );

        complete_burst(8,8);

        report "SAFE_DESCRIPTOR_REPUBLICATION_PASS";

        -- AXI error must preserve read cursor and
        -- disable further fetching.

        publish(
            17,x"40010000",x"00000101"
        );

        complete_burst(17,128);

        check_channel(
            17,x"40010100",129,'1','0',"000"
        );

        complete_burst(17,0,"010");

        check_channel(
            17,x"40010100",129,'0','0',"010"
        );

        report "AXI_ERROR_FAIL_STOP_PASS";
        report "FAILED_BURST_CURSOR_PRESERVED_PASS";

        reuse_safe(17) <= '0';

        blocked_publish(17);

        reuse_safe(17) <= '1';

        publish(
            17,x"40010000",x"00000008"
        );

        check_channel(
            17,x"40010000",8,'1','0',"000"
        );

        complete_burst(17,8);

        report "CHANNEL_ERROR_RECOVERY_PASS";

        -- Invalid completion count.

        publish(
            4,x"40020000",x"00000080"
        );

        complete_burst(4,127);

        check_channel(
            4,x"40020000",128,'0','0',"110"
        );

        assert protocol_error = '1'
            severity failure;

        report "INCORRECT_COMPLETION_COUNT_PASS";

        -- Unsolicited completion must not
        -- modify the active descriptor.

        publish(
            2,x"40030000",x"00000008"
        );

        complete_burst(2,8,"000",false);

        check_channel(
            2,x"40030000",8,'1','0',"000"
        );

        complete_burst(2,8);

        check_channel(
            2,x"40030000",0,'0','1',"000"
        );

        report "UNOWNED_COMPLETION_NO_CURSOR_UPDATE_PASS";

        -- Publish and verify every channel.

        for ch in 0 to 31 loop

            address := std_logic_vector(
                unsigned'(x"41000000") +
                to_unsigned(ch*4096,32)
            );

            publish(
                ch,address,x"00000001"
            );

            check_channel(
                ch,address,1,'1','0',"000"
            );

        end loop;

        assert enabled = x"FFFFFFFF"
            severity failure;

        report "ALL_32_DESCRIPTORS_ACTIVE_PASS";

        -- Complete in reverse channel order.
        -- Check that all addresses remain correct.

        for ch in 31 downto 0 loop

            address := std_logic_vector(
                unsigned'(x"41000000") +
                to_unsigned(ch*4096,32)
            );

            complete_burst(ch,1);

            check_channel(
                ch,address,0,'0','1',"000"
            );

        end loop;

        assert enabled = x"00000000" and
               finished = x"FFFFFFFF"
            severity failure;

        assert remaining =
            (remaining'range => '0')
            severity failure;

        assert channel_errors =
            (channel_errors'range => '0')
            severity failure;

        report "ALL_32_DESCRIPTORS_FINISHED_PASS";
        report "GLOBAL_DESCRIPTOR_ISOLATION_PASS";

        -- Reset clears descriptors and sticky status.

        rst <= '1';

        wait until rising_edge(clk);
        wait until falling_edge(clk);

        assert enabled = x"00000000" and
               finished = x"00000000" and
               protocol_error = '0'
            severity failure;

        assert addresses =
            (addresses'range => '0')
            severity failure;

        assert remaining =
            (remaining'range => '0')
            severity failure;

        assert bases =
            (bases'range => '0')
            severity failure;

        assert totals =
            (totals'range => '0')
            severity failure;

        report "DESCRIPTOR_RESET_PASS";

        report "TOTAL_VERIFIED_CHANNELS=32";

        report "WAVEFORM_DESCRIPTOR_MANAGER_TEST_PASS";

        finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 100 us;

        assert false
            report "Descriptor manager watchdog expired"
            severity failure;

        wait;

    end process;

end architecture;