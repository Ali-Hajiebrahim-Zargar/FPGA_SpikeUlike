library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_snbl_control_backend is end entity;
architecture sim of tb_snbl_control_backend is
    signal clk : std_logic := '0';
    signal rst,permit,quiet : std_logic := '0';
    signal pins,logical_in : std_logic_vector(10 downto 0) := (others=>'0');
    signal pads,oe : std_logic_vector(7 downto 0);
    signal armed,manual,cv,cr,rv,rr : std_logic := '0';
    signal op,status : std_logic_vector(7 downto 0) := (others=>'0');
    signal args : std_logic_vector(127 downto 0) := (others=>'0');
    signal result : std_logic_vector(191 downto 0);
    signal sd,md : std_logic_vector(135 downto 0) := (others=>'0');
    signal sv,sr,mv,map_valid,map_busy : std_logic := '0';
    signal mr : std_logic := '1';
    signal epoch : std_logic_vector(31 downto 0);
    signal cls : std_logic_vector(1 downto 0);
    signal taxel,upstream : std_logic_vector(6 downto 0);
    constant C_ZERO : std_logic_vector(127 downto 0) := (others=>'0');
    constant C_MAP : std_logic_vector(127 downto 0) := x"03FFFFFFFFFFFFFFFF01000000000000";
    constant C_PIN : std_logic_vector(127 downto 0) := x"0A987654320176543201000004000000";
