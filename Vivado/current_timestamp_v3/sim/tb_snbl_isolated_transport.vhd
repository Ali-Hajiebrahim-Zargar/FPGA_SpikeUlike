library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_snbl_isolated_transport is end entity;
architecture sim of tb_snbl_isolated_transport is
    signal clk : std_logic := '0';
    signal rst : std_logic := '1';
    signal resetn : std_logic;
    signal time64, sn_time, captured_time : std_logic_vector(63 downto 0);
    signal sd, md, sn_byte, out_byte : std_logic_vector(7 downto 0) := (others=>'0');
    signal sk, mk : std_logic_vector(0 downto 0) := "1";
    signal sv, sl, sr, mv, ml, mr : std_logic := '0';
    signal sn_tv,sn_v,sn_r,sn_l,out_v,out_l : std_logic;
    signal out_r : std_logic := '0';
    signal h_valid, h_last, h_ready : std_logic := '0';
    signal h_data : std_logic_vector(7 downto 0) := (others=>'0');
    signal route : std_logic_vector(3 downto 0);
    signal done, invalid_id, bad, short_p, mismatch : std_logic;
    signal legacy_valid : std_logic_vector(9 downto 0);
    signal packet_sent, overflow : std_logic;
    signal packets, replies : natural := 0;
    constant C_ZERO : std_logic_vector(191 downto 0) := (others=>'0');
    constant C_PIN : std_logic_vector(191 downto 0) :=
        x"0000000000" & x"0A9876543210" & x"76543210" & x"000000" & x"000000000000";
