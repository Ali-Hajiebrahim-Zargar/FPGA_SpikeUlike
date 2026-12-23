library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_axis_snbl_telemetry_adapter is end entity;
architecture sim of tb_axis_snbl_telemetry_adapter is
    signal clk : std_logic := '0';
    signal rst, sv, mr : std_logic := '0';
    signal sr, mv, ml, tv, busy, sent : std_logic;
    signal sd : std_logic_vector(135 downto 0) := (others=>'0');
    signal ep : std_logic_vector(31 downto 0) := (others=>'0');
    signal cls : std_logic_vector(1 downto 0) := "00";
    signal taxel, upstream : std_logic_vector(6 downto 0) := (others=>'0');
    signal md : std_logic_vector(7 downto 0);
    signal mt : std_logic_vector(63 downto 0);
    constant C_START : std_logic_vector(63 downto 0) := x"0123456789ABCDEF";
    constant C_END : std_logic_vector(63 downto 0) := x"0123456789ABD012";
    constant C_FRAME1 : std_logic_vector(135 downto 0) := x"50C2010100123456780123456789ABD012";
    constant C_FRAME2 : std_logic_vector(135 downto 0) := x"5044030001FEDCBA980123456789ABD012";
begin
    clk <= not clk after 5 ns;
    dut : entity work.axis_snbl_telemetry_adapter
        port map (CLK_I=>clk,RST_I=>rst,S_DATA_I=>sd,S_EPOCH_I=>ep,S_CLASS_I=>cls,
                  S_TAXEL_I=>taxel,S_UPSTREAM_ADDR_I=>upstream,S_VALID_I=>sv,S_READY_O=>sr,
                  M_TDATA_O=>md,M_TVALID_O=>mv,M_TREADY_I=>mr,M_TLAST_O=>ml,
                  M_TIME_O=>mt,M_TIME_VALID_O=>tv,BUSY_O=>busy,EVENT_SENT_O=>sent);
    watchdog : process
    begin
        wait for 100 us;
        assert false report "SNBL adapter watchdog" severity failure;
        wait;
    end process;
    stimulus : process
        procedure step is
        begin wait until rising_edge(clk); wait for 1 ns; end procedure;
        procedure check_byte(constant frame : std_logic_vector(135 downto 0);
                             constant i : natural) is
        begin
            assert mv='1' and tv='1' and busy='1' and sr='0' and mt=C_START and
                   md=frame(135-i*8 downto 128-i*8)
                report "Payload or time mismatch at byte " & integer'image(i) severity failure;
            if i=16 then assert ml='1' severity failure;
            else assert ml='0' severity failure; end if;
        end procedure;
        procedure drain_frame(constant frame : std_logic_vector(135 downto 0)) is
        begin
            for i in 0 to 16 loop
                mr <= '0';
                for k in 1 to (i mod 4)+1 loop
                    step; check_byte(frame,i);
                    assert sent='0' severity failure;
                end loop;
                mr <= '1'; step;
                if i<16 then assert sent='0' severity failure;
                else assert sent='1' and busy='0' and mv='0' and sr='1' severity failure;
                end if;
                mr <= '0';
            end loop;
        end procedure;
    begin
        rst <= '1'; step; rst <= '0'; step;
        assert sr='1' and mv='0' and tv='0' severity failure;
        sd <= C_START & C_END & x"C2";
        cls <= "01"; taxel <= "0000001"; upstream <= "0000000"; ep <= x"12345678";
        sv <= '1'; step;
        -- A second pending event must not overwrite the captured first frame.
        sd <= C_START & C_END & x"44";
        cls <= "11"; taxel <= "0000000"; upstream <= "0000001"; ep <= x"FEDCBA98";
        drain_frame(C_FRAME1);
        step; sv <= '0';
        -- Mutate all source inputs after transfer, verifying captured metadata.
        sd <= (others=>'0'); ep <= (others=>'0'); cls <= "00"; upstream <= (others=>'0');
        drain_frame(C_FRAME2);
        step;
        assert sent='0' and mv='0' and tv='0' severity failure;
        report "Two exact frames, all byte stalls and queued input: PASS";
        -- Reset discards a partial frame; reset must be coordinated with manager.
        sd <= C_START & C_END & x"C2";
        cls <= "01"; taxel <= "0000001"; ep <= x"12345678";
        sv <= '1'; step; sv <= '0'; mr <= '1'; step; mr <= '0';
        rst <= '1'; step; rst <= '0'; step;
        assert sr='1' and mv='0' and tv='0' and sent='0' severity failure;
        sv <= '1'; step; sv <= '0';
        drain_frame(C_FRAME1);
        report "SNBL_TELEMETRY_ADAPTER_TEST_PASS";
        std.env.stop;
        wait;
    end process;
end architecture;
