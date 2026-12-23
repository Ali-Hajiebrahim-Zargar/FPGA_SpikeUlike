library ieee;
use ieee.std_logic_1164.all;

-- Backend for validated commands. No physical I/O primitives or GUI wiring.
-- PERMIT_I/QUIESCENT_I are trusted synchronous integration conditions.
-- Quiescence must cover ASIC traffic, decoder, FIFO and pending frames.
entity snbl_control_backend is
    port (
        CLK_I, RST_I : in std_logic;
        PERMIT_I, QUIESCENT_I : in std_logic;
        PAD_IN_I : in std_logic_vector(10 downto 0);
        PAD_OUT_O, PAD_OE_O : out std_logic_vector(7 downto 0);
        LOGICAL_IN_O : out std_logic_vector(10 downto 0);
        AUTO_OUT_I : in std_logic_vector(7 downto 0);
        ARMED_O, MANUAL_O : out std_logic;
        CMD_OPCODE_I : in std_logic_vector(7 downto 0);
        CMD_ARGS_I : in std_logic_vector(127 downto 0);
        CMD_VALID_I : in std_logic;
        CMD_READY_O : out std_logic;
        RSP_STATUS_O : out std_logic_vector(7 downto 0);
        RSP_DATA_O : out std_logic_vector(191 downto 0);
        RSP_VALID_O : out std_logic;
        RSP_READY_I : in std_logic;
        FIFO_LEVEL_I : in std_logic_vector(15 downto 0);
        FIFO_FULL_I, RX_FAULT_I : in std_logic;
        RX_FAULT_CODE_I : in std_logic_vector(1 downto 0);
        S_DATA_I : in std_logic_vector(135 downto 0);
        S_VALID_I : in std_logic;
        S_READY_O : out std_logic;
        M_DATA_O : out std_logic_vector(135 downto 0);
        M_VALID_O : out std_logic;
        M_READY_I : in std_logic;
        M_EPOCH_O : out std_logic_vector(31 downto 0);
        M_CLASS_O : out std_logic_vector(1 downto 0);
        M_TAXEL_O, M_UPSTREAM_ADDR_O : out std_logic_vector(6 downto 0);
        MAP_VALID_O, MAP_BUSY_O : out std_logic;
        ACTIVE_EXTRA_O : out std_logic := '0'
    );
end entity;

architecture rtl of snbl_control_backend is
    type state_t is (IDLE, PIN_FIRE, PIN_WAIT, MAP_FIRE, MAP_WAIT, REPLY);
    signal state : state_t := IDLE;
    signal op : std_logic_vector(7 downto 0) := (others=>'0');
    signal args : std_logic_vector(127 downto 0) := (others=>'0');
    signal status : std_logic_vector(7 downto 0) := (others=>'0');
    signal result : std_logic_vector(191 downto 0) := (others=>'0');
    signal pin_cfg, pin_arm, pin_disarm, pin_write, map_cfg : std_logic;
    signal armed, manual, pin_accept, pin_reject : std_logic;
    signal monitor : std_logic_vector(10 downto 0);
    signal pads, oe : std_logic_vector(7 downto 0);
    signal in_map : std_logic_vector(43 downto 0);
    signal out_map : std_logic_vector(31 downto 0);
    signal in_inv : std_logic_vector(10 downto 0);
    signal out_inv : std_logic_vector(7 downto 0);
    signal map_quiet, map_valid, map_busy, map_done, map_abort, map_reject : std_logic;
    signal mask : std_logic_vector(65 downto 0);
    signal extra : std_logic;
    signal enabled_count : std_logic_vector(6 downto 0);
    signal epoch : std_logic_vector(31 downto 0);
    signal pin_snapshot, map_snapshot, rx_snapshot : std_logic_vector(191 downto 0);
