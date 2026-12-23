library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_snbl_core is end entity;
architecture sim of tb_snbl_core is
    signal clk : std_logic := '0';
    signal rst : std_logic := '1';
    signal permit, quiet, trust : std_logic := '0';
    signal time64, mt : std_logic_vector(63 downto 0);
    signal pins : std_logic_vector(10 downto 0) := (others=>'0');
    signal pads, oe, sd, md : std_logic_vector(7 downto 0);
    signal sv, sl, sr, mv, ml, mr, tv : std_logic := '0';
    signal armed, manual, trusted, fault, stopped : std_logic;
    signal level : std_logic_vector(15 downto 0);
    signal sk : std_logic_vector(0 downto 0) := "1";
begin
    clk<=not clk after 5 ns;
    timer : entity work.global_timestamp_64
        port map (CLK_I=>clk,RST_I=>rst,TIME_O=>time64);
    dut : entity work.snbl_core
        generic map (G_FIFO_DEPTH=>4)
        port map (CLK_I=>clk,RST_I=>rst,TIME_I=>time64,
            PERMIT_I=>permit,QUIESCENT_I=>quiet,CONFIG_TRUST_I=>trust,
            PAD_IN_I=>pins,PAD_OUT_O=>pads,PAD_OE_O=>oe,
            S_TDATA_I=>sd,S_TKEEP_I=>sk,S_TVALID_I=>sv,S_TLAST_I=>sl,S_TREADY_O=>sr,
            M_TDATA_O=>md,M_TVALID_O=>mv,M_TLAST_O=>ml,M_TREADY_I=>mr,
            M_TIME_O=>mt,M_TIME_VALID_O=>tv,ARMED_O=>armed,MANUAL_O=>manual,
            MAP_TRUSTED_O=>trusted,RX_FAULT_O=>fault,RX_SESSION_STOPPED_O=>stopped,
            FIFO_LEVEL_O=>level);
    watchdog : process
    begin
        wait for 200 us;
        assert false report "SNBL core watchdog" severity failure;wait;
    end process;
    stimulus : process
        variable t : std_logic_vector(63 downto 0);
        variable r : std_logic_vector(247 downto 0);
        variable e : std_logic_vector(135 downto 0);
        procedure step is
        begin wait until rising_edge(clk);wait for 1 ns;end procedure;
        procedure send_cmd(constant data : std_logic_vector) is
            constant f : std_logic_vector(data'length-1 downto 0) := data;
        begin
            for i in 0 to f'length/8-1 loop
                sd<=f(f'left-8*i downto f'left-8*i-7);sv<='1';
                if i=f'length/8-1 then sl<='1';else sl<='0';end if;
                loop wait until rising_edge(clk);exit when sr='1';end loop;
                wait for 1 ns;
            end loop;
            sv<='0';sl<='0';
        end procedure;
        procedure read_frame(variable f : out std_logic_vector;
                             variable stamp : out std_logic_vector(63 downto 0)) is
            variable v : std_logic_vector(f'length-1 downto 0);
            variable b : std_logic_vector(7 downto 0);
            variable l : std_logic;
        begin
            if mv/='1' then wait until mv='1';end if;
            wait for 1 ns;stamp:=mt;
            for i in 0 to v'length/8-1 loop
                if mv/='1' then wait until mv='1';end if;
                wait for 1 ns;b:=md;l:=ml;mr<='0';
                for k in 1 to 3 loop
                    step;assert mv='1' and md=b and ml=l and mt=stamp and tv='1'
                        report "Core output changed during stall" severity failure;
                end loop;
                if i=v'length/8-1 then assert l='1' severity failure;
                else assert l='0' severity failure;end if;
                v(v'left-i*8 downto v'left-i*8-7):=b;
                mr<='1';step;mr<='0';
            end loop;
            f:=v;
        end procedure;
        procedure check_reply(constant op, st : std_logic_vector(7 downto 0);
                              constant id : std_logic_vector(31 downto 0);
                              variable f : out std_logic_vector(247 downto 0)) is
            variable stamp : std_logic_vector(63 downto 0);
        begin
            read_frame(f,stamp);
            assert f(247 downto 192)=x"51" & op & id & st
                report "Core response correlation/status mismatch" severity failure;
        end procedure;
        procedure token(constant rail : std_logic_vector(3 downto 0);
                        variable stamp : out std_logic_vector(63 downto 0)) is
        begin
            if pads(7)/='1' then wait until pads(7)='1';end if;
            wait for 3 ns;pins(3 downto 0)<=rail;
            wait until pads(7)='0';wait for 1 ns;
            stamp:=std_logic_vector(unsigned(time64)-1);
            wait for 17 ns;pins(3 downto 0)<="0000";
        end procedure;
        variable start_stamp, end_stamp, header_stamp : std_logic_vector(63 downto 0);
    begin
        step;rst<='0';step;
        assert oe=x"00" and armed='0' and trusted='0' severity failure;
        send_cmd(x"030000000100");check_reply(x"03",x"10",x"00000001",r);
        permit<='1';quiet<='1';trust<='1';step;
        send_cmd(x"060000000203FFFFFFFFFFFFFFFF00");
        check_reply(x"06",x"00",x"00000002",r);
        assert trusted='1' and r(191 downto 144)=x"014200000001" severity failure;
        send_cmd(x"030000000300");check_reply(x"03",x"00",x"00000003",r);
        assert armed='1' and manual='0' and oe=x"FF" severity failure;
        quiet<='0';
        -- Address 2 = rail 0, Flood terminator; physical taxel 65.
        token("0001",start_stamp);token("1000",end_stamp);
        if mv/='1' then wait until mv='1';end if;
        -- Event frame is stalled before issuing status read.
        assert md=x"50" and mt=start_stamp severity failure;
        send_cmd(x"0800000004");
        for i in 1 to 10 loop step;assert mv='1' and md=x"50" severity failure;end loop;
        read_frame(e,header_stamp);
        assert header_stamp=start_stamp and
            e=x"508201410000000001" & end_stamp
            report "Integrated classified event mismatch" severity failure;
        check_reply(x"08",x"00",x"00000004",r);
        report "Command to backend, ASIC rail to mapped event, noninterleaved response: PASS";
        -- Stop, enter manual mode, write and leave; previous map is not trusted.
        quiet<='1';
        send_cmd(x"0400000005");check_reply(x"04",x"00",x"00000005",r);
        assert oe=x"00" and stopped='1' severity failure;
        send_cmd(x"030000000601");check_reply(x"03",x"00",x"00000006",r);
        assert manual='1' and trusted='0' severity failure;
        send_cmd(x"050000000702");check_reply(x"05",x"00",x"00000007",r);
        assert pads=x"02" severity failure;
        send_cmd(x"0400000008");check_reply(x"04",x"00",x"00000008",r);
        send_cmd(x"030000000900");check_reply(x"03",x"00",x"00000009",r);
        quiet<='0';
        token("0100",t);
        read_frame(e,header_stamp);
        assert header_stamp=t and e=x"500100000000000000" & t
            report "Untrusted event incorrectly classified" severity failure;
        permit<='0';step;
        assert oe=x"00" and armed='0' and trusted='0' severity failure;
        report "Manual invalidation, raw event preservation and permission stop: PASS";
        report "SNBL_CORE_TEST_PASS";
        std.env.stop;wait;
    end process;
end architecture;
