library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

-- Configuration-derived relative-address lookup. MASK(T-1) is the
-- effective SNBL enable of physical Taxel T, T=1..66 in chain order.
-- Each enabled downstream encoder increments incoming addresses by one.
-- EXTRA_I is the effective enable of the upstream extra encoder.
-- Class: 00 unknown/invalid, 01 local taxel, 10 extra encoder, 11 upstream.
-- Class attribution is conditional on the supplied effective configuration.
-- QUIESCENT_I must certify coordinated ASIC stop and complete path drain.
-- This block cannot prove that the programming payload reached the ASIC.
-- An event or loss of QUIESCENT during rebuild invalidates the mapping.
entity snbl_address_mapper is
    port (
        CLK_I, RST_I : in std_logic;
        QUIESCENT_I, CFG_APPLY_I : in std_logic;
        CFG_MASK_I : in std_logic_vector(65 downto 0);
        CFG_EXTRA_I : in std_logic;
        CFG_ACCEPT_O, CFG_REJECT_O, CFG_DONE_O, CFG_ABORT_O : out std_logic;
        CFG_BUSY_O, MAP_VALID_O : out std_logic;
        ACTIVE_MASK_O : out std_logic_vector(65 downto 0);
        ACTIVE_EXTRA_O : out std_logic;
        ENABLED_COUNT_O : out std_logic_vector(6 downto 0);
        ACTIVE_EPOCH_O : out std_logic_vector(31 downto 0);
        S_DATA_I : in std_logic_vector(135 downto 0);
        S_VALID_I : in std_logic;
        S_READY_O : out std_logic;
        M_DATA_O : out std_logic_vector(135 downto 0);
        M_VALID_O : out std_logic;
        M_READY_I : in std_logic;
        M_EPOCH_O : out std_logic_vector(31 downto 0);
        M_CLASS_O : out std_logic_vector(1 downto 0);
        M_TAXEL_O, M_UPSTREAM_ADDR_O : out std_logic_vector(6 downto 0)
    );
end entity;

architecture rtl of snbl_address_mapper is
    type map_t is array (1 to 66) of std_logic_vector(6 downto 0);
    signal lookup : map_t;
    signal pending_mask, active_mask : std_logic_vector(65 downto 0) := (others=>'0');
    signal pending_extra, active_extra : std_logic := '0';
    signal busy, map_valid : std_logic := '0';
    signal idx : natural range 0 to 65 := 65;
    signal build_count, active_count : natural range 0 to 66 := 0;
    signal epoch : unsigned(31 downto 0) := (others=>'0');
begin
    CFG_BUSY_O <= busy;
    MAP_VALID_O <= map_valid;
    ACTIVE_MASK_O <= active_mask;
    ACTIVE_EXTRA_O <= active_extra;
    ENABLED_COUNT_O <= std_logic_vector(to_unsigned(active_count,7));
    ACTIVE_EPOCH_O <= std_logic_vector(epoch);
    M_DATA_O <= S_DATA_I;
    S_READY_O <= M_READY_I when busy='0' and RST_I='0' else '0';
    M_VALID_O <= S_VALID_I when busy='0' and RST_I='0' else '0';
    M_EPOCH_O <= std_logic_vector(epoch) when map_valid='1' else (others=>'0');

    -- Raw event always survives, including before configuration and after
    -- an aborted configuration. Unknown class must never imply a taxel.
    process(all)
        variable a, offset : natural;
    begin
        M_CLASS_O <= "00";
        M_TAXEL_O <= (others=>'0');
        M_UPSTREAM_ADDR_O <= (others=>'0');
        if map_valid='1' and not is_x(S_DATA_I(6 downto 0)) then
            a := to_integer(unsigned(S_DATA_I(6 downto 0)));
            offset := active_count;
            if active_extra='1' then offset := offset+1; end if;
            if a > 0 then
                if a <= active_count then
                    M_CLASS_O <= "01";
                    M_TAXEL_O <= lookup(a);
                elsif active_extra='1' and a=offset then
                    M_CLASS_O <= "10";
                else
                    M_CLASS_O <= "11";
                    M_UPSTREAM_ADDR_O <= std_logic_vector(to_unsigned(a-offset,7));
                end if;
            end if;
        end if;
    end process;

    process(CLK_I)
        variable next_count : natural range 0 to 66;
    begin
        if rising_edge(CLK_I) then
            CFG_ACCEPT_O <= '0';
            CFG_REJECT_O <= '0';
            CFG_DONE_O <= '0';
            CFG_ABORT_O <= '0';
            if RST_I='1' then
                pending_mask <= (others=>'0');
                active_mask <= (others=>'0');
                pending_extra <= '0';
                active_extra <= '0';
                busy <= '0';
                map_valid <= '0';
                idx <= 65;
                build_count <= 0;
                active_count <= 0;
                epoch <= (others=>'0');
            elsif busy='1' then
                if CFG_APPLY_I='1' then CFG_REJECT_O <= '1'; end if;
                if QUIESCENT_I/='1' or S_VALID_I/='0' then
                    busy <= '0';
                    map_valid <= '0';
                    CFG_ABORT_O <= '1';
                else
                    next_count := build_count;
                    if pending_mask(idx)='1' then
                        next_count := build_count+1;
                        lookup(next_count) <= std_logic_vector(to_unsigned(idx+1,7));
                    end if;
                    build_count <= next_count;
                    if idx=0 then
                        active_mask <= pending_mask;
                        active_extra <= pending_extra;
                        active_count <= next_count;
                        if epoch=x"FFFFFFFF" then epoch <= to_unsigned(1,32);
                        else epoch <= epoch+1; end if;
                        busy <= '0';
                        map_valid <= '1';
                        CFG_DONE_O <= '1';
                    else
                        idx <= idx-1;
                    end if;
                end if;
            elsif CFG_APPLY_I='1' then
                if QUIESCENT_I='1' and S_VALID_I='0' and not is_x(CFG_MASK_I) and
                   (CFG_EXTRA_I='0' or CFG_EXTRA_I='1') then
                    pending_mask <= CFG_MASK_I;
                    pending_extra <= CFG_EXTRA_I;
                    busy <= '1';
                    map_valid <= '0';
                    idx <= 65;
                    build_count <= 0;
                    CFG_ACCEPT_O <= '1';
                else CFG_REJECT_O <= '1'; end if;
            end if;
        end if;
    end process;
end architecture;
