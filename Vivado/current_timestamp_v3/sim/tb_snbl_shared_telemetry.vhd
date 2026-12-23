library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_snbl_shared_telemetry is end entity;
architecture sim of tb_snbl_shared_telemetry is
    signal clk : std_logic := '0';
    signal rst : std_logic := '1';
    signal d_valid, a_valid, h_valid, h_last, sn_valid : std_logic := '0';
    signal d_ready,a_ready,h_ready,sn_ready : std_logic;
    signal h_data : std_logic_vector(7 downto 0) := (others=>'0');
    signal sn_data : std_logic_vector(135 downto 0) := (others=>'0');
    signal sn_byte, out_byte : std_logic_vector(7 downto 0);
    signal sn_time : std_logic_vector(63 downto 0);
    signal sn_tv,sn_v,sn_r,sn_l,out_v,out_l : std_logic;
    signal out_r : std_logic := '0';
    signal packet_sent, overflow : std_logic;
    signal packets : natural := 0;
    constant C_START : std_logic_vector(63 downto 0) := x"0123456789ABCDEF";
    constant C_END : std_logic_vector(63 downto 0) := x"0123456789ABD012";
    constant C_DAC : std_logic_vector(103 downto 0) := x"040011223344556677880100A5";
    constant C_ADC : std_logic_vector(103 downto 0) := x"040188776655443322110500B6";
    constant C_HPU : std_logic_vector(135 downto 0) := x"0402FEDCBA987654321009044000000B51";
    constant C_SNBL : std_logic_vector(231 downto 0) := x"04030123456789ABCDEF0A1050C2010100123456780123456789ABD012";
begin
    clk <= not clk after 5 ns;
    serializer : entity work.axis_snbl_telemetry_adapter
        port map (CLK_I=>clk,RST_I=>rst,S_DATA_I=>sn_data,
                  S_EPOCH_I=>x"12345678",S_CLASS_I=>"01",S_TAXEL_I=>"0000001",
                  S_UPSTREAM_ADDR_I=>"0000000",S_VALID_I=>sn_valid,S_READY_O=>sn_ready,
                  M_TDATA_O=>sn_byte,M_TVALID_O=>sn_v,M_TREADY_I=>sn_r,M_TLAST_O=>sn_l,
                  M_TIME_O=>sn_time,M_TIME_VALID_O=>sn_tv,BUSY_O=>open,EVENT_SENT_O=>open);
    manager : entity work.axis_telemetry_data_manager
        port map (CLK_I=>clk,RST_I=>rst,TIME_I=>x"FFFFFFFFFFFFFFFF",
                  S_DAC1_TDATA_I=>x"A5",S_DAC1_TVALID_I=>d_valid,S_DAC1_TREADY_O=>d_ready,S_DAC1_TLAST_I=>'1',
                  S_DAC1_TIME_I=>x"1122334455667788",S_DAC1_TIME_VALID_I=>'1',
                  S_DAC2_TDATA_I=>x"00",S_DAC2_TVALID_I=>'0',S_DAC2_TREADY_O=>open,S_DAC2_TLAST_I=>'0',
                  S_DAC3_TDATA_I=>x"00",S_DAC3_TVALID_I=>'0',S_DAC3_TREADY_O=>open,S_DAC3_TLAST_I=>'0',
                  S_DAC4_TDATA_I=>x"00",S_DAC4_TVALID_I=>'0',S_DAC4_TREADY_O=>open,S_DAC4_TLAST_I=>'0',
                  S_ADC1_TDATA_I=>x"B6",S_ADC1_TVALID_I=>a_valid,S_ADC1_TREADY_O=>a_ready,S_ADC1_TLAST_I=>'1',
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
    begin
        if rising_edge(clk) then
            if rst='1' then packets<=0;
            elsif packet_sent='1' then packets<=packets+1; end if;
        end if;
    end process;
    watchdog : process
    begin
        wait for 100 us;
        assert false report "Shared telemetry watchdog" severity failure;
        wait;
    end process;
    stimulus : process
        procedure step is
        begin wait until rising_edge(clk); wait for 1 ns; end procedure;
        procedure hpu_byte(constant b : std_logic_vector(7 downto 0); constant last : std_logic) is
        begin
            h_data<=b;h_last<=last;h_valid<='1';
            loop wait until rising_edge(clk); exit when h_ready='1'; end loop;
            wait for 1 ns; h_valid<='0';
        end procedure;
        procedure expect_frame(constant frame : std_logic_vector) is
            -- Normalize unconstrained actuals, including ascending hex literals.
            constant normalized : std_logic_vector(frame'length-1 downto 0) := frame;
            variable b : std_logic_vector(7 downto 0);
            variable last : std_logic;
        begin
            for i in 0 to frame'length/8-1 loop
                b:=normalized(normalized'left-i*8 downto normalized'left-i*8-7);
                if i=frame'length/8-1 then last:='1';else last:='0';end if;
                out_r<='0';
                if out_v/='1' then wait until out_v='1';end if;
                wait for 1 ns;
                for k in 1 to 3 loop
                    assert out_v='1' and out_byte=b and out_l=last
                        report "Wrong frame byte or TLAST at " & integer'image(i) severity failure;
                    step;
                end loop;
                out_r<='1';
                wait until rising_edge(clk);
                assert out_v='1' and out_byte=b and out_l=last severity failure;
                wait for 1 ns;out_r<='0';
            end loop;
        end procedure;
    begin
        wait for 40 ns; rst<='0';step;
        d_valid<='1';a_valid<='1';sn_valid<='1';
        sn_data<=C_START & C_END & x"C2";
        wait until rising_edge(clk);
        assert d_ready='1' and a_ready='1' and sn_ready='1' severity failure;
        wait for 1 ns;d_valid<='0';a_valid<='0';sn_valid<='0';
        hpu_byte(x"40",'0');hpu_byte(x"00",'0');hpu_byte(x"00",'0');
        hpu_byte(x"0B",'0');hpu_byte(x"51",'1');
        -- Keep output stalled until all four input frames are pending.
        for i in 1 to 40 loop step;end loop;
        assert out_v='1' and out_byte=x"04" and packets=0 severity failure;
        assert sn_r='0' and h_ready='0' and d_ready='0' and a_ready='0' severity failure;
        expect_frame(C_DAC);expect_frame(C_ADC);expect_frame(C_HPU);expect_frame(C_SNBL);
        for i in 1 to 10 loop step;end loop;
        assert packets=4 and out_v='0' and overflow='0' severity failure;
        report "Four sources, exact V4 bytes, shared sequence, stalled output: PASS";
        -- After source 0A, round robin wraps to DAC1, with sequence 4.
        d_valid<='1';wait until rising_edge(clk);
        assert d_ready='1' severity failure;
        wait for 1 ns;d_valid<='0';
        expect_frame(x"040411223344556677880100A5");
        for i in 1 to 10 loop step;end loop;
        assert packets=5 and out_v='0' and overflow='0' severity failure;
        report "SNBL_SHARED_TELEMETRY_TEST_PASS";
        std.env.stop;wait;
    end process;
end architecture;
