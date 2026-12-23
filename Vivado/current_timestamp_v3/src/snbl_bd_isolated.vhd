library ieee;
use ieee.std_logic_1164.all;

-- Deliberately isolated BD transport bring-up. No physical SNBL pads.
-- This wrapper cannot arm the receiver or drive the ASIC. Never use it
-- as a physical Snowball release. Replace only after electrical review.
entity snbl_bd_isolated is
    port (
        CLK_I, RST_I : in std_logic;
        TIME_I : in std_logic_vector(63 downto 0);
        S_TDATA_I : in std_logic_vector(7 downto 0);
        S_TKEEP_I : in std_logic_vector(0 downto 0);
        S_TVALID_I, S_TLAST_I : in std_logic;
        S_TREADY_O : out std_logic;
        M_TDATA_O : out std_logic_vector(7 downto 0);
        M_TVALID_O, M_TLAST_O : out std_logic;
        M_TREADY_I : in std_logic;
        M_TIME_O : out std_logic_vector(63 downto 0);
        M_TIME_VALID_O : out std_logic
    );
end entity;

architecture rtl of snbl_bd_isolated is
    attribute X_INTERFACE_INFO : string;
    attribute X_INTERFACE_PARAMETER : string;
    attribute X_INTERFACE_INFO of CLK_I : signal is "xilinx.com:signal:clock:1.0 CLK_I CLK";
    attribute X_INTERFACE_PARAMETER of CLK_I : signal is "XIL_INTERFACENAME CLK_I, ASSOCIATED_BUSIF S_AXIS:M_AXIS, ASSOCIATED_RESET RST_I, FREQ_HZ 100000000";
    attribute X_INTERFACE_INFO of RST_I : signal is "xilinx.com:signal:reset:1.0 RST_I RST";
    attribute X_INTERFACE_PARAMETER of RST_I : signal is "XIL_INTERFACENAME RST_I, POLARITY ACTIVE_HIGH";
    attribute X_INTERFACE_INFO of S_TDATA_I : signal is "xilinx.com:interface:axis:1.0 S_AXIS TDATA";
    attribute X_INTERFACE_INFO of S_TKEEP_I : signal is "xilinx.com:interface:axis:1.0 S_AXIS TKEEP";
    attribute X_INTERFACE_INFO of S_TVALID_I : signal is "xilinx.com:interface:axis:1.0 S_AXIS TVALID";
    attribute X_INTERFACE_INFO of S_TLAST_I : signal is "xilinx.com:interface:axis:1.0 S_AXIS TLAST";
    attribute X_INTERFACE_INFO of S_TREADY_O : signal is "xilinx.com:interface:axis:1.0 S_AXIS TREADY";
    attribute X_INTERFACE_INFO of M_TDATA_O : signal is "xilinx.com:interface:axis:1.0 M_AXIS TDATA";
    attribute X_INTERFACE_INFO of M_TVALID_O : signal is "xilinx.com:interface:axis:1.0 M_AXIS TVALID";
    attribute X_INTERFACE_INFO of M_TLAST_O : signal is "xilinx.com:interface:axis:1.0 M_AXIS TLAST";
    attribute X_INTERFACE_INFO of M_TREADY_I : signal is "xilinx.com:interface:axis:1.0 M_AXIS TREADY";
    attribute X_INTERFACE_PARAMETER of S_TDATA_I : signal is "XIL_INTERFACENAME S_AXIS, TDATA_NUM_BYTES 1, HAS_TLAST 1, HAS_TKEEP 1";
    attribute X_INTERFACE_PARAMETER of M_TDATA_O : signal is "XIL_INTERFACENAME M_AXIS, TDATA_NUM_BYTES 1, HAS_TLAST 1, HAS_TKEEP 0";
begin
    core : entity work.snbl_core
        port map (CLK_I=>CLK_I,RST_I=>RST_I,TIME_I=>TIME_I,
            PERMIT_I=>'0',QUIESCENT_I=>'0',CONFIG_TRUST_I=>'0',
            PAD_IN_I=>(others=>'0'),PAD_OUT_O=>open,PAD_OE_O=>open,
            S_TDATA_I=>S_TDATA_I,S_TKEEP_I=>S_TKEEP_I,S_TVALID_I=>S_TVALID_I,
            S_TLAST_I=>S_TLAST_I,S_TREADY_O=>S_TREADY_O,
            M_TDATA_O=>M_TDATA_O,M_TVALID_O=>M_TVALID_O,M_TLAST_O=>M_TLAST_O,
            M_TREADY_I=>M_TREADY_I,M_TIME_O=>M_TIME_O,M_TIME_VALID_O=>M_TIME_VALID_O,
            ARMED_O=>open,MANUAL_O=>open,MAP_TRUSTED_O=>open,
            RX_FAULT_O=>open,RX_SESSION_STOPPED_O=>open,FIFO_LEVEL_O=>open);
end architecture;