begin
    CMD_READY_O <= '1' when state=IDLE and RST_I='0' else '0';
    RSP_VALID_O <= '1' when state=REPLY and RST_I='0' else '0';
    RSP_STATUS_O <= status;
    RSP_DATA_O <= result;
    PAD_OUT_O <= pads;
    PAD_OE_O <= oe;
    ARMED_O <= armed;
    MANUAL_O <= manual;
    MAP_VALID_O <= map_valid;
    MAP_BUSY_O <= map_busy;
    ACTIVE_EXTRA_O <= extra;
    pin_cfg <= '1' when state=PIN_FIRE and op=x"02" and RST_I='0' else '0';
    pin_arm <= '1' when state=PIN_FIRE and op=x"03" and RST_I='0' else '0';
    pin_disarm <= '1' when state=PIN_FIRE and op=x"04" and RST_I='0' else '0';
    pin_write <= '1' when state=PIN_FIRE and op=x"05" and RST_I='0' else '0';
    map_cfg <= '1' when state=MAP_FIRE and RST_I='0' else '0';
    map_quiet <= QUIESCENT_I and not armed;

    -- 24 result bytes, zero padded, big endian.
    pin_snapshot <= "0000" & QUIESCENT_I & PERMIT_I & manual & armed &
                    "00000" & monitor & pads & oe &
                    "0000" & in_map & out_map & "00000" & in_inv & out_inv &
                    (47 downto 0=>'0');
    map_snapshot <= "00000" & extra & map_busy & map_valid &
                    '0' & enabled_count & epoch & "000000" & mask &
                    (71 downto 0=>'0');
    rx_snapshot <= FIFO_LEVEL_I & "000000" & RX_FAULT_I & FIFO_FULL_I &
                   "000000" & RX_FAULT_CODE_I & (159 downto 0=>'0');

    pins : entity work.snbl_pin_controller
        port map (CLK_I=>CLK_I,RST_I=>RST_I,PERMIT_I=>PERMIT_I,QUIESCENT_I=>QUIESCENT_I,
            PAD_IN_I=>PAD_IN_I,PAD_OUT_O=>pads,PAD_OE_O=>oe,
            LOGICAL_IN_O=>LOGICAL_IN_O,PIN_MONITOR_O=>monitor,AUTO_OUT_I=>AUTO_OUT_I,
            CFG_APPLY_I=>pin_cfg,CFG_IN_MAP_I=>args(123 downto 80),
            CFG_OUT_MAP_I=>args(79 downto 48),CFG_IN_INV_I=>args(42 downto 32),
            CFG_OUT_INV_I=>args(31 downto 24),
            ARM_I=>pin_arm,MANUAL_MODE_I=>args(120),DISARM_I=>pin_disarm,
            MANUAL_WRITE_I=>pin_write,MANUAL_VALUE_I=>args(127 downto 120),
            ARMED_O=>armed,MANUAL_O=>manual,CMD_ACCEPT_O=>pin_accept,CMD_REJECT_O=>pin_reject,
            ACTIVE_IN_MAP_O=>in_map,ACTIVE_OUT_MAP_O=>out_map,
            ACTIVE_IN_INV_O=>in_inv,ACTIVE_OUT_INV_O=>out_inv);

    mapper : entity work.snbl_address_mapper
        port map (CLK_I=>CLK_I,RST_I=>RST_I,QUIESCENT_I=>map_quiet,
            CFG_APPLY_I=>map_cfg,CFG_MASK_I=>args(121 downto 56),CFG_EXTRA_I=>args(48),
            CFG_ACCEPT_O=>open,CFG_REJECT_O=>map_reject,CFG_DONE_O=>map_done,
            CFG_ABORT_O=>map_abort,CFG_BUSY_O=>map_busy,MAP_VALID_O=>map_valid,
            ACTIVE_MASK_O=>mask,ACTIVE_EXTRA_O=>extra,ENABLED_COUNT_O=>enabled_count,
            ACTIVE_EPOCH_O=>epoch,S_DATA_I=>S_DATA_I,S_VALID_I=>S_VALID_I,S_READY_O=>S_READY_O,
            M_DATA_O=>M_DATA_O,M_VALID_O=>M_VALID_O,M_READY_I=>M_READY_I,
            M_EPOCH_O=>M_EPOCH_O,M_CLASS_O=>M_CLASS_O,M_TAXEL_O=>M_TAXEL_O,
            M_UPSTREAM_ADDR_O=>M_UPSTREAM_ADDR_O);

    process(CLK_I)
    begin
        if rising_edge(CLK_I) then
            if RST_I='1' then
                state<=IDLE;op<=(others=>'0');args<=(others=>'0');
                status<=(others=>'0');result<=(others=>'0');
            else
                case state is
                    when IDLE =>
                        if CMD_VALID_I='1' then
                            op<=CMD_OPCODE_I;args<=CMD_ARGS_I;
                            status<=x"00";result<=(others=>'0');
                            case CMD_OPCODE_I is
                                when x"01" => result<=pin_snapshot;state<=REPLY;
                                when x"02" | x"03" | x"04" | x"05" => state<=PIN_FIRE;
                                when x"06" => state<=MAP_FIRE;
                                when x"07" => result<=map_snapshot;state<=REPLY;
                                when x"08" => result<=rx_snapshot;state<=REPLY;
                                when others => status<=x"02";state<=REPLY;
                            end case;
                        end if;
                    when PIN_FIRE => state<=PIN_WAIT;
                    when PIN_WAIT =>
                        if pin_accept='1' or pin_reject='1' then
                            if pin_reject='1' then status<=x"10"; end if;
                            result<=pin_snapshot;
                            state<=REPLY;
                        end if;
                    when MAP_FIRE => state<=MAP_WAIT;
                    when MAP_WAIT =>
                        if map_reject='1' or map_abort='1' or map_done='1' then
                            if map_abort='1' then status<=x"11";
                            elsif map_reject='1' then status<=x"10";end if;
                            result<=map_snapshot;
                            state<=REPLY;
                        end if;
                    when REPLY =>
                        if RSP_READY_I='1' then state<=IDLE;end if;
                end case;
            end if;
        end if;
    end process;
end architecture;
