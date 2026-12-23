library ieee;
use ieee.std_logic_1164.all;

-- Physical engineering candidate, owner-approved wiring assumption.
-- Only permit drive after successful ASIC programming; busy/error/reset revoke.
-- Host must stop ASIC traffic before remap/arm, and explicitly supply the
-- actual programmed mask via CONFIG_TAXEL_MAP. Spacer observation alone
-- is not proof of ASIC quiescence. No independent hardware E-stop provided.
-- Outputs are high impedance at reset, before ARM, and on permit loss.
entity snbl_bd_physical is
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
        M_TIME_VALID_O : out std_logic;
        PROGRAM_STATUS_I : in std_logic_vector(31 downto 0);
        SNBL_LAST : in std_logic_vector(3 downto 0);
        SNBL_FIRST_EN : in std_logic;
        SNBL_OBS : in std_logic_vector(3 downto 0);
        SNBL_OBS_EN, SNBL_TE : in std_logic;
        SNBL_FIRST : out std_logic_vector(3 downto 0);
        SNBL_T0, SNBL_T1, SNBL_EXTRA_EN, SNBL_LAST_EN : out std_logic
    );
end entity;

architecture rtl of snbl_bd_physical is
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
    signal pin_in : std_logic_vector(10 downto 0);
    signal pad_out, pad_oe : std_logic_vector(7 downto 0);
    signal permit, quiet, armed : std_logic;
    signal rail_meta, rail_sync : std_logic_vector(7 downto 0) := (others=>'1');
    signal idle_count : natural range 0 to 16 := 0;
    attribute ASYNC_REG : string;
    attribute ASYNC_REG of rail_meta, rail_sync : signal is "TRUE";
begin
    -- PROGRAM_STATUS bits 0 busy, 1 done, 2 success, 3 error,
    -- 4 overflow, 6 bias enabled. Successful marker is not a mask readback.
    permit <= '1' when RST_I='0' and PROGRAM_STATUS_I(6)='1' and
        PROGRAM_STATUS_I(4 downto 0)="00110" else '0';
    pin_in <= SNBL_TE & SNBL_OBS_EN & SNBL_OBS & SNBL_FIRST_EN & SNBL_LAST;
    process(CLK_I)
    begin
        if rising_edge(CLK_I) then
            if RST_I='1' or permit='0' then
                rail_meta<=(others=>'1');rail_sync<=(others=>'1');idle_count<=0;
            else
                rail_meta<=SNBL_OBS & SNBL_LAST;rail_sync<=rail_meta;
                if armed='0' and rail_sync=x"00" then
                    if idle_count<16 then idle_count<=idle_count+1;end if;
                else idle_count<=0;end if;
            end if;
        end if;
    end process;
    quiet <= '1' when permit='1' and armed='0' and idle_count=16 and rail_sync=x"00" else '0';
    -- Per-pad tristate, inferred at external ports. No drive until explicit ARM.
    first_pads : for i in 0 to 3 generate
        SNBL_FIRST(i) <= pad_out(i) when pad_oe(i)='1' else 'Z';
    end generate;
    SNBL_T0 <= pad_out(4) when pad_oe(4)='1' else 'Z';
    SNBL_T1 <= pad_out(5) when pad_oe(5)='1' else 'Z';
    SNBL_EXTRA_EN <= pad_out(6) when pad_oe(6)='1' else 'Z';
    SNBL_LAST_EN <= pad_out(7) when pad_oe(7)='1' else 'Z';
    core : entity work.snbl_core
        port map (CLK_I=>CLK_I,RST_I=>RST_I,TIME_I=>TIME_I,
            PERMIT_I=>permit,QUIESCENT_I=>quiet,CONFIG_TRUST_I=>permit,
            PAD_IN_I=>pin_in,PAD_OUT_O=>pad_out,PAD_OE_O=>pad_oe,
            S_TDATA_I=>S_TDATA_I,S_TKEEP_I=>S_TKEEP_I,S_TVALID_I=>S_TVALID_I,
            S_TLAST_I=>S_TLAST_I,S_TREADY_O=>S_TREADY_O,
            M_TDATA_O=>M_TDATA_O,M_TVALID_O=>M_TVALID_O,M_TLAST_O=>M_TLAST_O,
            M_TREADY_I=>M_TREADY_I,M_TIME_O=>M_TIME_O,M_TIME_VALID_O=>M_TIME_VALID_O,
            ARMED_O=>armed,MANUAL_O=>open,MAP_TRUSTED_O=>open,
            RX_FAULT_O=>open,RX_SESSION_STOPPED_O=>open,FIFO_LEVEL_O=>open);
end architecture;
