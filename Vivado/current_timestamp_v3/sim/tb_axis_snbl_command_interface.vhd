library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_axis_snbl_command_interface is end entity;
architecture sim of tb_axis_snbl_command_interface is
    signal clk : std_logic := '0';
    signal rst : std_logic := '1';
    signal sd, md, op, status : std_logic_vector(7 downto 0) := (others=>'0');
    signal sk : std_logic_vector(0 downto 0) := "1";
    signal sv, sl, sr, cv, cr, rv, rr, mv, ml, mr, tv, busy : std_logic := '0';
    signal tx : std_logic_vector(31 downto 0);
    signal args : std_logic_vector(127 downto 0);
    signal result : std_logic_vector(191 downto 0) := (others=>'0');
    signal mt : std_logic_vector(63 downto 0);
    signal now_time : std_logic_vector(63 downto 0) := x"0123456789ABCDEF";
    signal dispatched : natural := 0;
    constant C_TX : std_logic_vector(31 downto 0) := x"12345678";
    constant C_RESULT : std_logic_vector(191 downto 0) := x"0123456789ABCDEF112233445566778899AABBCCDDEEFF00";
begin
    clk <= not clk after 5 ns;
    dut : entity work.axis_snbl_command_interface
        port map (CLK_I=>clk,RST_I=>rst,TIME_I=>now_time,
            S_TDATA_I=>sd,S_TKEEP_I=>sk,S_TVALID_I=>sv,S_TLAST_I=>sl,S_TREADY_O=>sr,
            CMD_OPCODE_O=>op,CMD_TXID_O=>tx,CMD_ARGS_O=>args,CMD_VALID_O=>cv,CMD_READY_I=>cr,
            RSP_STATUS_I=>status,RSP_DATA_I=>result,RSP_VALID_I=>rv,RSP_READY_O=>rr,
            M_TDATA_O=>md,M_TVALID_O=>mv,M_TLAST_O=>ml,M_TREADY_I=>mr,
            M_TIME_O=>mt,M_TIME_VALID_O=>tv,BUSY_O=>busy);
    process(clk)
    begin
        if rising_edge(clk) then
            if rst='1' then dispatched<=0;
            elsif cv='1' and cr='1' then dispatched<=dispatched+1; end if;
        end if;
    end process;
    watchdog : process
    begin
        wait for 100 us;
        assert false report "SNBL command watchdog" severity failure;
        wait;
    end process;
    stimulus : process
        procedure step is
        begin wait until rising_edge(clk); wait for 1 ns; end procedure;
        procedure send_frame(constant data : std_logic_vector; constant bad_at : integer := -1) is
            constant f : std_logic_vector(data'length-1 downto 0) := data;
        begin
            for i in 0 to f'length/8-1 loop
                sd<=f(f'left-8*i downto f'left-8*i-7);
                sv<='1';
                if i=bad_at then sk<="0"; else sk<="1"; end if;
                if i=f'length/8-1 then sl<='1'; else sl<='0'; end if;
                loop wait until rising_edge(clk); exit when sr='1'; end loop;
                wait for 1 ns;
                assert cv='0' report "Early dispatch before validation" severity failure;
            end loop;
            sv<='0'; sl<='0'; sk<="1";
        end procedure;
        procedure drain(constant opcode : std_logic_vector(7 downto 0);
                        constant id : std_logic_vector(31 downto 0);
                        constant st : std_logic_vector(7 downto 0);
                        constant payload : std_logic_vector(191 downto 0)) is
            constant f : std_logic_vector(247 downto 0) := x"51" & opcode & id & st & payload;
            variable t : std_logic_vector(63 downto 0);
        begin
            if mv/='1' then wait until mv='1'; end if;
            wait for 1 ns;
            t:=mt;
            assert t=now_time severity failure;
            now_time<=not now_time;
            for i in 0 to 30 loop
                mr<='0';
                for k in 1 to 2 loop
                    step;
                    assert mv='1' and tv='1' and mt=t and sr='0' and cv='0' and
                           md=f(247-8*i downto 240-8*i)
                        report "Response byte/time changed" severity failure;
                    if i=30 then assert ml='1' severity failure;
                    else assert ml='0' severity failure; end if;
                end loop;
                mr<='1';step;mr<='0';
            end loop;
            assert busy='0' and sr='1' and mv='0' severity failure;
        end procedure;
        procedure valid_command(constant f : std_logic_vector;
                                constant opcode : std_logic_vector(7 downto 0);
                                constant expected_args : std_logic_vector(127 downto 0);
                                constant st : std_logic_vector(7 downto 0) := x"00") is
            variable old_count : natural;
        begin
            old_count:=dispatched;
            send_frame(f);step;
            for i in 1 to 4 loop
                assert cv='1' and op=opcode and tx=C_TX and args=expected_args and sr='0'
                    report "Command fields or stall failure" severity failure;
                step;
            end loop;
            cr<='1';step;cr<='0';
            assert dispatched=old_count+1 and rr='1' and cv='0' severity failure;
            for i in 1 to 3 loop step;assert rr='1' and mv='0' severity failure;end loop;
            status<=st;result<=C_RESULT;rv<='1';step;rv<='0';
            result<=(others=>'0');status<=x"FF";
            drain(opcode,C_TX,st,C_RESULT);
        end procedure;
        procedure invalid_command(constant f : std_logic_vector;
                                  constant opcode, st : std_logic_vector(7 downto 0);
                                  constant id : std_logic_vector(31 downto 0) := C_TX;
                                  constant bad_at : integer := -1) is
            variable old_count : natural;
        begin
            old_count:=dispatched;
            send_frame(f,bad_at);step;
            assert cv='0' and mv='1' and rr='0' severity failure;
            drain(opcode,id,st,(191 downto 0=>'0'));
            assert dispatched=old_count report "Invalid command dispatched" severity failure;
        end procedure;
    begin
        step;rst<='0';step;
        valid_command(x"0112345678",x"01",(127 downto 0=>'0'));
        valid_command(x"02123456780A98765432107654321007FFAA",x"02",
                      x"0A98765432107654321007FFAA000000");
        valid_command(x"031234567801",x"03",x"01000000000000000000000000000000");
        valid_command(x"0412345678",x"04",(127 downto 0=>'0'));
        valid_command(x"051234567802",x"05",x"02000000000000000000000000000000",x"10");
        valid_command(x"061234567803FFFFFFFFFFFFFFFF01",x"06",
                      x"03FFFFFFFFFFFFFFFF01000000000000");
        valid_command(x"0712345678",x"07",(127 downto 0=>'0'));
        valid_command(x"0812345678",x"08",(127 downto 0=>'0'));
        assert dispatched=8 severity failure;
        report "Eight valid commands, exact arguments and correlated responses: PASS";
        invalid_command(x"0312345678",x"03",x"01");
        invalid_command(x"041234567800",x"04",x"01");
        invalid_command(x"031234567802",x"03",x"03");
        invalid_command(x"0212345678FA98765432107654321007FFAA",x"02",x"03");
        invalid_command(x"0612345678FF000000000000000001",x"06",x"03");
        invalid_command(x"0912345678",x"09",x"02");
        invalid_command(x"0112345678",x"01",x"01",C_TX,2);
        invalid_command(x"051234567801",x"05",x"01",C_TX,5);
        invalid_command(x"04",x"04",x"01",x"00000000");
        invalid_command(x"04123456780000000000000000000000000000000000",x"04",x"01");
        assert dispatched=8 severity failure;
        report "Malformed, oversized, unknown and reserved-bit commands never dispatched: PASS";
        -- Reset while a valid command is awaiting backend acceptance.
        send_frame(x"0412345678");step;assert cv='1' severity failure;
        rst<='1';step;rst<='0';step;
        assert cv='0' and sr='1' and mv='0' and dispatched=0 severity failure;
        valid_command(x"0812345678",x"08",(127 downto 0=>'0'));
        report "SNBL_COMMAND_INTERFACE_TEST_PASS";
        std.env.stop;wait;
    end process;
end architecture;
