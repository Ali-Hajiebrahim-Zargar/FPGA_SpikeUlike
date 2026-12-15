library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.waveform_ddr_pkg.all;

-- Board-facing control plane. One complete command is buffered and validated
-- before touching any DAC, descriptor or memory. Shared command arbitration
-- does not serialize the four independent DAC playback engines.
entity phase2_dac_board is
    port (
        CLK_I : in std_logic;
        RST_I : in std_logic;
        GLOBAL_TIME_I : in std_logic_vector(63 downto 0);
        M_AXI_ARID : out std_logic_vector(0 downto 0);
        M_AXI_ARADDR : out std_logic_vector(31 downto 0);
        M_AXI_ARLEN : out std_logic_vector(7 downto 0);
        M_AXI_ARSIZE : out std_logic_vector(2 downto 0);
        M_AXI_ARBURST : out std_logic_vector(1 downto 0);
        M_AXI_ARLOCK : out std_logic;
        M_AXI_ARCACHE : out std_logic_vector(3 downto 0);
        M_AXI_ARPROT : out std_logic_vector(2 downto 0);
        M_AXI_ARQOS : out std_logic_vector(3 downto 0);
        M_AXI_ARVALID : out std_logic;
        M_AXI_ARREADY : in std_logic;
        M_AXI_RID : in std_logic_vector(0 downto 0);
        M_AXI_RDATA : in std_logic_vector(127 downto 0);
        M_AXI_RRESP : in std_logic_vector(1 downto 0);
        M_AXI_RLAST : in std_logic;
        M_AXI_RVALID : in std_logic;
        M_AXI_RREADY : out std_logic;
        S_DAC1_TDATA : in std_logic_vector(7 downto 0);
        S_DAC1_TKEEP : in std_logic_vector(0 downto 0);
        S_DAC1_TVALID : in std_logic;
        S_DAC1_TREADY : out std_logic;
        S_DAC1_TLAST : in std_logic;
        M_DAC1_TDATA : out std_logic_vector(7 downto 0);
        M_DAC1_TVALID : out std_logic;
        M_DAC1_TREADY : in std_logic;
        M_DAC1_TLAST : out std_logic;
        M_DAC1_TIME : out std_logic_vector(63 downto 0);
        M_DAC1_TIME_VALID : out std_logic;
        DAC1_SYNC_N_O : out std_logic;
        DAC1_SCLK_O : out std_logic;
        DAC1_DIN_O : out std_logic;
        DAC1_LDAC_N_O : out std_logic;
        DAC1_CLR_N_O : out std_logic;
        DAC1_ACTIVE_O : out std_logic_vector(7 downto 0);
        S_DAC2_TDATA : in std_logic_vector(7 downto 0);
        S_DAC2_TKEEP : in std_logic_vector(0 downto 0);
        S_DAC2_TVALID : in std_logic;
        S_DAC2_TREADY : out std_logic;
        S_DAC2_TLAST : in std_logic;
        M_DAC2_TDATA : out std_logic_vector(7 downto 0);
        M_DAC2_TVALID : out std_logic;
        M_DAC2_TREADY : in std_logic;
        M_DAC2_TLAST : out std_logic;
        M_DAC2_TIME : out std_logic_vector(63 downto 0);
        M_DAC2_TIME_VALID : out std_logic;
        DAC2_SYNC_N_O : out std_logic;
        DAC2_SCLK_O : out std_logic;
        DAC2_DIN_O : out std_logic;
        DAC2_LDAC_N_O : out std_logic;
        DAC2_CLR_N_O : out std_logic;
        DAC2_ACTIVE_O : out std_logic_vector(7 downto 0);
        S_DAC3_TDATA : in std_logic_vector(7 downto 0);
        S_DAC3_TKEEP : in std_logic_vector(0 downto 0);
        S_DAC3_TVALID : in std_logic;
        S_DAC3_TREADY : out std_logic;
        S_DAC3_TLAST : in std_logic;
        M_DAC3_TDATA : out std_logic_vector(7 downto 0);
        M_DAC3_TVALID : out std_logic;
        M_DAC3_TREADY : in std_logic;
        M_DAC3_TLAST : out std_logic;
        M_DAC3_TIME : out std_logic_vector(63 downto 0);
        M_DAC3_TIME_VALID : out std_logic;
        DAC3_SYNC_N_O : out std_logic;
        DAC3_SCLK_O : out std_logic;
        DAC3_DIN_O : out std_logic;
        DAC3_LDAC_N_O : out std_logic;
        DAC3_CLR_N_O : out std_logic;
        DAC3_ACTIVE_O : out std_logic_vector(7 downto 0);
        S_DAC4_TDATA : in std_logic_vector(7 downto 0);
        S_DAC4_TKEEP : in std_logic_vector(0 downto 0);
        S_DAC4_TVALID : in std_logic;
        S_DAC4_TREADY : out std_logic;
        S_DAC4_TLAST : in std_logic;
        M_DAC4_TDATA : out std_logic_vector(7 downto 0);
        M_DAC4_TVALID : out std_logic;
        M_DAC4_TREADY : in std_logic;
        M_DAC4_TLAST : out std_logic;
        M_DAC4_TIME : out std_logic_vector(63 downto 0);
        M_DAC4_TIME_VALID : out std_logic;
        DAC4_SYNC_N_O : out std_logic;
        DAC4_SCLK_O : out std_logic;
        DAC4_DIN_O : out std_logic;
        DAC4_LDAC_N_O : out std_logic;
        DAC4_CLR_N_O : out std_logic;
        DAC4_ACTIVE_O : out std_logic_vector(7 downto 0)
    );
