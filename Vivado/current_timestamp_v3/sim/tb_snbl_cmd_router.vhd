library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_snbl_cmd_router is end entity;
architecture sim of tb_snbl_cmd_router is
    signal clk : std_logic := '0';
    signal resetn : std_logic := '0';
    signal sd, md : std_logic_vector(7 downto 0) := (others=>'0');
    signal sk, mk : std_logic_vector(0 downto 0) := "1";
    signal sv, sl, sr, mv, ml : std_logic := '0';
    signal mr : std_logic := '0';
    signal route : std_logic_vector(3 downto 0);
    signal done, invalid_id, bad, short_p, mismatch : std_logic;
    signal legacy_valid : std_logic_vector(9 downto 0);
    signal received, invalid_count, short_count, mismatch_count : natural := 0;
    type beat_t is record
        d : std_logic_vector(7 downto 0);
        k, l : std_logic;
    end record;
    type beats_t is array(natural range <>) of beat_t;
    constant C_EXPECTED : beats_t := (
        (x"11",'1','0'), (x"22",'1','0'), (x"33",'1','1'),
        (x"44",'0','1'), (x"55",'0','1'),
        (x"66",'0','0'), (x"77",'1','1'),
        (x"88",'0','1'), (x"99",'1','1')
    );
begin
    clk <= not clk after 5 ns;
    dut : entity work.axis_cmd_packet_router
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
    monitor : process(clk)
        variable held : beat_t;
        variable stalled : boolean := false;
    begin
        if rising_edge(clk) then
            if resetn='0' then
                received<=0; invalid_count<=0; short_count<=0; mismatch_count<=0;
                stalled:=false;
            else
                assert legacy_valid="0000000000" report "SNBL leaked to legacy route" severity failure;
                if stalled then
                    assert mv='1' and md=held.d and mk(0)=held.k and ml=held.l
                        report "SNBL stalled beat changed" severity failure;
                end if;
                if mv='1' and mr='1' then
                    assert received<C_EXPECTED'length severity failure;
                    assert route=x"A" and md=C_EXPECTED(received).d and
                           mk(0)=C_EXPECTED(received).k and ml=C_EXPECTED(received).l
                        report "SNBL route/data/keep/last mismatch" severity failure;
                    received<=received+1;
                end if;
                stalled:=mv='1' and mr='0';
                held:=(md,mk(0),ml);
                if invalid_id='1' then invalid_count<=invalid_count+1;end if;
                if short_p='1' then short_count<=short_count+1;end if;
                if mismatch='1' then mismatch_count<=mismatch_count+1;end if;
                assert bad='0' severity failure;
            end if;
        end if;
    end process;
    watchdog : process
    begin
        wait for 20 us;
        assert false report "SNBL router watchdog" severity failure;
        wait;
    end process;
    stimulus : process
        procedure step is
        begin wait until rising_edge(clk);wait for 1 ns;end procedure;
        procedure push(constant b : std_logic_vector(7 downto 0);
                       constant last : std_logic := '0';
                       constant keep : std_logic := '1';
                       constant stall : boolean := false) is
        begin
            sd<=b;sl<=last;sk(0)<=keep;sv<='1';
            if stall then
                mr<='0';
                for i in 1 to 5 loop
                    step;assert sr='0' and mv='1' severity failure;
                end loop;
                mr<='1';
            end if;
            loop wait until rising_edge(clk);exit when sr='1';end loop;
            wait for 1 ns;sv<='0';sl<='0';sk<="1";
        end procedure;
        procedure header(constant len : std_logic_vector(7 downto 0);
                         constant bad_at : integer := -1) is
            type bytes_t is array(0 to 3) of std_logic_vector(7 downto 0);
            variable h : bytes_t := (x"01",x"21",x"0A",len);
        begin
            for i in 0 to 3 loop
                if i=bad_at then push(h(i),'0','0');
                else push(h(i));end if;
            end loop;
        end procedure;
    begin
        step;resetn<='1';mr<='1';step;
        header(x"02");push(x"11");push(x"22",'0','1',true);push(x"33",'1');
        header(x"01");push(x"44",'1');
        header(x"00");push(x"55");push(x"AA",'1');
        header(x"01");push(x"66",'0','0');push(x"77",'1');
        header(x"00");push(x"88",'1','0');
        for i in 0 to 3 loop
            header(x"00",i);push(x"CC",'1');
        end loop;
        push(x"02");push(x"01");push(x"0A");push(x"00");push(x"00");push(x"AA",'1');
        push(x"01");push(x"01");push(x"0B");push(x"00");push(x"BB",'1');
        header(x"00");push(x"99",'1','1',true);
        for i in 1 to 10 loop step;end loop;
        assert received=C_EXPECTED'length and invalid_count=2 and
               short_count=1 and mismatch_count=5
            report "SNBL router count mismatch" severity failure;
        report "SNBL valid, stalls, malformed frames, invalid headers, V2 reject and recovery: PASS";
        report "SNBL_CMD_ROUTER_TEST_PASS";
        std.env.stop;wait;
    end process;
end architecture;
