library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_phase2_dac_board is end entity;
architecture sim of tb_phase2_dac_board is
    type bytes_t is array(natural range <>) of std_logic_vector(7 downto 0);
    signal clk : std_logic := '0';
    signal rst : std_logic := '1';
    signal ticks : unsigned(63 downto 0) := (others=>'0');
    signal cmd_data, rsp_data : std_logic_vector(7 downto 0) := (others=>'0');
    signal cmd_valid,cmd_ready,cmd_last,rsp_valid,rsp_last,rsp_time_valid : std_logic := '0';
    signal rsp_time : std_logic_vector(63 downto 0);
    signal sync_n,sclk,din,ldac_n : std_logic;
    signal phase : natural range 0 to 3 := 0;
    signal long_count,loop_count,bram_count,zero_count : natural := 0;
    signal last_tick : unsigned(63 downto 0) := (others=>'0');
    signal axi_count : natural := 0;
    signal M_AXI_ARID : std_logic_vector(0 downto 0);
    signal M_AXI_ARADDR : std_logic_vector(31 downto 0);
    signal M_AXI_ARLEN : std_logic_vector(7 downto 0);
    signal M_AXI_ARSIZE : std_logic_vector(2 downto 0);
    signal M_AXI_ARBURST : std_logic_vector(1 downto 0);
    signal M_AXI_ARLOCK : std_logic;
    signal M_AXI_ARCACHE : std_logic_vector(3 downto 0);
    signal M_AXI_ARPROT : std_logic_vector(2 downto 0);
    signal M_AXI_ARQOS : std_logic_vector(3 downto 0);
    signal M_AXI_ARVALID : std_logic;
    signal M_AXI_ARREADY : std_logic := '0';
    signal M_AXI_RID : std_logic_vector(0 downto 0) := (others=>'0');
    signal M_AXI_RDATA : std_logic_vector(127 downto 0) := (others=>'0');
    signal M_AXI_RRESP : std_logic_vector(1 downto 0) := (others=>'0');
    signal M_AXI_RLAST : std_logic := '0';
    signal M_AXI_RVALID : std_logic := '0';
    signal M_AXI_RREADY : std_logic;

    signal read_active : std_logic := '0';
    signal read_addr : unsigned(31 downto 0) := (others=>'0');
    signal beats_left : natural range 0 to 16 := 0;
    signal rdata_s : std_logic_vector(127 downto 0);
    function word_at(a : unsigned(31 downto 0)) return std_logic_vector is
        variable n : natural;
    begin
        if a >= x"40000FC0" and a < x"400011C2" then
            n:=to_integer(a-unsigned'(x"40000FC0"))/2;
            return std_logic_vector(to_unsigned(16#1000#+n,16));
        elsif a>=x"40002000" and a<x"40002006" then
            n:=to_integer(a-unsigned'(x"40002000"))/2;
            return std_logic_vector(to_unsigned(16#2000#+n,16));
        else return x"0000"; end if;
    end;
begin
    clk <= not clk after 5 ns;
    process(clk) begin
        if rising_edge(clk) then
            if rst='1' then ticks<=(others=>'0');else ticks<=ticks+1;end if;
        end if;
    end process;
    dut : entity work.phase2_dac_board port map (
        CLK_I=>clk,
        RST_I=>rst,
        GLOBAL_TIME_I=>std_logic_vector(ticks),
        M_AXI_ARID=>M_AXI_ARID,
        M_AXI_ARADDR=>M_AXI_ARADDR,
        M_AXI_ARLEN=>M_AXI_ARLEN,
        M_AXI_ARSIZE=>M_AXI_ARSIZE,
        M_AXI_ARBURST=>M_AXI_ARBURST,
        M_AXI_ARLOCK=>M_AXI_ARLOCK,
        M_AXI_ARCACHE=>M_AXI_ARCACHE,
        M_AXI_ARPROT=>M_AXI_ARPROT,
        M_AXI_ARQOS=>M_AXI_ARQOS,
        M_AXI_ARVALID=>M_AXI_ARVALID,
        M_AXI_ARREADY=>M_AXI_ARREADY,
        M_AXI_RID=>M_AXI_RID,
        M_AXI_RDATA=>M_AXI_RDATA,
        M_AXI_RRESP=>M_AXI_RRESP,
        M_AXI_RLAST=>M_AXI_RLAST,
        M_AXI_RVALID=>M_AXI_RVALID,
        M_AXI_RREADY=>M_AXI_RREADY,
        S_DAC1_TDATA=>cmd_data,
        S_DAC1_TKEEP=>"1",
        S_DAC1_TVALID=>cmd_valid,
        S_DAC1_TREADY=>cmd_ready,
        S_DAC1_TLAST=>cmd_last,
        M_DAC1_TDATA=>rsp_data,
        M_DAC1_TVALID=>rsp_valid,
        M_DAC1_TREADY=>'1',
        M_DAC1_TLAST=>rsp_last,
        M_DAC1_TIME=>rsp_time,
        M_DAC1_TIME_VALID=>rsp_time_valid,
        DAC1_SYNC_N_O=>sync_n,
        DAC1_SCLK_O=>sclk,
        DAC1_DIN_O=>din,
        DAC1_LDAC_N_O=>ldac_n,
        DAC1_CLR_N_O=>open,
        DAC1_ACTIVE_O=>open,
        S_DAC2_TDATA=>(others=>'0'),
        S_DAC2_TKEEP=>(others=>'0'),
        S_DAC2_TVALID=>'0',
        S_DAC2_TREADY=>open,
        S_DAC2_TLAST=>'0',
        M_DAC2_TDATA=>open,
        M_DAC2_TVALID=>open,
        M_DAC2_TREADY=>'1',
        M_DAC2_TLAST=>open,
        M_DAC2_TIME=>open,
        M_DAC2_TIME_VALID=>open,
        DAC2_SYNC_N_O=>open,
        DAC2_SCLK_O=>open,
        DAC2_DIN_O=>open,
        DAC2_LDAC_N_O=>open,
        DAC2_CLR_N_O=>open,
        DAC2_ACTIVE_O=>open,
        S_DAC3_TDATA=>(others=>'0'),
        S_DAC3_TKEEP=>(others=>'0'),
        S_DAC3_TVALID=>'0',
        S_DAC3_TREADY=>open,
        S_DAC3_TLAST=>'0',
        M_DAC3_TDATA=>open,
        M_DAC3_TVALID=>open,
        M_DAC3_TREADY=>'1',
        M_DAC3_TLAST=>open,
        M_DAC3_TIME=>open,
        M_DAC3_TIME_VALID=>open,
        DAC3_SYNC_N_O=>open,
        DAC3_SCLK_O=>open,
        DAC3_DIN_O=>open,
        DAC3_LDAC_N_O=>open,
        DAC3_CLR_N_O=>open,
        DAC3_ACTIVE_O=>open,
        S_DAC4_TDATA=>(others=>'0'),
        S_DAC4_TKEEP=>(others=>'0'),
        S_DAC4_TVALID=>'0',
        S_DAC4_TREADY=>open,
        S_DAC4_TLAST=>'0',
        M_DAC4_TDATA=>open,
        M_DAC4_TVALID=>open,
        M_DAC4_TREADY=>'1',
        M_DAC4_TLAST=>open,
        M_DAC4_TIME=>open,
        M_DAC4_TIME_VALID=>open,
        DAC4_SYNC_N_O=>open,
        DAC4_SCLK_O=>open,
        DAC4_DIN_O=>open,
        DAC4_LDAC_N_O=>open,
        DAC4_CLR_N_O=>open,
        DAC4_ACTIVE_O=>open
    );

    M_AXI_ARREADY <= not read_active;
    M_AXI_RVALID <= read_active;
    M_AXI_RLAST <= '1' when read_active='1' and beats_left=1 else '0';
    M_AXI_RID <= "0"; M_AXI_RRESP <= "00";
    M_AXI_RDATA <= rdata_s;
    words : for j in 0 to 7 generate
        rdata_s(16*j+15 downto 16*j)<=word_at(read_addr+to_unsigned(2*j,32));
    end generate;
    memory : process(clk)
        variable len : natural;
    begin
        if rising_edge(clk) then
            if rst='1' then read_active<='0';beats_left<=0;axi_count<=0;
            elsif M_AXI_ARVALID='1' and read_active='0' then
                len:=to_integer(unsigned(M_AXI_ARLEN))+1;
                assert len<=16 and M_AXI_ARSIZE="100" and M_AXI_ARBURST="01" severity failure;
                assert to_integer(unsigned(M_AXI_ARADDR(11 downto 0)))+16*len<=4096
                    report "AXI burst crosses 4KiB" severity failure;
                read_addr<=unsigned(M_AXI_ARADDR);beats_left<=len;
                read_active<='1';axi_count<=axi_count+1;
            elsif read_active='1' and M_AXI_RREADY='1' then
                if beats_left=1 then read_active<='0';beats_left<=0;
                else beats_left<=beats_left-1;read_addr<=read_addr+16;end if;
            end if;
        end if;
    end process;

    -- Decode the physical SPI wire, independently of internal sample counters.
    monitor : process(clk)
        variable prev_sclk,prev_sync,prev_ldac : std_logic := '1';
        variable frame : std_logic_vector(31 downto 0):=(others=>'0');
        variable bits : natural range 0 to 32:=0;
        variable pending : boolean:=false;
        variable code : natural:=0;
    begin
        if rising_edge(clk) then
            if rst='1' then
                prev_sclk:='1';prev_sync:='1';prev_ldac:='1';
                bits:=0;pending:=false;long_count<=0;loop_count<=0;bram_count<=0;zero_count<=0;
            else
                if prev_sync='1' and sync_n='0' then bits:=0;frame:=(others=>'0');end if;
                if prev_sclk='1' and sclk='0' and (sync_n='0' or prev_sync='0') then
                    assert bits<32 severity failure;
                    frame:=frame(30 downto 0)&din;bits:=bits+1;
                end if;
                if prev_sync='0' and sync_n='1' then
                    assert bits=32 report "SPI bit count mismatch" severity failure;
                    if frame(27 downto 24)="0000" then
                        assert frame(23 downto 20)="0000" report "Wrong DAC channel" severity failure;
                        code:=to_integer(unsigned(frame(19 downto 4)));pending:=true;
                    end if;
                end if;
                if prev_ldac='1' and ldac_n='0' then
                    assert pending report "LDAC without SPI data" severity failure;
                    if code=0 then zero_count<=zero_count+1;
                    elsif phase=1 then
                        assert code=16#1000#+long_count report "Long waveform order mismatch" severity failure;
                        long_count<=long_count+1;last_tick<=ticks-1;
                    elsif phase=2 then
                        assert code=16#2000#+(loop_count mod 3) report "Loop waveform order mismatch" severity failure;
                        loop_count<=loop_count+1;last_tick<=ticks-1;
                    elsif phase=3 then
                        assert code=16#3000#+(bram_count mod 2) report "BRAM waveform order mismatch" severity failure;
                        bram_count<=bram_count+1;last_tick<=ticks-1;
                    else assert false report "Unexpected sample during init" severity failure;end if;
                    pending:=false;
                end if;
                prev_sclk:=sclk;prev_sync:=sync_n;prev_ldac:=ldac_n;
            end if;
        end if;
    end process;

    stimulus : process
        variable response : bytes_t(0 to 19);
        variable before_count : natural;
        procedure step is begin wait until rising_edge(clk);wait for 1 ns;end;
        procedure command(p : bytes_t; expected : std_logic_vector(7 downto 0)) is
        begin
            for i in p'range loop
                cmd_data<=p(i);cmd_valid<='1';
                if i=p'high then cmd_last<='1';else cmd_last<='0';end if;
                loop wait until rising_edge(clk);exit when cmd_ready='1';end loop;
                wait for 1 ns;
            end loop;
            cmd_valid<='0';cmd_last<='0';
            for i in response'range loop
                loop wait until rising_edge(clk);exit when rsp_valid='1';end loop;
                response(i):=rsp_data;
                if i=19 then assert rsp_last='1' severity failure;else assert rsp_last='0' severity failure;end if;
                wait for 1 ns;
            end loop;
            assert response(0)=(p(0) or x"80") and response(2)=expected
                report "Unexpected command response: "&to_hstring(response(0))&" status "&to_hstring(response(2))
                severity failure;
        end;
    begin
        step;step;rst<='0';
        wait for 120 us;step;
        command((x"20",x"00",x"01"),x"01");
        report "BOARD_MALFORMED_LOAD_REJECTED_PASS";
        phase<=1;
        -- 257 samples at 0x40000FC0; first burst must stop at 4KiB.
        command((x"20",x"00",x"02",x"00",x"00",x"00",x"03",x"E8",
                 x"40",x"00",x"0F",x"C0",x"00",x"00",x"01",x"01"),x"00");
        command((x"21",x"01",x"03"),x"00");
        while long_count<257 loop step;end loop;
        wait for 30 us;step;
        assert long_count=257 report "Extra single-shot samples" severity failure;
        command((x"22",x"00",x"04"),x"00");
        assert response(4)(4)='1' and response(4)(7)='1' and
            (response(12)&response(13)&response(14)&response(15))=x"00000101"
            report "Long progress mismatch" severity failure;
        assert rsp_time_valid='1' and unsigned(rsp_time)=last_tick
            report "LDAC global timestamp mismatch" severity failure;
        report "BOARD_257_SAMPLE_SINGLE_SHOT_PASS";
        command((x"23",x"01",x"05"),x"00");
        phase<=2;
        command((x"20",x"00",x"06",x"01",x"00",x"00",x"03",x"E8",
                 x"40",x"00",x"20",x"00",x"00",x"00",x"00",x"03"),x"00");
        command((x"21",x"01",x"07"),x"00");
        while loop_count<10 loop step;end loop;
        command((x"23",x"01",x"08"),x"00");
        before_count:=loop_count;wait for 40 us;step;
        assert loop_count=before_count and loop_count>=10 report "Loop did not stop safely" severity failure;
        report "BOARD_CONTINUOUS_LOOP_AND_STOP_PASS";
        phase<=3;
        command((x"00",x"01",x"00",x"00",x"03",x"E8",x"30",x"00",x"30",x"01"),x"00");
        while bram_count<4 loop step;end loop;
        command((0=>x"08"),x"00");
        before_count:=bram_count;wait for 40 us;step;
        assert bram_count=before_count and bram_count>=4 severity failure;
        assert axi_count>3 report "Expected multiple DDR bursts" severity failure;
        report "BOARD_LEGACY_BRAM_AND_INIT_PASS";
        report "PHASE2_BOARD_TEST_PASS";std.env.stop;wait;
    end process;
    watchdog : process begin wait for 20 ms;assert false report "BOARD_TEST_TIMEOUT" severity failure;wait;end process;
end architecture;