end entity;

architecture rtl of phase2_dac_board is
    attribute X_INTERFACE_INFO : string;
    attribute X_INTERFACE_PARAMETER : string;

    attribute X_INTERFACE_INFO of CLK_I : signal is
        "xilinx.com:signal:clock:1.0 CLK_I CLK";

    attribute X_INTERFACE_PARAMETER of CLK_I : signal is
        "XIL_INTERFACENAME CLK_I, ASSOCIATED_BUSIF M_AXI, ASSOCIATED_RESET RST_I, FREQ_HZ 100000000";

    attribute X_INTERFACE_INFO of RST_I : signal is
        "xilinx.com:signal:reset:1.0 RST_I RST";

    attribute X_INTERFACE_PARAMETER of RST_I : signal is
        "XIL_INTERFACENAME RST_I, POLARITY ACTIVE_HIGH";

    attribute X_INTERFACE_PARAMETER of M_AXI_ARADDR : signal is
        "XIL_INTERFACENAME M_AXI, PROTOCOL AXI4, READ_WRITE_MODE READ_ONLY, ADDR_WIDTH 32, DATA_WIDTH 128, ID_WIDTH 1, FREQ_HZ 100000000, MAX_BURST_LENGTH 16, NUM_READ_OUTSTANDING 1, HAS_BURST 1, HAS_LOCK 1, HAS_CACHE 1, HAS_PROT 1, HAS_QOS 1, HAS_REGION 0, HAS_RRESP 1";

    attribute X_INTERFACE_INFO of M_AXI_ARID : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI ARID";

    attribute X_INTERFACE_INFO of M_AXI_ARADDR : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI ARADDR";

    attribute X_INTERFACE_INFO of M_AXI_ARLEN : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI ARLEN";

    attribute X_INTERFACE_INFO of M_AXI_ARSIZE : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI ARSIZE";

    attribute X_INTERFACE_INFO of M_AXI_ARBURST : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI ARBURST";

    attribute X_INTERFACE_INFO of M_AXI_ARLOCK : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI ARLOCK";

    attribute X_INTERFACE_INFO of M_AXI_ARCACHE : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI ARCACHE";

    attribute X_INTERFACE_INFO of M_AXI_ARPROT : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI ARPROT";

    attribute X_INTERFACE_INFO of M_AXI_ARQOS : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI ARQOS";

    attribute X_INTERFACE_INFO of M_AXI_ARVALID : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI ARVALID";

    attribute X_INTERFACE_INFO of M_AXI_ARREADY : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI ARREADY";

    attribute X_INTERFACE_INFO of M_AXI_RID : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI RID";

    attribute X_INTERFACE_INFO of M_AXI_RDATA : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI RDATA";

    attribute X_INTERFACE_INFO of M_AXI_RRESP : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI RRESP";

    attribute X_INTERFACE_INFO of M_AXI_RLAST : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI RLAST";

    attribute X_INTERFACE_INFO of M_AXI_RVALID : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI RVALID";

    attribute X_INTERFACE_INFO of M_AXI_RREADY : signal is
        "xilinx.com:interface:aximm:1.0 M_AXI RREADY";


    signal load_channel_s : std_logic_vector(4 downto 0);
    signal ddr_underflow, underflow_sticky : std_logic_vector(31 downto 0) := (others => '0');
    signal overrun_sticky : std_logic_vector(3 downto 0) := (others => '0');
    signal load_ready : std_logic;
    signal load_done : std_logic;
    signal load_error : std_logic_vector(2 downto 0);
    signal stop_ready : std_logic_vector(31 downto 0);
    signal stop_done : std_logic_vector(31 downto 0);
    signal stop_busy : std_logic_vector(31 downto 0);
    signal f_mode_ready : std_logic_vector(31 downto 0);
    signal f_mode_done : std_logic_vector(31 downto 0);
    signal f_source_ddr : std_logic_vector(31 downto 0);
    signal f_valid : std_logic_vector(31 downto 0);
    signal f_armed : std_logic_vector(31 downto 0);
    signal f_active : std_logic_vector(31 downto 0);
    signal f_sync : std_logic_vector(3 downto 0);
    signal f_sclk : std_logic_vector(3 downto 0);
    signal f_din : std_logic_vector(3 downto 0);
    signal f_ldac : std_logic_vector(3 downto 0);
    signal f_overrun : std_logic_vector(3 downto 0);
    signal p_load_ready : std_logic_vector(31 downto 0);
    signal p_load_done : std_logic_vector(31 downto 0);
    signal p_load_error : std_logic_vector(31 downto 0);
    signal p_total : std_logic_vector(1023 downto 0);
    signal p_applied : std_logic_vector(1023 downto 0);
    signal p_remaining : std_logic_vector(1023 downto 0);
    signal p_running : std_logic_vector(31 downto 0);
    signal p_finished : std_logic_vector(31 downto 0);
    signal p_stopped : std_logic_vector(31 downto 0);
    signal a_fault : std_logic_vector(31 downto 0);
    signal a_cmd_ready : std_logic;
    signal a_rsp_valid : std_logic;
    signal a_rsp_status : std_logic_vector(1 downto 0);
    signal a_rsp_rejected : std_logic_vector(31 downto 0);
    signal last_applied_time_o : std_logic_vector(2047 downto 0);
    signal last_applied_valid_o : std_logic_vector(31 downto 0);
    subtype mask_t is std_logic_vector(31 downto 0);
    type bytes_t is array (0 to 255) of std_logic_vector(7 downto 0);
    type reply_t is array (0 to 19) of std_logic_vector(7 downto 0);
    type state_t is (IDLE, RX, CHECK_CMD, STOP_SEND, STOP_WAIT,
        MODE_SEND, MODE_WAIT, BRAM_BEGIN_ST, BRAM_WRITE_ST,
        LOAD_SEND, LOAD_WAIT, PROGRESS_WAIT, ARM_ST, ARM_SETTLE,
        START_SEND, START_WAIT, LEGACY_START_ST, REPLY_ST, TX);
    signal state : state_t := IDLE;
    signal buf : bytes_t;
    signal reply : reply_t;
    signal rx_n : natural range 0 to 256 := 0;
    signal rx_bad : std_logic := '0';
    signal tx_i : natural range 0 to 19 := 0;
    signal bank_r : natural range 0 to 3 := 0;
    signal ch_r : natural range 0 to 31 := 0;
    signal op_r, token_r, arg_r, status_r, flags_r : std_logic_vector(7 downto 0) := (others => '0');
    signal period_r, addr_r, count_r : std_logic_vector(31 downto 0) := (others => '0');
    signal mask_r, pending_r, wait_r, loop_mask : mask_t := (others => '0');
    signal target_ddr, replace_load : std_logic := '0';
    signal bram_i : natural range 0 to 124 := 0;
    signal bram_n : natural range 1 to 125 := 1;
    signal reply_time : std_logic_vector(63 downto 0) := (others => '0');
    signal reply_time_valid : std_logic := '0';
    signal rx_data : std_logic_vector(31 downto 0);
    signal rx_valid, rx_keep, rx_last, rx_ready, tx_ready : std_logic_vector(3 downto 0);
    signal init_done, init_error, init_start, init_busy, init_spi_busy,
        init_spi_done, init_sync, init_sclk, init_din, init_ldac, init_clr : std_logic_vector(3 downto 0);
    signal init_frame : std_logic_vector(127 downto 0);
    signal resetn : std_logic;
    signal load_req, start_req : std_logic;
    signal stop_req, mode_req, mode_ddr : mask_t;
    signal bram_wr, bram_begin, arm_req, legacy_start : std_logic_vector(3 downto 0);
    signal local_channels : std_logic_vector(11 downto 0);
    signal bram_addr : std_logic_vector(27 downto 0);
    signal bram_data : std_logic_vector(63 downto 0);
    signal arm_flags, arm_count : std_logic_vector(31 downto 0);
    signal arm_period : std_logic_vector(127 downto 0);
    function onehot(ch : natural) return mask_t is
        variable r : mask_t := (others => '0');
    begin r(ch) := '1'; return r; end;
    function bankmask(b : natural; m : std_logic_vector(7 downto 0)) return mask_t is
        variable r : mask_t := (others => '0');
    begin r(8*b+7 downto 8*b) := m; return r; end;
