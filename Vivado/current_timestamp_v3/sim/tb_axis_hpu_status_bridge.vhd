library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_axis_hpu_status_bridge is end entity;
architecture test of tb_axis_hpu_status_bridge is
    type bytes_t is array(natural range <>) of std_logic_vector(7 downto 0);
    signal clk : std_logic := '0';
    signal resetn : std_logic := '0';
    signal s_data,m_data : std_logic_vector(7 downto 0) := (others=>'0');
    signal s_valid,s_ready,s_last,m_valid,m_ready,m_last : std_logic := '0';
    signal m_keep : std_logic_vector(0 downto 0);
    signal debug_bits : std_logic_vector(18 downto 0) := std_logic_vector(to_unsigned(16#51234#,19));
    signal araddr,awaddr : std_logic_vector(7 downto 0);
    signal arvalid,awvalid,wvalid,rready,rvalid : std_logic := '0';
    signal native_reads : natural := 0;
    signal native_writes : natural := 0;
    signal finished : boolean := false;
begin
    clk <= not clk after 5 ns;
    dut: entity work.AXIS_HPU_CONTROL_BRIDGE
        port map (
            ACLK=>clk, ARESETN=>resetn,
            DBG_DIG_BUF_I=>debug_bits,
            DAC1_ACTIVE_I=>x"01", DAC2_ACTIVE_I=>x"82",
            DAC3_ACTIVE_I=>x"55", DAC4_ACTIVE_I=>x"A0",
            PROGRAM_STATUS_I=>x"00C503E6", PROGRAM_COUNT_I=>x"00000007",
            S_AXIS_TDATA=>s_data,S_AXIS_TKEEP=>"1",S_AXIS_TVALID=>s_valid,
            S_AXIS_TREADY=>s_ready,S_AXIS_TLAST=>s_last,
            M_AXIS_TDATA=>m_data,M_AXIS_TKEEP=>m_keep,M_AXIS_TVALID=>m_valid,
            M_AXIS_TREADY=>m_ready,M_AXIS_TLAST=>m_last,
            M_AXI_AWADDR=>awaddr,M_AXI_AWPROT=>open,M_AXI_AWVALID=>awvalid,M_AXI_AWREADY=>'1',
            M_AXI_WDATA=>open,M_AXI_WSTRB=>open,M_AXI_WVALID=>wvalid,M_AXI_WREADY=>'1',
            M_AXI_BRESP=>"00",M_AXI_BVALID=>'1',M_AXI_BREADY=>open,
            M_AXI_ARADDR=>araddr,M_AXI_ARPROT=>open,M_AXI_ARVALID=>arvalid,M_AXI_ARREADY=>'1',
            M_AXI_RDATA=>x"140A0203",M_AXI_RRESP=>"00",M_AXI_RVALID=>rvalid,M_AXI_RREADY=>rready,
            BUSY=>open,COMMAND_DONE=>open,PROTOCOL_ERROR=>open
        );

    native_model: process(clk)
    begin
        if rising_edge(clk) then
            if arvalid='1' then
                assert araddr=x"48" report "Local register escaped to native HPU" severity failure;
                native_reads <= native_reads+1;
                rvalid<='1';
            elsif rready='1' then
                rvalid<='0';
            end if;
            if awvalid='1' then
                assert awaddr=x"48" report "Local write escaped to native HPU" severity failure;
                native_writes <= native_writes+1;
            end if;
        end if;
    end process;

    stimulus: process
        procedure send(constant cmd : bytes_t) is
        begin
            for i in cmd'range loop
                wait until falling_edge(clk);
                s_data<=cmd(i); s_valid<='1';
                if i=cmd'high then s_last<='1'; else s_last<='0'; end if;
                loop
                    wait until rising_edge(clk);
                    exit when s_ready='1';
                end loop;
            end loop;
            wait until falling_edge(clk);
            s_valid<='0'; s_last<='0';
        end procedure;
        procedure expect(constant reply : bytes_t) is
        begin
            -- Hold backpressure for three clocks; the first byte must stay valid.
            for j in 1 to 3 loop
                wait until rising_edge(clk);
                if m_valid='1' then
                    assert m_data=reply(reply'low) and m_last='0' severity failure;
                end if;
            end loop;
            for i in reply'range loop
                wait until falling_edge(clk);
                m_ready<='1';
                loop
                    wait until rising_edge(clk);
                    exit when m_valid='1';
                end loop;
                assert m_data=reply(i) and m_keep="1"
                    report "Unexpected response byte " & integer'image(i) severity failure;
                if i=reply'high then
                    assert m_last='1' severity failure;
                else
                    assert m_last='0' severity failure;
                end if;
            end loop;
            wait until falling_edge(clk); m_ready<='0';
        end procedure;
        procedure read_check(constant addr : std_logic_vector(7 downto 0);
                             constant value : std_logic_vector(31 downto 0)) is
        begin
            send((x"02",addr));
            expect((x"82",addr,x"00",x"00",value(31 downto 24),value(23 downto 16),
                    value(15 downto 8),value(7 downto 0)));
        end procedure;
    begin
        wait for 100 ns;
        wait until falling_edge(clk); resetn<='1';
        wait for 100 ns;
        read_check(x"C0",x"00051234");
        read_check(x"C4",x"A0558201");
        read_check(x"C8",x"00C503E6");
        read_check(x"CC",x"00000007");
        read_check(x"D0",x"534D0001");
        debug_bits <= (others=>'1');
        wait for 50 ns;
        read_check(x"C0",x"0007FFFF");
        send((x"01",x"C0",x"0F",x"00",x"FF",x"FF",x"FF",x"FF"));
        expect((x"81",x"C0",x"02",x"00"));
        assert native_reads=0 and native_writes=0 severity failure;
        read_check(x"48",x"140A0203");
        send((x"01",x"48",x"0F",x"00",x"14",x"0A",x"02",x"03"));
        expect((x"81",x"48",x"00",x"00"));
        assert native_reads=1 and native_writes=1 severity failure;
        report "TB_PASS_HPU_STATUS: local registers, write rejection, backpressure, native read/write" severity note;
        finished<=true;
        wait;
    end process;
    watchdog: process
    begin
        wait for 10 us;
        assert finished report "HPU status bridge timeout" severity failure;
        wait;
    end process;
end architecture;
