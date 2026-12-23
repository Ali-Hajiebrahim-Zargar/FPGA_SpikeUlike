library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_snbl_address_mapper is end entity;
architecture sim of tb_snbl_address_mapper is
    signal clk : std_logic := '0';
    signal rst, quiet, apply, extra : std_logic := '0';
    signal mask, active_mask : std_logic_vector(65 downto 0) := (others=>'0');
    signal accept_cfg, reject_cfg, done, abort_cfg, busy, map_valid, active_extra : std_logic;
    signal count, taxel, upstream : std_logic_vector(6 downto 0);
    signal epoch, event_epoch : std_logic_vector(31 downto 0);
    signal s_data, m_data : std_logic_vector(135 downto 0) := (others=>'0');
    signal s_valid, m_ready : std_logic := '0';
    signal m_valid, s_ready : std_logic;
    signal cls : std_logic_vector(1 downto 0);
    constant C_PREFIX : std_logic_vector(128 downto 0) := x"0123456789ABCDEF" & x"FEDCBA9876543210" & '1';
begin
    clk <= not clk after 5 ns;
    dut : entity work.snbl_address_mapper
        port map (CLK_I=>clk,RST_I=>rst,QUIESCENT_I=>quiet,CFG_APPLY_I=>apply,
                  CFG_MASK_I=>mask,CFG_EXTRA_I=>extra,CFG_ACCEPT_O=>accept_cfg,
                  CFG_REJECT_O=>reject_cfg,CFG_DONE_O=>done,CFG_ABORT_O=>abort_cfg,
                  CFG_BUSY_O=>busy,MAP_VALID_O=>map_valid,ACTIVE_MASK_O=>active_mask,
                  ACTIVE_EXTRA_O=>active_extra,ENABLED_COUNT_O=>count,ACTIVE_EPOCH_O=>epoch,
                  S_DATA_I=>s_data,S_VALID_I=>s_valid,S_READY_O=>s_ready,
                  M_DATA_O=>m_data,M_VALID_O=>m_valid,M_READY_I=>m_ready,
                  M_EPOCH_O=>event_epoch,M_CLASS_O=>cls,M_TAXEL_O=>taxel,M_UPSTREAM_ADDR_O=>upstream);
    watchdog : process
    begin
        wait for 1 ms;
        assert false report "Mapper watchdog" severity failure;
        wait;
    end process;
    stimulus : process
        variable pattern : std_logic_vector(65 downto 0);
        variable expected_taxel, suffix_count, n, offset : natural;
        variable expected_class : std_logic_vector(1 downto 0);
        variable expected_upstream : natural;
        procedure step is
        begin wait until rising_edge(clk); wait for 1 ns; end procedure;
        procedure configure(constant m : std_logic_vector(65 downto 0);
                            constant e : std_logic; constant ep : natural) is
        begin
            quiet <= '1'; mask <= m; extra <= e; apply <= '1';
            step; apply <= '0';
            assert accept_cfg='1' and busy='1' and map_valid='0' severity failure;
            for k in 1 to 65 loop
                step;
                assert busy='1' and map_valid='0' and s_ready='0' severity failure;
            end loop;
            step;
            assert done='1' and busy='0' and map_valid='1' and
                   active_mask=m and active_extra=e and unsigned(epoch)=ep
                report "Atomic map commit failure" severity failure;
        end procedure;
        procedure check_event(constant a, ep, t, u : natural;
                              constant c : std_logic_vector(1 downto 0)) is
        begin
            s_data <= C_PREFIX & std_logic_vector(to_unsigned(a,7));
            s_valid <= '1'; m_ready <= '1'; wait for 1 ns;
            assert m_valid='1' and s_ready='1' and m_data=s_data and
                   unsigned(event_epoch)=ep and cls=c and unsigned(taxel)=t and
                   unsigned(upstream)=u report "Address mapping mismatch for address " &
                   integer'image(a) severity failure;
            step;
            s_valid <= '0';
        end procedure;
    begin
        rst <= '1'; step; rst <= '0'; step;
        check_event(1,0,0,0,"00");
        quiet <= '0'; apply <= '1'; step; apply <= '0';
        assert reject_cfg='1' and map_valid='0' severity failure;
        -- Exhaust all raw values including zero, across five configurations.
        for mode in 1 to 5 loop
            pattern := (others=>'0');
            case mode is
                when 1 => pattern := (others=>'1');
                when 2 => pattern(0):='1'; pattern(17):='1'; pattern(65):='1';
                when 3 => for i in 0 to 65 loop
                              if i mod 2=0 then pattern(i):='1'; end if;
                          end loop;
                when 4 => null;
                when others => pattern(32):='1';
            end case;
            if mode mod 2=0 then configure(pattern,'1',mode);
            else configure(pattern,'0',mode); end if;
            n:=0;
            for i in 0 to 65 loop if pattern(i)='1' then n:=n+1; end if; end loop;
            assert unsigned(count)=n severity failure;
            offset:=n;
            if mode mod 2=0 then offset:=offset+1; end if;
            for a in 0 to 127 loop
                expected_taxel:=0; expected_upstream:=0; expected_class:="00";
                if a>0 and a<=n then
                    expected_class:="01";
                    -- Independent suffix-count reference in ascending physical order.
                    for t in 1 to 66 loop
                        if pattern(t-1)='1' then
                            suffix_count:=0;
                            for k in t to 66 loop
                                if pattern(k-1)='1' then suffix_count:=suffix_count+1; end if;
                            end loop;
                            if suffix_count=a then expected_taxel:=t; end if;
                        end if;
                    end loop;
                elsif a>0 and mode mod 2=0 and a=offset then expected_class:="10";
                elsif a>0 then expected_class:="11"; expected_upstream:=a-offset;
                end if;
                check_event(a,mode,expected_taxel,expected_upstream,expected_class);
            end loop;
            step;
        end loop;
        report "640 relative-address classifications across five masks: PASS";
        -- Preserve stalled event and epoch while rejecting a live map change.
        s_data <= C_PREFIX & "0000001"; s_valid <= '1'; m_ready <= '0';
        mask <= (others=>'1'); apply <= '1'; step; apply <= '0';
        assert reject_cfg='1' and m_valid='1' and s_ready='0' and
               unsigned(event_epoch)=5 and unsigned(taxel)=33 and m_data=s_data severity failure;
        m_ready <= '1'; step; s_valid <= '0'; step;
        -- If traffic arrives during rebuild, invalidate rather than mislabel.
        mask <= (others=>'1'); apply <= '1'; step; apply <= '0';
        assert busy='1' severity failure;
        s_data <= C_PREFIX & "0000001"; s_valid <= '1'; m_ready <= '0'; step;
        assert abort_cfg='1' and map_valid='0' and busy='0' and m_valid='1' and
               cls="00" and unsigned(event_epoch)=0 and m_data=s_data severity failure;
        m_ready <= '1'; step; s_valid <= '0'; step;
        configure((65 downto 0=>'1'),'1',6);
        check_event(1,6,66,0,"01");
        check_event(67,6,0,0,"10");
        check_event(68,6,0,1,"11");
        -- Loss of quiescence also aborts.
        quiet <= '1'; apply <= '1'; step; apply <= '0';
        quiet <= '0'; step;
        assert abort_cfg='1' and map_valid='0' severity failure;
        check_event(66,0,0,0,"00");
        rst <= '1'; step; rst <= '0'; step;
        assert unsigned(epoch)=0 and map_valid='0' severity failure;
        report "SNBL_ADDRESS_MAPPER_TEST_PASS";
        std.env.stop;
        wait;
    end process;
end architecture;
