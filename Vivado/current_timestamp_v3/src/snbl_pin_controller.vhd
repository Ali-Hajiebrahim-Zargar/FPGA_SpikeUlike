library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

-- Standalone pin-control register endpoint. All control inputs synchronous.
-- Physical index ordering:
-- IN  0..3 LAST rails, 4 FIRST_EN, 5..8 OBS rails, 9 OBS_EN, 10 TE.
-- OUT 0..3 FIRST rails, 4 T0, 5 T1, 6 EXTRA_EN, 7 LAST_EN.
-- Map entry i (4 bits) is the physical index for logical signal i.
-- Inversion bits use LOGICAL indices. Direction is fixed, never remappable.
-- LOGICAL_IN_O is asynchronous: downstream protocol engine must synchronize it.
-- PIN_MONITOR_O is a synchronized physical-level snapshot for status only.
-- PERMIT_I and QUIESCENT_I must be furnished by later integration; these
-- are not proof of electrical safety or ASIC idle. No top-level IOBUF here.
entity snbl_pin_controller is
    port (
        CLK_I, RST_I : in std_logic;
        PERMIT_I, QUIESCENT_I : in std_logic;
        PAD_IN_I : in std_logic_vector(10 downto 0);
        PAD_OUT_O, PAD_OE_O : out std_logic_vector(7 downto 0);
        LOGICAL_IN_O, PIN_MONITOR_O : out std_logic_vector(10 downto 0);
        AUTO_OUT_I : in std_logic_vector(7 downto 0);
        CFG_APPLY_I : in std_logic;
        CFG_IN_MAP_I : in std_logic_vector(43 downto 0);
        CFG_OUT_MAP_I : in std_logic_vector(31 downto 0);
        CFG_IN_INV_I : in std_logic_vector(10 downto 0);
        CFG_OUT_INV_I : in std_logic_vector(7 downto 0);
        ARM_I, MANUAL_MODE_I, DISARM_I : in std_logic;
        MANUAL_WRITE_I : in std_logic;
        MANUAL_VALUE_I : in std_logic_vector(7 downto 0);
        ARMED_O, MANUAL_O : out std_logic;
        CMD_ACCEPT_O, CMD_REJECT_O : out std_logic;
        ACTIVE_IN_MAP_O : out std_logic_vector(43 downto 0);
        ACTIVE_OUT_MAP_O : out std_logic_vector(31 downto 0);
        ACTIVE_IN_INV_O : out std_logic_vector(10 downto 0);
        ACTIVE_OUT_INV_O : out std_logic_vector(7 downto 0)
    );
end entity;

architecture rtl of snbl_pin_controller is
    constant C_IN_ID : std_logic_vector(43 downto 0) := x"A9876543210";
    constant C_OUT_ID : std_logic_vector(31 downto 0) := x"76543210";
    signal in_map : std_logic_vector(43 downto 0) := C_IN_ID;
    signal out_map : std_logic_vector(31 downto 0) := C_OUT_ID;
    signal in_inv : std_logic_vector(10 downto 0) := (others=>'0');
    signal out_inv, manual_value : std_logic_vector(7 downto 0) := (others=>'0');
    signal armed, manual_mode : std_logic := '0';
    signal meta, sync : std_logic_vector(10 downto 0) := (others=>'0');
    attribute ASYNC_REG : string;
    attribute ASYNC_REG of meta, sync : signal is "TRUE";
    signal logical_out : std_logic_vector(7 downto 0);
    signal drive_allowed : std_logic;
    function permutation(m : std_logic_vector; n : positive) return boolean is
        variable seen : std_logic_vector(n-1 downto 0) := (others=>'0');
        variable p : natural;
    begin
        for i in 0 to n-1 loop
            if is_x(m(4*i+3 downto 4*i)) then return false; end if;
            p := to_integer(unsigned(m(4*i+3 downto 4*i)));
            if p >= n then return false; end if;
            if seen(p) = '1' then return false; end if;
            seen(p) := '1';
        end loop;
        return true;
    end function;
    function manual_valid(v : std_logic_vector(7 downto 0)) return boolean is
        variable count : natural := 0;
    begin
        if is_x(v) then return false; end if;
        for i in 0 to 3 loop
            if v(i) = '1' then count := count + 1; end if;
        end loop;
        return count <= 1 and not (v(4) = '1' and v(5) = '1');
    end function;