begin
    clk<=not clk after 5 ns;
    dut : entity work.snbl_control_backend
        port map (CLK_I=>clk,RST_I=>rst,PERMIT_I=>permit,QUIESCENT_I=>quiet,
            PAD_IN_I=>pins,PAD_OUT_O=>pads,PAD_OE_O=>oe,LOGICAL_IN_O=>logical_in,
            AUTO_OUT_I=>x"80",ARMED_O=>armed,MANUAL_O=>manual,
            CMD_OPCODE_I=>op,CMD_ARGS_I=>args,CMD_VALID_I=>cv,CMD_READY_O=>cr,
            RSP_STATUS_O=>status,RSP_DATA_O=>result,RSP_VALID_O=>rv,RSP_READY_I=>rr,
            FIFO_LEVEL_I=>x"0123",FIFO_FULL_I=>'1',RX_FAULT_I=>'1',RX_FAULT_CODE_I=>"10",
            S_DATA_I=>sd,S_VALID_I=>sv,S_READY_O=>sr,M_DATA_O=>md,M_VALID_O=>mv,M_READY_I=>mr,
            M_EPOCH_O=>epoch,M_CLASS_O=>cls,M_TAXEL_O=>taxel,M_UPSTREAM_ADDR_O=>upstream,
            MAP_VALID_O=>map_valid,MAP_BUSY_O=>map_busy);
    watchdog : process
    begin
        wait for 100 us;
        assert false report "Control backend watchdog" severity failure;wait;
    end process;
    stimulus : process
        procedure step is
        begin wait until rising_edge(clk);wait for 1 ns;end procedure;
        procedure start_cmd(constant opcode : std_logic_vector(7 downto 0);
                            constant a : std_logic_vector(127 downto 0)) is
        begin
            assert cr='1' severity failure;
            op<=opcode;args<=a;cv<='1';step;cv<='0';
            -- Verify latched command, not changing live arguments.
            op<=x"FF";args<=(others=>'0');
        end procedure;
        procedure wait_reply(constant expected : std_logic_vector(7 downto 0)) is
        begin
            if rv/='1' then wait until rv='1';end if;
            wait for 1 ns;
            assert status=expected and cr='0' severity failure;
        end procedure;
        procedure finish_reply is
            variable saved : std_logic_vector(191 downto 0);
            variable saved_status : std_logic_vector(7 downto 0);
        begin
            saved:=result;saved_status:=status;
            for k in 1 to 5 loop
                step;
                assert rv='1' and result=saved and status=saved_status and cr='0'
                    report "Backend reply changed under stall" severity failure;
            end loop;
            rr<='1';step;rr<='0';
            assert cr='1' and rv='0' severity failure;
        end procedure;
        procedure cmd(constant opcode : std_logic_vector(7 downto 0);
                      constant a : std_logic_vector(127 downto 0);
                      constant st : std_logic_vector(7 downto 0)) is
        begin start_cmd(opcode,a);wait_reply(st);finish_reply;end procedure;
    begin
        rst<='1';step;rst<='0';step;
        assert oe=x"00" and armed='0' and map_valid='0' severity failure;
        cmd(x"03",C_ZERO,x"10");
        permit<='1';quiet<='1';pins<="00000000010";step;step;
        start_cmd(x"02",C_PIN);wait_reply(x"00");
        assert result(151 downto 104)=x"0A9876543201" and
               result(103 downto 72)=x"76543201" and result(55 downto 48)=x"04"
            report "Pin map readback mismatch" severity failure;
        assert logical_in="00000000001" severity failure;finish_reply;
        start_cmd(x"03",x"01000000000000000000000000000000");wait_reply(x"00");
        assert armed='1' and manual='1' and oe=x"FF" and result(185 downto 184)="11"
            severity failure;finish_reply;
        cmd(x"05",x"02000000000000000000000000000000",x"00");
        assert pads=x"05" severity failure;
        cmd(x"05",x"03000000000000000000000000000000",x"10");
        assert pads=x"05" severity failure;
        cmd(x"02",C_PIN,x"10");
        cmd(x"06",C_MAP,x"10");
        cmd(x"04",C_ZERO,x"00");
        assert armed='0' and oe=x"00" severity failure;
        start_cmd(x"01",C_ZERO);wait_reply(x"00");
        assert result(191 downto 184)=x"0C" and result(183 downto 168)=x"0002"
            severity failure;finish_reply;
        report "Pin commands, mapped manual outputs, rejection and readback: PASS";
        start_cmd(x"06",C_MAP);
        if map_busy/='1' then wait until map_busy='1';end if;
        for i in 1 to 60 loop step;assert rv='0' and map_busy='1' severity failure;end loop;
        wait_reply(x"00");
        assert map_valid='1' and map_busy='0' and result(191 downto 184)=x"05" and
               result(183 downto 176)=x"42" and result(175 downto 144)=x"00000001" and
               result(143 downto 72)=x"03FFFFFFFFFFFFFFFF" severity failure;
        finish_reply;
        sd<=(135 downto 7=>'0') & "0000001";sv<='1';wait for 1 ns;
        assert mv='1' and sr='1' and cls="01" and unsigned(taxel)=66 and
               epoch=x"00000001" and md=sd severity failure;
        step;sv<='0';
        start_cmd(x"07",C_ZERO);wait_reply(x"00");
        assert result(175 downto 144)=x"00000001" severity failure;finish_reply;
        start_cmd(x"06",C_MAP);
        if map_busy/='1' then wait until map_busy='1';end if;
        quiet<='0';wait_reply(x"11");
        assert map_valid='0' and map_busy='0' and result(184)='0' severity failure;finish_reply;
        start_cmd(x"08",C_ZERO);wait_reply(x"00");
        assert result(191 downto 160)=x"01230302" and
               result(159 downto 0)=(159 downto 0=>'0') severity failure;finish_reply;
        report "Map completion, epoch readback, abort and RX status: PASS";
        quiet<='1';cmd(x"03",C_ZERO,x"00");
        assert armed='1' and manual='0' and oe=x"FF" severity failure;
        permit<='0';step;assert armed='0' and oe=x"00" severity failure;
        permit<='1';step;assert armed='0' and oe=x"00" severity failure;
        report "SNBL_CONTROL_BACKEND_TEST_PASS";
        std.env.stop;wait;
    end process;
end architecture;
