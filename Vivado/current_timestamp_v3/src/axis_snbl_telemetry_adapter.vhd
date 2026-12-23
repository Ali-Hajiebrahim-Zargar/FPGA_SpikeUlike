library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

-- One mapped event -> one typed payload, compatible with the V4 manager.
-- Header time sideband = start timestamp; payload bytes, big endian:
-- 0 type 50, 1 polarity:address, 2 class, 3 taxel, 4 upstream address,
-- 5..8 configuration epoch, 9..16 end timestamp.
-- The intended source ID is 0A, assigned by the future shared manager.
-- All fields are captured together before serialization. No physical I/O.
entity axis_snbl_telemetry_adapter is
    port (
        CLK_I, RST_I : in std_logic;
        S_DATA_I : in std_logic_vector(135 downto 0);
        S_EPOCH_I : in std_logic_vector(31 downto 0);
        S_CLASS_I : in std_logic_vector(1 downto 0);
        S_TAXEL_I, S_UPSTREAM_ADDR_I : in std_logic_vector(6 downto 0);
        S_VALID_I : in std_logic;
        S_READY_O : out std_logic;
        M_TDATA_O : out std_logic_vector(7 downto 0);
        M_TVALID_O : out std_logic;
        M_TREADY_I : in std_logic;
        M_TLAST_O : out std_logic;
        M_TIME_O : out std_logic_vector(63 downto 0);
        M_TIME_VALID_O : out std_logic;
        BUSY_O, EVENT_SENT_O : out std_logic
    );
end entity;

architecture rtl of axis_snbl_telemetry_adapter is
    signal payload : std_logic_vector(135 downto 0) := (others=>'0');
    signal start_time : std_logic_vector(63 downto 0) := (others=>'0');
    signal byte_index : natural range 0 to 16 := 0;
    signal busy : std_logic := '0';
    attribute X_INTERFACE_INFO : string;
    attribute X_INTERFACE_PARAMETER : string;
    attribute X_INTERFACE_INFO of CLK_I : signal is "xilinx.com:signal:clock:1.0 CLK_I CLK";
    attribute X_INTERFACE_PARAMETER of CLK_I : signal is "XIL_INTERFACENAME CLK_I, ASSOCIATED_BUSIF M_AXIS, ASSOCIATED_RESET RST_I, FREQ_HZ 100000000";
    attribute X_INTERFACE_INFO of RST_I : signal is "xilinx.com:signal:reset:1.0 RST_I RST";
    attribute X_INTERFACE_PARAMETER of RST_I : signal is "XIL_INTERFACENAME RST_I, POLARITY ACTIVE_HIGH";
    attribute X_INTERFACE_INFO of M_TDATA_O : signal is "xilinx.com:interface:axis:1.0 M_AXIS TDATA";
    attribute X_INTERFACE_INFO of M_TVALID_O : signal is "xilinx.com:interface:axis:1.0 M_AXIS TVALID";
    attribute X_INTERFACE_INFO of M_TREADY_I : signal is "xilinx.com:interface:axis:1.0 M_AXIS TREADY";
    attribute X_INTERFACE_INFO of M_TLAST_O : signal is "xilinx.com:interface:axis:1.0 M_AXIS TLAST";
    attribute X_INTERFACE_PARAMETER of M_TDATA_O : signal is "XIL_INTERFACENAME M_AXIS, TDATA_NUM_BYTES 1, HAS_TLAST 1, HAS_TKEEP 0";
begin
    S_READY_O <= '1' when busy='0' and RST_I='0' else '0';
    M_TVALID_O <= busy and not RST_I;
    M_TLAST_O <= '1' when busy='1' and RST_I='0' and byte_index=16 else '0';
    M_TDATA_O <= payload(135-byte_index*8 downto 128-byte_index*8);
    M_TIME_O <= start_time;
    M_TIME_VALID_O <= busy and not RST_I;
    BUSY_O <= busy;

    process(CLK_I)
    begin
        if rising_edge(CLK_I) then
            EVENT_SENT_O <= '0';
            if RST_I='1' then
                busy <= '0';
                byte_index <= 0;
                payload <= (others=>'0');
                start_time <= (others=>'0');
            elsif busy='0' then
                if S_VALID_I='1' then
                    payload <= x"50" & S_DATA_I(7 downto 0) &
                               "000000" & S_CLASS_I &
                               '0' & S_TAXEL_I & '0' & S_UPSTREAM_ADDR_I &
                               S_EPOCH_I & S_DATA_I(71 downto 8);
                    start_time <= S_DATA_I(135 downto 72);
                    byte_index <= 0;
                    busy <= '1';
                end if;
            elsif M_TREADY_I='1' then
                if byte_index=16 then
                    byte_index <= 0;
                    busy <= '0';
                    EVENT_SENT_O <= '1';
                else
                    byte_index <= byte_index+1;
                end if;
            end if;
        end if;
    end process;
end architecture;
