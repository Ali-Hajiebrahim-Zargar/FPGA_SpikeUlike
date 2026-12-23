library ieee;
use ieee.std_logic_1164.all;

entity tb_snbl_pin_controller is end entity;
architecture sim of tb_snbl_pin_controller is
    signal clk : std_logic := '0';
    signal rst, permit, quiet : std_logic := '0';
    signal pins, logical_in, monitor, in_inv, read_in_inv : std_logic_vector(10 downto 0) := (others=>'0');
    signal pads, oe, auto_out, manual_value, out_inv, read_out_inv : std_logic_vector(7 downto 0) := (others=>'0');
    signal imap, read_imap : std_logic_vector(43 downto 0) := x"A9876543210";
    signal omap, read_omap : std_logic_vector(31 downto 0) := x"76543210";
    signal cfg, arm, manual_mode, disarm, write_manual : std_logic := '0';
    signal armed, manual, accept_cmd, reject_cmd : std_logic;
begin
    clk <= not clk after 5 ns;
    dut : entity work.snbl_pin_controller
        port map (CLK_I=>clk,RST_I=>rst,PERMIT_I=>permit,QUIESCENT_I=>quiet,
                  PAD_IN_I=>pins,PAD_OUT_O=>pads,PAD_OE_O=>oe,
                  LOGICAL_IN_O=>logical_in,PIN_MONITOR_O=>monitor,AUTO_OUT_I=>auto_out,
                  CFG_APPLY_I=>cfg,CFG_IN_MAP_I=>imap,CFG_OUT_MAP_I=>omap,
                  CFG_IN_INV_I=>in_inv,CFG_OUT_INV_I=>out_inv,
                  ARM_I=>arm,MANUAL_MODE_I=>manual_mode,DISARM_I=>disarm,
                  MANUAL_WRITE_I=>write_manual,MANUAL_VALUE_I=>manual_value,
                  ARMED_O=>armed,MANUAL_O=>manual,CMD_ACCEPT_O=>accept_cmd,CMD_REJECT_O=>reject_cmd,
                  ACTIVE_IN_MAP_O=>read_imap,ACTIVE_OUT_MAP_O=>read_omap,
                  ACTIVE_IN_INV_O=>read_in_inv,ACTIVE_OUT_INV_O=>read_out_inv);
    stimulus : process
        procedure step is
        begin wait until rising_edge(clk); wait for 1 ns; end procedure;
        procedure accepted is
        begin assert accept_cmd='1' and reject_cmd='0' severity failure; end procedure;
        procedure rejected is
        begin assert accept_cmd='0' and reject_cmd='1' severity failure; end procedure;
    begin
        rst <= '1'; step; rst <= '0'; step;
        assert oe=x"00" and armed='0' and read_imap=x"A9876543210" and
               read_omap=x"76543210" severity failure;
        arm <= '1'; step; rejected; arm <= '0';
        permit <= '1'; arm <= '1'; step; rejected; arm <= '0';
        quiet <= '1';
        -- Swap logical indices 0/1 in both directions, invert logical index 2.
        imap <= x"A9876543201"; omap <= x"76543201";
        in_inv <= "00000000100"; out_inv <= x"04";
        cfg <= '1'; step; accepted; cfg <= '0';
        assert read_imap=x"A9876543201" and read_omap=x"76543201" and
               read_in_inv="00000000100" and read_out_inv=x"04" severity failure;
        pins <= "00000000010"; auto_out <= x"01";
        step; step;
        assert logical_in="00000000101" and monitor=pins and oe=x"00" severity failure;
        -- Reject duplicate and out-of-range mapping atomically.
        imap <= x"A9876543200"; cfg <= '1'; step; rejected;
        imap <= x"B9876543201"; step; rejected;
        imap <= x"A9876543201"; omap <= x"76543208"; step; rejected;
        cfg <= '0'; omap <= x"76543201";
        assert read_imap=x"A9876543201" and read_omap=x"76543201" severity failure;
        -- Conflicting commands are rejected.
        cfg <= '1'; arm <= '1'; step; rejected;
        cfg <= '0'; arm <= '0'; step;
        arm <= '1'; step; accepted; arm <= '0';
        assert armed='1' and manual='0' and oe=x"FF" and pads=x"06" severity failure;
        -- Live configuration and manual writes in automatic mode are rejected.
        imap <= x"A9876543210"; cfg <= '1'; step; rejected; cfg <= '0';
        write_manual <= '1'; manual_value <= x"02"; step; rejected; write_manual <= '0';
        assert read_imap=x"A9876543201" and pads=x"06" severity failure;
        disarm <= '1'; step; accepted; disarm <= '0';
        assert oe=x"00" and armed='0' severity failure;
        manual_mode <= '1'; arm <= '1'; step; accepted; arm <= '0';
        assert manual='1' and pads=x"04" and oe=x"FF" severity failure;
        manual_value <= x"02"; write_manual <= '1'; step; accepted;
        assert pads=x"05" severity failure;
        manual_value <= x"03"; step; rejected;
        manual_value <= x"30"; step; rejected; write_manual <= '0';
        assert pads=x"05" severity failure;
        -- Permission loss drops OE, then clears armed; restoring permit is not rearm.
        permit <= '0'; wait for 1 ns;
        assert oe=x"00" severity failure;
        step; permit <= '1'; step;
        assert armed='0' and oe=x"00" and manual='0' severity failure;
        rst <= '1'; step; rst <= '0'; step;
        assert oe=x"00" and read_imap=x"A9876543210" and read_omap=x"76543210"
            and read_in_inv="00000000000" and read_out_inv=x"00" severity failure;
        report "SNBL_PIN_CONTROLLER_TEST_PASS";
        std.env.stop;
        wait;
    end process;
end architecture;