begin
    resetn <= not RST_I;
    load_channel_s <= std_logic_vector(to_unsigned(ch_r,5));
    load_req <= '1' when state = LOAD_SEND and p_load_ready(ch_r) = '1' else '0';
    start_req <= '1' when state = START_SEND else '0';
    stop_req <= pending_r when state = STOP_SEND else (others => '0');
    mode_req <= onehot(ch_r) when state = MODE_SEND else (others => '0');
    mode_ddr <= (others => target_ddr);

    bank_controls : for b in 0 to 3 generate
        rx_ready(b) <= '1' when state = RX and bank_r = b and RST_I = '0' else '0';
        bram_wr(b) <= '1' when state = BRAM_WRITE_ST and bank_r = b else '0';
        bram_begin(b) <= '1' when state = BRAM_BEGIN_ST and bank_r = b else '0';
        arm_req(b) <= '1' when state = ARM_ST and bank_r = b else '0';
        legacy_start(b) <= '1' when state = LEGACY_START_ST and bank_r = b else '0';
        local_channels(3*b+2 downto 3*b) <= std_logic_vector(to_unsigned(ch_r mod 8,3));
        bram_addr(7*b+6 downto 7*b) <= std_logic_vector(to_unsigned(bram_i,7));
        bram_data(16*b+15 downto 16*b) <= buf(6+2*bram_i) & buf(7+2*bram_i);
        arm_flags(8*b+7 downto 8*b) <= x"02" when target_ddr = '1' else flags_r;
        arm_count(8*b+7 downto 8*b) <= x"01" when target_ddr = '1' else std_logic_vector(to_unsigned(bram_n,8));
        arm_period(32*b+31 downto 32*b) <= period_r;
        init : entity work.dac8568_init_controller
            port map (CLK_I=>CLK_I, RESETN_I=>resetn,
              SPI_BUSY_I=>init_spi_busy(b), SPI_DONE_I=>init_spi_done(b),
              SPI_START_O=>init_start(b), SPI_FRAME_O=>init_frame(32*b+31 downto 32*b),
              INIT_BUSY_O=>init_busy(b), INIT_DONE_O=>init_done(b), INIT_ERROR_O=>init_error(b),
              DAC_LDAC_N_O=>init_ldac(b), DAC_CLR_N_O=>init_clr(b));
        init_spi : entity work.dac8568_spi_master
            port map (CLK_I=>CLK_I, RESETN_I=>resetn,
              START_I=>init_start(b), FRAME_I=>init_frame(32*b+31 downto 32*b),
              BUSY_O=>init_spi_busy(b), DONE_O=>init_spi_done(b),
              DAC_SYNC_N_O=>init_sync(b), DAC_SCLK_O=>init_sclk(b), DAC_DIN_O=>init_din(b));
    end generate;

    rx_data(7 downto 0) <= S_DAC1_TDATA;
    rx_keep(0) <= S_DAC1_TKEEP(0);
    rx_valid(0) <= S_DAC1_TVALID;
    rx_last(0) <= S_DAC1_TLAST;
    S_DAC1_TREADY <= rx_ready(0);
    tx_ready(0) <= M_DAC1_TREADY;
    M_DAC1_TDATA <= reply(tx_i);
    M_DAC1_TVALID <= '1' when state = TX and bank_r = 0 and RST_I = '0' else '0';
    M_DAC1_TLAST <= '1' when state = TX and bank_r = 0 and tx_i = 19 else '0';
    M_DAC1_TIME <= reply_time;
    M_DAC1_TIME_VALID <= reply_time_valid;
    DAC1_SYNC_N_O <= init_sync(0) when init_done(0) = '0' else f_sync(0);
    DAC1_SCLK_O <= init_sclk(0) when init_done(0) = '0' else f_sclk(0);
    DAC1_DIN_O <= init_din(0) when init_done(0) = '0' else f_din(0);
    DAC1_LDAC_N_O <= init_ldac(0) when init_done(0) = '0' else f_ldac(0);
    DAC1_CLR_N_O <= init_clr(0);
    DAC1_ACTIVE_O <= f_active(7 downto 0);

    rx_data(15 downto 8) <= S_DAC2_TDATA;
    rx_keep(1) <= S_DAC2_TKEEP(0);
    rx_valid(1) <= S_DAC2_TVALID;
    rx_last(1) <= S_DAC2_TLAST;
    S_DAC2_TREADY <= rx_ready(1);
    tx_ready(1) <= M_DAC2_TREADY;
    M_DAC2_TDATA <= reply(tx_i);
    M_DAC2_TVALID <= '1' when state = TX and bank_r = 1 and RST_I = '0' else '0';
    M_DAC2_TLAST <= '1' when state = TX and bank_r = 1 and tx_i = 19 else '0';
    M_DAC2_TIME <= reply_time;
    M_DAC2_TIME_VALID <= reply_time_valid;
    DAC2_SYNC_N_O <= init_sync(1) when init_done(1) = '0' else f_sync(1);
    DAC2_SCLK_O <= init_sclk(1) when init_done(1) = '0' else f_sclk(1);
    DAC2_DIN_O <= init_din(1) when init_done(1) = '0' else f_din(1);
    DAC2_LDAC_N_O <= init_ldac(1) when init_done(1) = '0' else f_ldac(1);
    DAC2_CLR_N_O <= init_clr(1);
    DAC2_ACTIVE_O <= f_active(15 downto 8);

    rx_data(23 downto 16) <= S_DAC3_TDATA;
    rx_keep(2) <= S_DAC3_TKEEP(0);
    rx_valid(2) <= S_DAC3_TVALID;
    rx_last(2) <= S_DAC3_TLAST;
    S_DAC3_TREADY <= rx_ready(2);
    tx_ready(2) <= M_DAC3_TREADY;
    M_DAC3_TDATA <= reply(tx_i);
    M_DAC3_TVALID <= '1' when state = TX and bank_r = 2 and RST_I = '0' else '0';
    M_DAC3_TLAST <= '1' when state = TX and bank_r = 2 and tx_i = 19 else '0';
    M_DAC3_TIME <= reply_time;
    M_DAC3_TIME_VALID <= reply_time_valid;
    DAC3_SYNC_N_O <= init_sync(2) when init_done(2) = '0' else f_sync(2);
    DAC3_SCLK_O <= init_sclk(2) when init_done(2) = '0' else f_sclk(2);
    DAC3_DIN_O <= init_din(2) when init_done(2) = '0' else f_din(2);
    DAC3_LDAC_N_O <= init_ldac(2) when init_done(2) = '0' else f_ldac(2);
    DAC3_CLR_N_O <= init_clr(2);
    DAC3_ACTIVE_O <= f_active(23 downto 16);

    rx_data(31 downto 24) <= S_DAC4_TDATA;
    rx_keep(3) <= S_DAC4_TKEEP(0);
    rx_valid(3) <= S_DAC4_TVALID;
    rx_last(3) <= S_DAC4_TLAST;
    S_DAC4_TREADY <= rx_ready(3);
    tx_ready(3) <= M_DAC4_TREADY;
    M_DAC4_TDATA <= reply(tx_i);
    M_DAC4_TVALID <= '1' when state = TX and bank_r = 3 and RST_I = '0' else '0';
    M_DAC4_TLAST <= '1' when state = TX and bank_r = 3 and tx_i = 19 else '0';
    M_DAC4_TIME <= reply_time;
    M_DAC4_TIME_VALID <= reply_time_valid;
    DAC4_SYNC_N_O <= init_sync(3) when init_done(3) = '0' else f_sync(3);
    DAC4_SCLK_O <= init_sclk(3) when init_done(3) = '0' else f_sclk(3);
    DAC4_DIN_O <= init_din(3) when init_done(3) = '0' else f_din(3);
    DAC4_LDAC_N_O <= init_ldac(3) when init_done(3) = '0' else f_ldac(3);
    DAC4_CLR_N_O <= init_clr(3);
    DAC4_ACTIVE_O <= f_active(31 downto 24);

    playback : entity work.waveform_dac_subsystem_phase2
        port map (
            clk => CLK_I,
            rst => RST_I,
            load_channel => load_channel_s,
            load_addr => addr_r,
            load_samples => count_r,
            load_valid => load_req,
            load_ready => load_ready,
            load_done => load_done,
            load_error => load_error,
            reuse_safe => (others => '1'),
            M_AXI_ARID => M_AXI_ARID,
            M_AXI_ARADDR => M_AXI_ARADDR,
            M_AXI_ARLEN => M_AXI_ARLEN,
            M_AXI_ARSIZE => M_AXI_ARSIZE,
            M_AXI_ARBURST => M_AXI_ARBURST,
            M_AXI_ARLOCK => M_AXI_ARLOCK,
            M_AXI_ARCACHE => M_AXI_ARCACHE,
            M_AXI_ARPROT => M_AXI_ARPROT,
            M_AXI_ARQOS => M_AXI_ARQOS,
            M_AXI_ARVALID => M_AXI_ARVALID,
            M_AXI_ARREADY => M_AXI_ARREADY,
            M_AXI_RID => M_AXI_RID,
            M_AXI_RDATA => M_AXI_RDATA,
            M_AXI_RRESP => M_AXI_RRESP,
            M_AXI_RLAST => M_AXI_RLAST,
            M_AXI_RVALID => M_AXI_RVALID,
            M_AXI_RREADY => M_AXI_RREADY,
            pop_channels => open,
            pop_valid => open,
            pop_ready => open,
            out_channels => open,
            out_data => open,
            out_valid => open,
            out_ready => open,
            clear_channels => open,
            clear_valid => open,
            clear_ready => open,
            levels => open,
            empty_flags => open,
            dut_full_o => open,
            enabled => open,
            addresses => open,
            remaining => open,
            dut_desc_base_o => open,
            dut_desc_total_o => open,
            finished => open,
            channel_error => open,
            owner_valid => open,
            owner_channel => open,
            reader_busy => open,
            protocol_error => open,
            unpacker_error => open,
            stop_request => stop_req,
            stop_ready => stop_ready,
            stop_busy => stop_busy,
            stop_done => stop_done,
            dac_request => open,
            dac_safe => open,
            fetch_admit => open,
            stop_pending => open,
            sample_want => open,
            sample_data => open,
            sample_valid => open,
            sample_take => open,
            dac_idle => open,
            sample_error => open,
            bank_enable => init_done,
            four_playback_wr_en => bram_wr,
            four_playback_wr_channel => local_channels,
            four_playback_wr_addr => bram_addr,
            four_playback_wr_data => bram_data,
            four_playback_load_begin => bram_begin,
            f_load => arm_req,
            four_playback_load_ch => local_channels,
            four_playback_load_flags => arm_flags,
            four_playback_load_count => arm_count,
            four_playback_load_period => arm_period,
            f_start => open,
            a_sched_mask => open,
            four_playback_stop_valid => (others => '0'),
            four_playback_stop_mask => (others => '0'),
            four_playback_stop_channel_valid => (others => '0'),
            four_playback_stop_channel => (others => '0'),
            f_mode_valid => mode_req,
            four_playback_mode_ddr => mode_ddr,
            f_mode_safe => open,
            f_mode_ready => f_mode_ready,
            f_mode_done => f_mode_done,
            f_source_ddr => f_source_ddr,
            f_sched_idle => open,
            f_bank_idle => open,
            f_valid => f_valid,
            f_armed => f_armed,
            f_active => f_active,
            f_sched_busy => open,
            f_overrun => f_overrun,
            f_sync => f_sync,
            f_sclk => f_sclk,
            f_din => f_din,
            f_ldac => f_ldac,
            f_spi_start => open,
            f_spi_busy => open,
            f_frame_control => open,
            f_frame_address => open,
            f_frame_feature => open,
            f_frame_data => open,
            f_frame_word => open,
            f_sample_accepted => open,
            f_sample_applied => open,
            p_load_total => open,
            p_load_valid => open,
            p_load_ready => p_load_ready,
            p_load_done => p_load_done,
            p_load_error => p_load_error,
            p_start_valid => open,
            p_start_ready => open,
            p_admit => open,
            p_total => p_total,
            p_accepted => open,
            p_applied => p_applied,
            p_remaining => p_remaining,
            p_inflight => open,
            p_armed => open,
            p_running => p_running,
            p_stopping => open,
            p_stopped => p_stopped,
            p_finished => p_finished,
            p_finished_pulse => open,
            p_error => open,
            a_cmd_valid => start_req,
            a_cmd_ready => a_cmd_ready,
            a_cmd_mask => mask_r,
            a_descriptor_valid => open,
            atomic_start_sched_armed_i => (others => '0'),
            a_fault => a_fault,
            a_eligible => open,
            a_rsp_valid => a_rsp_valid,
            atomic_start_rsp_ready_i => '1',
            a_rsp_status => a_rsp_status,
            a_rsp_mask => open,
            a_rsp_rejected => a_rsp_rejected,
            legacy_start_valid_i => legacy_start,
            legacy_start_mask_i => mask_r,
            global_time_i => GLOBAL_TIME_I,
            last_applied_time_o => last_applied_time_o,
            last_applied_valid_o => last_applied_valid_o,
            loop_enable_i => loop_mask,
            ddr_underflow_o => ddr_underflow
        );

    control : process(CLK_I)
        variable op : natural range 0 to 255;
        variable ch : natural range 0 to 31;
        variable m, left, waiting : mask_t;
        variable period_v, address_v, count_v : std_logic_vector(31 downto 0);
        variable n : natural;
    begin
        if rising_edge(CLK_I) then
            if RST_I = '1' then
                state <= IDLE; rx_n <= 0; rx_bad <= '0'; tx_i <= 0;
                loop_mask <= (others => '0'); pending_r <= (others => '0');
                wait_r <= (others => '0'); status_r <= (others => '0');
                bank_r <= 0; ch_r <= 0;
                underflow_sticky <= (others => '0'); overrun_sticky <= (others => '0');
            else
                underflow_sticky <= underflow_sticky or ddr_underflow;
                overrun_sticky <= overrun_sticky or f_overrun;
                if state = ARM_ST then
                    underflow_sticky(ch_r) <= '0';
                    overrun_sticky(bank_r) <= '0';
                end if;
                case state is
                    when IDLE =>
                        rx_n <= 0; rx_bad <= '0';
                        -- The router supplies only one target stream at a time.
                        for b in 3 downto 0 loop
                            if rx_valid(b) = '1' then bank_r <= b; state <= RX; end if;
                        end loop;
                    when RX =>
                        if rx_valid(bank_r) = '1' then
                            if rx_n < 256 then
                                buf(rx_n) <= rx_data(8*bank_r+7 downto 8*bank_r);
                                rx_n <= rx_n+1;
                            else rx_bad <= '1'; end if;
                            if rx_keep(bank_r) /= '1' then rx_bad <= '1'; end if;
                            if rx_last(bank_r) = '1' then state <= CHECK_CMD; end if;
                        end if;
                    when CHECK_CMD =>
                        op := to_integer(unsigned(buf(0)));
                        op_r <= buf(0); token_r <= x"00"; arg_r <= x"00";
                        status_r <= x"01"; state <= REPLY_ST;
                        ch_r <= 8*bank_r; replace_load <= '0';
                        if rx_n >= 3 and op >= 32 and op <= 35 then
                            token_r <= buf(2); arg_r <= buf(1);
                        end if;
                        if rx_bad = '0' and init_done(bank_r) = '1' and init_error(bank_r) = '0' then
                            if op <= 7 and rx_n >= 8 and rx_n <= 256 and (rx_n-6) mod 2 = 0 then
                                period_v := buf(2)&buf(3)&buf(4)&buf(5);
                                n := (rx_n-6)/2;
                                ch := 8*bank_r+op;
                                if period_v /= x"00000000" and buf(1)(7 downto 3) = "00000" and
                                   buf(1)(1 downto 0) /= "11" and a_fault(ch) = '0' then
                                    ch_r <= ch; arg_r <= buf(0); flags_r <= buf(1);
                                    period_r <= period_v; bram_n <= n; bram_i <= 0;
                                    target_ddr <= '0'; replace_load <= '1';
                                    pending_r <= onehot(ch); wait_r <= onehot(ch); state <= STOP_SEND;
                                end if;
                            elsif op = 32 and rx_n = 16 and unsigned(buf(1)) < 8 then
                                -- 20 ch token flags period32 address32 samples32 (BE)
                                ch := 8*bank_r+to_integer(unsigned(buf(1)));
                                period_v := buf(4)&buf(5)&buf(6)&buf(7);
                                address_v := buf(8)&buf(9)&buf(10)&buf(11);
                                count_v := buf(12)&buf(13)&buf(14)&buf(15);
                                if unsigned(period_v) >= 160 and buf(3)(7 downto 1) = "0000000" and
                                   wf_descriptor_valid(unsigned(address_v),unsigned(count_v)) and a_fault(ch) = '0' then
                                    ch_r <= ch; flags_r <= buf(3); period_r <= period_v;
                                    addr_r <= address_v; count_r <= count_v;
                                    target_ddr <= '1'; replace_load <= '1';
                                    pending_r <= onehot(ch); wait_r <= onehot(ch); state <= STOP_SEND;
                                end if;
                            elsif (op = 33 or op = 16) and ((op = 33 and rx_n = 3) or (op = 16 and rx_n = 2)) then
                                m := bankmask(bank_r,buf(1)); mask_r <= m; arg_r <= buf(1);
                                if m /= x"00000000" then
                                    if op = 33 then state <= START_SEND;
                                    elsif (m and f_source_ddr) = x"00000000" and
                                          (m and f_valid) = m then state <= LEGACY_START_ST;
                                    else status_r <= x"02"; end if;
                                end if;
                            elsif op = 34 and rx_n = 3 and unsigned(buf(1)) < 8 then
                                ch_r <= 8*bank_r+to_integer(unsigned(buf(1))); status_r <= x"00";
                            elsif (op >= 8 and op <= 15 and rx_n = 1) or
                                  (op = 17 and rx_n = 2) or (op = 35 and rx_n = 3) then
                                if op >= 8 and op <= 15 then
                                    ch := 8*bank_r+op-8; ch_r <= ch; m := onehot(ch);
                                    arg_r <= std_logic_vector(to_unsigned(2**(op-8),8));
                                else m := bankmask(bank_r,buf(1)); arg_r <= buf(1); end if;
                                if m /= x"00000000" then
                                    pending_r <= m; wait_r <= m; state <= STOP_SEND;
                                end if;
                            end if;
                        elsif init_done(bank_r) = '0' then status_r <= x"03";
                        end if;
                    when STOP_SEND =>
                        left := pending_r and not stop_ready;
                        pending_r <= left;
                        wait_r <= wait_r and not stop_done;
                        if left = x"00000000" then state <= STOP_WAIT; end if;
                    when STOP_WAIT =>
                        waiting := wait_r and not stop_done;
                        wait_r <= waiting;
                        if waiting = x"00000000" then
                            if replace_load = '1' then state <= MODE_SEND;
                            else status_r <= x"00"; state <= REPLY_ST; end if;
                        end if;
                    when MODE_SEND =>
                        if f_mode_ready(ch_r) = '1' then state <= MODE_WAIT; end if;
                    when MODE_WAIT =>
                        if f_mode_done(ch_r) = '1' then
                            if target_ddr = '1' then
                                loop_mask(ch_r) <= flags_r(0); state <= LOAD_SEND;
                            else loop_mask(ch_r) <= '0'; state <= BRAM_BEGIN_ST; end if;
                        end if;
                    when BRAM_BEGIN_ST => state <= BRAM_WRITE_ST;
                    when BRAM_WRITE_ST =>
                        if bram_i+1 = bram_n then state <= ARM_ST;
                        else bram_i <= bram_i+1; end if;
                    when LOAD_SEND =>
                        if p_load_ready(ch_r) = '0' then status_r <= x"04"; state <= REPLY_ST;
                        elsif load_ready = '1' then state <= LOAD_WAIT; end if;
                    when LOAD_WAIT =>
                        if load_done = '1' then
                            if load_error = "000" then state <= PROGRESS_WAIT;
                            else status_r <= x"04"; state <= REPLY_ST; end if;
                        end if;
                    when PROGRESS_WAIT =>
                        if p_load_done(ch_r) = '1' then state <= ARM_ST;
                        elsif p_load_error(ch_r) = '1' then status_r <= x"04"; state <= REPLY_ST; end if;
                    when ARM_ST => state <= ARM_SETTLE;
                    when ARM_SETTLE =>
                        if f_valid(ch_r) = '1' and (target_ddr = '0' or f_armed(ch_r) = '1') then
                            status_r <= x"00";
                        else status_r <= x"04"; end if;
                        state <= REPLY_ST;
                    when START_SEND =>
                        if a_cmd_ready = '1' then state <= START_WAIT; end if;
                    when START_WAIT =>
                        if a_rsp_valid = '1' then
                            if a_rsp_status = "00" then status_r <= x"00"; else status_r <= x"02"; end if;
                            state <= REPLY_ST;
                        end if;
                    when LEGACY_START_ST => status_r <= x"00"; state <= REPLY_ST;
                    when REPLY_ST =>
                        reply(0) <= op_r or x"80";
                        reply(1) <= token_r; reply(2) <= status_r; reply(3) <= arg_r;
                        reply(4) <= last_applied_valid_o(ch_r) & a_fault(ch_r) &
                                    p_stopped(ch_r) & p_finished(ch_r) & p_running(ch_r) &
                                    f_armed(ch_r) & loop_mask(ch_r) & f_source_ddr(ch_r);
                        reply(5) <= "000000" & underflow_sticky(ch_r) & overrun_sticky(bank_r);
                        reply(6) <= x"00"; reply(7) <= x"00";
                        for i in 0 to 3 loop
                            reply(8+i) <= p_total(32*ch_r+31-8*i downto 32*ch_r+24-8*i);
                            reply(12+i) <= p_applied(32*ch_r+31-8*i downto 32*ch_r+24-8*i);
                            reply(16+i) <= p_remaining(32*ch_r+31-8*i downto 32*ch_r+24-8*i);
                        end loop;
                        reply_time <= last_applied_time_o(64*ch_r+63 downto 64*ch_r);
                        if op_r = x"22" then reply_time_valid <= last_applied_valid_o(ch_r); else reply_time_valid <= '0'; end if;
                        tx_i <= 0; state <= TX;
                    when TX =>
                        if tx_ready(bank_r) = '1' then
                            if tx_i = 19 then state <= IDLE;
                            else tx_i <= tx_i+1; end if;
                        end if;
                end case;
            end if;
        end if;
    end process;
end architecture;