begin
    ARMED_O <= armed;
    MANUAL_O <= manual_mode;
    ACTIVE_IN_MAP_O <= in_map;
    ACTIVE_OUT_MAP_O <= out_map;
    ACTIVE_IN_INV_O <= in_inv;
    ACTIVE_OUT_INV_O <= out_inv;
    PIN_MONITOR_O <= sync;
    drive_allowed <= armed and PERMIT_I and not RST_I and not DISARM_I;
    PAD_OE_O <= (others=>drive_allowed);
    logical_out <= manual_value when manual_mode='1' else AUTO_OUT_I;

    process(PAD_IN_I,in_map,in_inv)
        variable v : std_logic_vector(10 downto 0);
    begin
        for i in 0 to 10 loop
            v(i) := PAD_IN_I(to_integer(unsigned(in_map(4*i+3 downto 4*i)))) xor in_inv(i);
        end loop;
        LOGICAL_IN_O <= v;
    end process;
    process(logical_out,out_map,out_inv,drive_allowed)
        variable v : std_logic_vector(7 downto 0);
    begin
        v := (others=>'0');
        if drive_allowed='1' then
            for i in 0 to 7 loop
                v(to_integer(unsigned(out_map(4*i+3 downto 4*i)))) := logical_out(i) xor out_inv(i);
            end loop;
        end if;
        PAD_OUT_O <= v;
    end process;
    process(CLK_I)
    begin
        if rising_edge(CLK_I) then
            if RST_I='1' then
                meta <= (others=>'0');
                sync <= (others=>'0');
            else
                meta <= PAD_IN_I;
                sync <= meta;
            end if;
        end if;
    end process;
    process(CLK_I)
        variable commands : natural;
    begin
        if rising_edge(CLK_I) then
            CMD_ACCEPT_O <= '0';
            CMD_REJECT_O <= '0';
            if RST_I='1' then
                in_map <= C_IN_ID;
                out_map <= C_OUT_ID;
                in_inv <= (others=>'0');
                out_inv <= (others=>'0');
                armed <= '0';
                manual_mode <= '0';
                manual_value <= (others=>'0');
            elsif DISARM_I='1' or PERMIT_I/='1' then
                armed <= '0';
                manual_mode <= '0';
                manual_value <= (others=>'0');
                if DISARM_I='1' then CMD_ACCEPT_O <= '1';
                elsif CFG_APPLY_I='1' or ARM_I='1' or MANUAL_WRITE_I='1' then
                    CMD_REJECT_O <= '1';
                end if;
            else
                commands := 0;
                if CFG_APPLY_I='1' then commands := commands+1; end if;
                if ARM_I='1' then commands := commands+1; end if;
                if MANUAL_WRITE_I='1' then commands := commands+1; end if;
                if commands > 1 then
                    CMD_REJECT_O <= '1';
                elsif CFG_APPLY_I='1' then
                    if armed='0' and QUIESCENT_I='1' and
                       permutation(CFG_IN_MAP_I,11) and permutation(CFG_OUT_MAP_I,8) and
                       not is_x(CFG_IN_INV_I) and not is_x(CFG_OUT_INV_I) then
                        in_map <= CFG_IN_MAP_I;
                        out_map <= CFG_OUT_MAP_I;
                        in_inv <= CFG_IN_INV_I;
                        out_inv <= CFG_OUT_INV_I;
                        CMD_ACCEPT_O <= '1';
                    else CMD_REJECT_O <= '1'; end if;
                elsif ARM_I='1' then
                    if armed='0' and QUIESCENT_I='1' and
                       (MANUAL_MODE_I='0' or MANUAL_MODE_I='1') then
                        armed <= '1';
                        manual_mode <= MANUAL_MODE_I;
                        manual_value <= (others=>'0');
                        CMD_ACCEPT_O <= '1';
                    else CMD_REJECT_O <= '1'; end if;
                elsif MANUAL_WRITE_I='1' then
                    if armed='1' and manual_mode='1' and manual_valid(MANUAL_VALUE_I) then
                        manual_value <= MANUAL_VALUE_I;
                        CMD_ACCEPT_O <= '1';
                    else CMD_REJECT_O <= '1'; end if;
                end if;
            end if;
        end if;
    end process;
end architecture;