begin
    clk <= not clk after 5 ns;
    resetn <= not rst;
    timer : entity work.global_timestamp_64
        port map (CLK_I=>clk,RST_I=>rst,TIME_O=>time64);
    router : entity work.axis_cmd_packet_router
        port map (ACLK=>clk,ARESETN=>resetn,S_AXIS_TDATA=>sd,S_AXIS_TKEEP=>sk,
            S_AXIS_TVALID=>sv,S_AXIS_TREADY=>sr,S_AXIS_TLAST=>sl,
            M_SPIKE_TDATA=>open, M_SPIKE_TKEEP=>open, M_SPIKE_TVALID=>legacy_valid(0), M_SPIKE_TREADY=>'1', M_SPIKE_TLAST=>open,
            M_DAC1_TDATA=>open, M_DAC1_TKEEP=>open, M_DAC1_TVALID=>legacy_valid(1), M_DAC1_TREADY=>'1', M_DAC1_TLAST=>open,
            M_DAC2_TDATA=>open, M_DAC2_TKEEP=>open, M_DAC2_TVALID=>legacy_valid(2), M_DAC2_TREADY=>'1', M_DAC2_TLAST=>open,
            M_DAC3_TDATA=>open, M_DAC3_TKEEP=>open, M_DAC3_TVALID=>legacy_valid(3), M_DAC3_TREADY=>'1', M_DAC3_TLAST=>open,
            M_DAC4_TDATA=>open, M_DAC4_TKEEP=>open, M_DAC4_TVALID=>legacy_valid(4), M_DAC4_TREADY=>'1', M_DAC4_TLAST=>open,
            M_ADC1_TDATA=>open, M_ADC1_TKEEP=>open, M_ADC1_TVALID=>legacy_valid(5), M_ADC1_TREADY=>'1', M_ADC1_TLAST=>open,
            M_ADC2_TDATA=>open, M_ADC2_TKEEP=>open, M_ADC2_TVALID=>legacy_valid(6), M_ADC2_TREADY=>'1', M_ADC2_TLAST=>open,
            M_ADC3_TDATA=>open, M_ADC3_TKEEP=>open, M_ADC3_TVALID=>legacy_valid(7), M_ADC3_TREADY=>'1', M_ADC3_TLAST=>open,
            M_ADC4_TDATA=>open, M_ADC4_TKEEP=>open, M_ADC4_TVALID=>legacy_valid(8), M_ADC4_TREADY=>'1', M_ADC4_TLAST=>open,
            M_HPU_TDATA=>open, M_HPU_TKEEP=>open, M_HPU_TVALID=>legacy_valid(9), M_HPU_TREADY=>'1', M_HPU_TLAST=>open,
            M_SNBL_TDATA=>md,M_SNBL_TKEEP=>mk,M_SNBL_TVALID=>mv,
            M_SNBL_TREADY=>mr,M_SNBL_TLAST=>ml,
            CURRENT_ROUTE=>route,PACKET_DONE=>done,INVALID_ID=>invalid_id,
            BAD_VERSION=>bad,SHORT_PACKET=>short_p,LENGTH_MISMATCH=>mismatch);
    isolated : entity work.snbl_bd_isolated
        port map (CLK_I=>clk,RST_I=>rst,TIME_I=>time64,
            S_TDATA_I=>md,S_TKEEP_I=>mk,S_TVALID_I=>mv,S_TLAST_I=>ml,S_TREADY_O=>mr,
            M_TDATA_O=>sn_byte,M_TVALID_O=>sn_v,M_TLAST_O=>sn_l,M_TREADY_I=>sn_r,
            M_TIME_O=>sn_time,M_TIME_VALID_O=>sn_tv);
    manager : entity work.axis_telemetry_data_manager
        port map (CLK_I=>clk,RST_I=>rst,TIME_I=>time64,
                  S_DAC1_TDATA_I=>x"A5",S_DAC1_TVALID_I=>'0',S_DAC1_TREADY_O=>open,S_DAC1_TLAST_I=>'1',
                  S_DAC1_TIME_I=>x"1122334455667788",S_DAC1_TIME_VALID_I=>'1',
                  S_DAC2_TDATA_I=>x"00",S_DAC2_TVALID_I=>'0',S_DAC2_TREADY_O=>open,S_DAC2_TLAST_I=>'0',
                  S_DAC3_TDATA_I=>x"00",S_DAC3_TVALID_I=>'0',S_DAC3_TREADY_O=>open,S_DAC3_TLAST_I=>'0',
                  S_DAC4_TDATA_I=>x"00",S_DAC4_TVALID_I=>'0',S_DAC4_TREADY_O=>open,S_DAC4_TLAST_I=>'0',
                  S_ADC1_TDATA_I=>x"B6",S_ADC1_TVALID_I=>'0',S_ADC1_TREADY_O=>open,S_ADC1_TLAST_I=>'1',
                  S_ADC1_TIME_I=>x"8877665544332211",S_ADC1_TIME_VALID_I=>'1',
                  S_ADC2_TDATA_I=>x"00",S_ADC2_TVALID_I=>'0',S_ADC2_TREADY_O=>open,S_ADC2_TLAST_I=>'0',
                  S_ADC3_TDATA_I=>x"00",S_ADC3_TVALID_I=>'0',S_ADC3_TREADY_O=>open,S_ADC3_TLAST_I=>'0',
                  S_ADC4_TDATA_I=>x"00",S_ADC4_TVALID_I=>'0',S_ADC4_TREADY_O=>open,S_ADC4_TLAST_I=>'0',
                  S_HPU_TDATA_I=>h_data,S_HPU_TVALID_I=>h_valid,S_HPU_TREADY_O=>h_ready,S_HPU_TLAST_I=>h_last,
                  S_HPU_TIME_I=>x"FEDCBA9876543210",S_HPU_TIME_VALID_I=>'1',
                  S_SNBL_TDATA_I=>sn_byte,S_SNBL_TVALID_I=>sn_v,S_SNBL_TREADY_O=>sn_r,S_SNBL_TLAST_I=>sn_l,
                  S_SNBL_TIME_I=>sn_time,S_SNBL_TIME_VALID_I=>sn_tv,
                  M_AXIS_TDATA_O=>out_byte,M_AXIS_TVALID_O=>out_v,M_AXIS_TREADY_I=>out_r,
                  M_AXIS_TLAST_O=>out_l,ACTIVE_SOURCE_O=>open,PACKET_SENT_O=>packet_sent,OVERFLOW_O=>overflow);
    monitor : process(clk)
        variable first : boolean := true;
        variable stamp : std_logic_vector(63 downto 0);
        variable byte_index : natural := 0;
    begin
        if rising_edge(clk) then
            if rst='1' then
                first:=true;byte_index:=0;packets<=0;replies<=0;captured_time<=(others=>'0');
            else
                assert legacy_valid="0000000000" report "SNBL command leaked to legacy endpoint" severity failure;
                assert overflow='0' severity failure;
                if packet_sent='1' then packets<=packets+1;end if;
                if sn_v='1' and sn_r='1' then
                    assert sn_tv='1' severity failure;
                    if first then
                        assert sn_byte=x"51" report "Unexpected event or reply type in isolated mode" severity failure;
                        stamp:=sn_time;captured_time<=sn_time;first:=false;
                    end if;
                    assert sn_time=stamp severity failure;
                    if sn_l='1' then
                        assert byte_index=30 severity failure;
                        replies<=replies+1;byte_index:=0;first:=true;
                    else
                        assert byte_index<30 severity failure;
                        byte_index:=byte_index+1;
                    end if;
                end if;
            end if;
        end if;
    end process;
    watchdog : process
    begin
        wait for 100 us;assert false report "Isolated transport watchdog" severity failure;wait;
    end process;
    stimulus : process
        procedure step is
        begin wait until rising_edge(clk);wait for 1 ns;end procedure;
        procedure push(constant b : std_logic_vector(7 downto 0);constant last : std_logic := '0') is
        begin
            sd<=b;sl<=last;sv<='1';
            loop wait until rising_edge(clk);exit when sr='1';end loop;
            wait for 1 ns;sv<='0';sl<='0';
        end procedure;
        procedure command(constant payload : std_logic_vector;constant declared_len : natural) is
            constant f : std_logic_vector(payload'length-1 downto 0):=payload;
        begin
            push(x"01");push(x"21");push(x"0A");push(std_logic_vector(to_unsigned(declared_len-1,8)));
            for i in 0 to f'length/8-1 loop
                if i=f'length/8-1 then push(f(f'left-8*i downto f'left-8*i-7),'1');
                else push(f(f'left-8*i downto f'left-8*i-7));end if;
            end loop;
        end procedure;
        procedure hpu_byte(constant b : std_logic_vector(7 downto 0);constant last : std_logic) is
        begin
            h_data<=b;h_last<=last;h_valid<='1';
            loop wait until rising_edge(clk);exit when h_ready='1';end loop;
            wait for 1 ns;h_valid<='0';
        end procedure;
        procedure expect_frame(constant frame : std_logic_vector) is
            constant f : std_logic_vector(frame'length-1 downto 0):=frame;
            variable b : std_logic_vector(7 downto 0);
            variable last : std_logic;
        begin
            for i in 0 to f'length/8-1 loop
                b:=f(f'left-8*i downto f'left-8*i-7);
                if i=f'length/8-1 then last:='1';else last:='0';end if;
                out_r<='0';
                if out_v/='1' then wait until out_v='1';end if;
                wait for 1 ns;
                for k in 1 to 3 loop
                    assert out_v='1' and out_byte=b and out_l=last
                        report "Isolated transport V4 byte mismatch at " & integer'image(i) severity failure;
                    step;
                end loop;
                out_r<='1';wait until rising_edge(clk);
                assert out_v='1' and out_byte=b and out_l=last severity failure;
                wait for 1 ns;out_r<='0';
            end loop;
        end procedure;
        procedure expect_reply(constant seq,op,status : std_logic_vector(7 downto 0);
                               constant id : std_logic_vector(31 downto 0);
                               constant data : std_logic_vector(191 downto 0);
                               constant reply_count : natural;
                               constant earliest : std_logic_vector(63 downto 0)) is
        begin
            if replies<reply_count then wait until replies=reply_count;end if;
            wait for 1 ns;
            assert unsigned(captured_time)>=unsigned(earliest) and unsigned(captured_time)<unsigned(time64)
                report "Reply timestamp outside command window" severity failure;
            expect_frame(x"04" & seq & captured_time & x"0A1E51" & op & id & status & data);
        end procedure;
        variable started : std_logic_vector(63 downto 0);
    begin
        wait for 40 ns;rst<='0';step;
        -- HPU is already selected, but DMA is stalled. A SNBL reply queues behind it.
        hpu_byte(x"40",'0');hpu_byte(x"00",'0');hpu_byte(x"00",'0');
        hpu_byte(x"0B",'0');hpu_byte(x"51",'1');
        if out_v/='1' then wait until out_v='1';end if;
        wait for 1 ns;
        started:=time64;command(x"0800000001",5);
        if replies<1 then wait until replies=1;end if;
        wait for 1 ns;
        assert out_v='1' and out_byte=x"04" and packets=0 severity failure;
        expect_frame(x"0400FEDCBA987654321009044000000B51");
        expect_reply(x"01",x"08",x"00",x"00000001",C_ZERO,1,started);
        -- A physically isolated core must reject both arm modes, and preserve pin status.
        started:=time64;command(x"030000000200",6);
        expect_reply(x"02",x"03",x"10",x"00000002",C_PIN,2,started);
        started:=time64;command(x"030000000301",6);
        expect_reply(x"03",x"03",x"10",x"00000003",C_PIN,3,started);
        started:=time64;command(x"0100000004",5);
        expect_reply(x"04",x"01",x"00",x"00000004",C_PIN,4,started);
        -- Router marks a prematurely terminated packet invalid; endpoint must reject it.
        started:=time64;command(x"0800000005",6);
        expect_reply(x"05",x"08",x"01",x"00000005",C_ZERO,5,started);
        started:=time64;command(x"0800000006",5);
        expect_reply(x"06",x"08",x"00",x"00000006",C_ZERO,6,started);
        for i in 1 to 20 loop step;end loop;
        assert replies=6 and packets=7 and out_v='0' and overflow='0' severity failure;
        report "Isolated commands, ARM rejection, malformed recovery, HPU coexistence and exact V4 frames: PASS";
        report "SNBL_ISOLATED_TRANSPORT_TEST_PASS";
        std.env.stop;wait;
    end process;
end architecture;
