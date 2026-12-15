library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity waveform_ddr_subsystem is

    generic (
        G_FIFO_DEPTH : positive := 256
    );

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        -- Descriptor publication.

        LOAD_CHANNEL_I : in std_logic_vector(4 downto 0);
        LOAD_ADDR_I : in std_logic_vector(31 downto 0);
        LOAD_SAMPLES_I : in std_logic_vector(31 downto 0);

        LOAD_VALID_I : in std_logic;
        LOAD_READY_O : out std_logic;
        LOAD_DONE_O : out std_logic;

        LOAD_ERROR_O : out std_logic_vector(2 downto 0);

        -- External lifecycle permission.

        REUSE_SAFE_I : in std_logic_vector(31 downto 0);

        -- Read-only AXI4 master.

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

        -- Four independent DAC read interfaces.

        POP_CHANNELS_I : in std_logic_vector(11 downto 0);
        POP_VALID_I : in std_logic_vector(3 downto 0);
        POP_READY_O : out std_logic_vector(3 downto 0);

        OUT_CHANNELS_O : out std_logic_vector(11 downto 0);
        OUT_DATA_O : out std_logic_vector(63 downto 0);
        OUT_VALID_O : out std_logic_vector(3 downto 0);
        OUT_READY_I : in std_logic_vector(3 downto 0);

        -- FIFO lifecycle interfaces.
        -- Caller must quiesce the selected channel
        -- before requesting a clear.

        CLEAR_CHANNELS_I : in std_logic_vector(11 downto 0);
        CLEAR_VALID_I : in std_logic_vector(3 downto 0);
        CLEAR_READY_O : out std_logic_vector(3 downto 0);

        -- FIFO occupancy and channel metadata.

        LEVELS_O : out std_logic_vector(511 downto 0);

        EMPTY_O : out std_logic_vector(31 downto 0);
        FULL_O : out std_logic_vector(31 downto 0);

        DESC_ENABLE_O : out std_logic_vector(31 downto 0);

        DESC_ADDR_O : out std_logic_vector(1023 downto 0);
        DESC_REMAIN_O : out std_logic_vector(1023 downto 0);
        DESC_BASE_O : out std_logic_vector(1023 downto 0);
        DESC_TOTAL_O : out std_logic_vector(1023 downto 0);

        FETCH_FINISHED_O : out std_logic_vector(31 downto 0);

        CHANNEL_ERROR_O : out std_logic_vector(95 downto 0);

        OWNER_VALID_O : out std_logic;
        OWNER_CHANNEL_O : out std_logic_vector(4 downto 0);

        READER_BUSY_O : out std_logic;

        PROTOCOL_ERROR_O : out std_logic;
        UNPACKER_ERROR_O : out std_logic;

        -- Safe stop controls.
        STOP_MASK_I : in std_logic_vector(31 downto 0)
            := (others => '0');

        FETCH_ADMIT_O : out std_logic_vector(31 downto 0)
            := (others => '0');

        STOP_PENDING_O : out std_logic_vector(31 downto 0)
            := (others => '0');
        LOOP_ENABLE_I : in std_logic_vector(31 downto 0) := (others => '0')
    );

end entity;


architecture rtl of waveform_ddr_subsystem is
    -- Vivado IP Integrator interface metadata.
    -- No functional RTL changes.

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


    signal fetch_admit :
        std_logic_vector(31 downto 0);

    signal enabled :
        std_logic_vector(31 downto 0);

    signal addresses :
        std_logic_vector(1023 downto 0);

    signal remaining :
        std_logic_vector(1023 downto 0);

    signal levels :
        std_logic_vector(511 downto 0);

    signal owner_valid : std_logic;

    signal owner_channel :
        std_logic_vector(4 downto 0);

    signal comp_valid : std_logic;
    signal comp_ready : std_logic;

    signal comp_channel :
        std_logic_vector(4 downto 0);

    signal comp_samples :
        std_logic_vector(7 downto 0);

    signal comp_error :
        std_logic_vector(2 downto 0);

    signal req_addr :
        std_logic_vector(31 downto 0);

    signal req_samples :
        std_logic_vector(31 downto 0);

    signal req_valid : std_logic;
    signal req_ready : std_logic;

    signal reader_done : std_logic;

    signal reader_error :
        std_logic_vector(2 downto 0);

    signal beat_data :
        std_logic_vector(127 downto 0);

    signal beat_count :
        std_logic_vector(3 downto 0);

    signal beat_valid : std_logic;
    signal beat_ready : std_logic;
    signal beat_last : std_logic;

    signal sample_data :
        std_logic_vector(15 downto 0);

    signal sample_valid : std_logic;
    signal sample_ready : std_logic;
    signal sample_last : std_logic;

    signal push_channel :
        std_logic_vector(4 downto 0);

    signal push_data :
        std_logic_vector(15 downto 0);

    signal push_valid : std_logic;
    signal push_ready : std_logic;

    -- Internal FIFO lifecycle status.
    -- No additional memory and no public port changes.

    signal stop_pending_s :
        std_logic_vector(31 downto 0);

    signal empty_s :
        std_logic_vector(31 downto 0);

    signal out_channels_s :
        std_logic_vector(11 downto 0);

    signal out_valid_s :
        std_logic_vector(3 downto 0);

    signal quiescent_s :
        std_logic_vector(31 downto 0);

    signal reuse_safe_s :
        std_logic_vector(31 downto 0);

    signal clear_gate_s :
        std_logic_vector(3 downto 0);

    signal clear_valid_s :
        std_logic_vector(3 downto 0);

    signal clear_ready_s :
        std_logic_vector(3 downto 0);

begin

    DESC_ENABLE_O <= enabled;
    FETCH_ADMIT_O <= fetch_admit;
    DESC_ADDR_O <= addresses;
    DESC_REMAIN_O <= remaining;

    LEVELS_O <= levels;

    OWNER_VALID_O <= owner_valid;
    OWNER_CHANNEL_O <= owner_channel;

    STOP_PENDING_O <= stop_pending_s;
    EMPTY_O <= empty_s;

    OUT_CHANNELS_O <= out_channels_s;
    OUT_VALID_O <= out_valid_s;

    -- DDR-side quiescence is independent of FIFO occupancy.
    -- An owned descriptor remains protected through completion.

    channel_safety : for ch in 0 to 31 generate

        constant C_BANK : natural := ch / 8;

        constant C_LOCAL :
            std_logic_vector(2 downto 0) :=
            std_logic_vector(to_unsigned(ch mod 8,3));

        constant C_GLOBAL :
            std_logic_vector(4 downto 0) :=
            std_logic_vector(to_unsigned(ch,5));

    begin

        quiescent_s(ch) <= '1'
            when RST_I = '0' and
                 enabled(ch) = '0' and
                 stop_pending_s(ch) = '0' and
                 not (
                     owner_valid = '1' and
                     owner_channel = C_GLOBAL
                 )
            else '0';

        -- Reuse requires both an empty logical FIFO and
        -- absence of a registered response for this channel.
        --
        -- A clear request takes priority over publication.
        -- External DAC/allocator permission remains mandatory.

        reuse_safe_s(ch) <= '1'
            when quiescent_s(ch) = '1' and
                 REUSE_SAFE_I(ch) = '1' and
                 empty_s(ch) = '1' and
                 not (
                     out_valid_s(C_BANK) = '1' and
                     out_channels_s(
                         3*C_BANK+2 downto 3*C_BANK
                     ) = C_LOCAL
                 ) and
                 not (
                     CLEAR_VALID_I(C_BANK) = '1' and
                     CLEAR_CHANNELS_I(
                         3*C_BANK+2 downto 3*C_BANK
                     ) = C_LOCAL
                 )
            else '0';

    end generate;

    -- Forward clear only when the selected descriptor is
    -- quiescent. The bank independently protects pending
    -- output responses and blocks same-channel push/pop.
    --
    -- The caller must hold clear valid/channel stable
    -- until the external clear handshake completes.

    bank_safety : for b in 0 to 3 generate

    begin

        clear_gate_s(b) <= quiescent_s(
            8*b + to_integer(
                unsigned(
                    CLEAR_CHANNELS_I(3*b+2 downto 3*b)
                )
            )
        ) when RST_I = '0' else '0';

        clear_valid_s(b) <=
            CLEAR_VALID_I(b) and clear_gate_s(b);

        CLEAR_READY_O(b) <=
            clear_ready_s(b) and clear_gate_s(b);

    end generate;

    manager : entity work.waveform_descriptor_manager

        port map (

            CLK_I => CLK_I,
            RST_I => RST_I,

            LOAD_CHANNEL_I => LOAD_CHANNEL_I,
            LOAD_ADDR_I => LOAD_ADDR_I,
            LOAD_SAMPLES_I => LOAD_SAMPLES_I,

            LOAD_VALID_I => LOAD_VALID_I,
            LOAD_READY_O => LOAD_READY_O,
            LOAD_DONE_O => LOAD_DONE_O,
            LOAD_ERROR_O => LOAD_ERROR_O,

            REUSE_SAFE_I => reuse_safe_s,

            OWNER_VALID_I => owner_valid,
            OWNER_CHANNEL_I => owner_channel,

            COMP_VALID_I => comp_valid,
            COMP_READY_O => comp_ready,

            COMP_CHANNEL_I => comp_channel,
            COMP_SAMPLES_I => comp_samples,
            COMP_ERROR_I => comp_error,

            DESC_ENABLE_O => enabled,
            DESC_ADDR_O => addresses,
            DESC_REMAIN_O => remaining,

            DESC_BASE_O => DESC_BASE_O,
            DESC_TOTAL_O => DESC_TOTAL_O,

            FETCH_FINISHED_O => FETCH_FINISHED_O,
            CHANNEL_ERROR_O => CHANNEL_ERROR_O,

            PROTOCOL_ERROR_O => PROTOCOL_ERROR_O,

            STOP_MASK_I => STOP_MASK_I,
            FETCH_ADMIT_O => fetch_admit,
            STOP_PENDING_O => stop_pending_s,
            LOOP_ENABLE_I => LOOP_ENABLE_I
        );

    controller : entity work.waveform_ddr_controller

        generic map (
            G_FIFO_DEPTH => G_FIFO_DEPTH
        )

        port map (

            CLK_I => CLK_I,
            RST_I => RST_I,

            -- Restrict new arbitration without invalidating
            -- the descriptor that owns an outstanding burst.
            DESC_ENABLE_I => fetch_admit,
            DESC_ADDR_I => addresses,
            DESC_REMAIN_I => remaining,
            LEVELS_I => levels,

            REQ_ADDR_O => req_addr,
            REQ_SAMPLES_O => req_samples,
            REQ_VALID_O => req_valid,
            REQ_READY_I => req_ready,

            READER_DONE_I => reader_done,
            READER_ERROR_I => reader_error,

            SAMPLE_DATA_I => sample_data,
            SAMPLE_VALID_I => sample_valid,
            SAMPLE_READY_O => sample_ready,
            SAMPLE_LAST_I => sample_last,

            PUSH_CHANNEL_O => push_channel,
            PUSH_DATA_O => push_data,
            PUSH_VALID_O => push_valid,
            PUSH_READY_I => push_ready,

            OWNER_VALID_O => owner_valid,
            OWNER_CHANNEL_O => owner_channel,

            COMP_VALID_O => comp_valid,
            COMP_READY_I => comp_ready,
            COMP_CHANNEL_O => comp_channel,
            COMP_SAMPLES_O => comp_samples,
            COMP_ERROR_O => comp_error

        );

    reader : entity work.waveform_axi_read_engine

        port map (

            CLK_I => CLK_I,
            RST_I => RST_I,

            REQ_ADDR_I => req_addr,
            REQ_SAMPLES_I => req_samples,
            REQ_VALID_I => req_valid,
            REQ_READY_O => req_ready,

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

            DATA_O => beat_data,
            VALID_SAMPLES_O => beat_count,
            DATA_VALID_O => beat_valid,
            DATA_READY_I => beat_ready,
            DATA_LAST_O => beat_last,

            BURST_SAMPLES_O => open,

            BUSY_O => READER_BUSY_O,
            DONE_O => reader_done,
            ERROR_O => reader_error

        );

    unpacker : entity work.waveform_sample_unpacker

        port map (

            CLK_I => CLK_I,
            RST_I => RST_I,

            S_DATA_I => beat_data,
            S_VALID_SAMPLES_I => beat_count,
            S_VALID_I => beat_valid,
            S_READY_O => beat_ready,
            S_LAST_I => beat_last,

            M_DATA_O => sample_data,
            M_VALID_O => sample_valid,
            M_READY_I => sample_ready,
            M_LAST_O => sample_last,

            ERROR_O => UNPACKER_ERROR_O

        );

    prefetch : entity work.waveform_prefetch_32ch

        generic map (
            G_DEPTH => G_FIFO_DEPTH
        )

        port map (

            CLK_I => CLK_I,
            RST_I => RST_I,

            PUSH_CHANNEL_I => push_channel,
            PUSH_DATA_I => push_data,
            PUSH_VALID_I => push_valid,
            PUSH_READY_O => push_ready,

            POP_CHANNELS_I => POP_CHANNELS_I,
            POP_VALID_I => POP_VALID_I,
            POP_READY_O => POP_READY_O,

            OUT_CHANNELS_O => out_channels_s,
            OUT_DATA_O => OUT_DATA_O,
            OUT_VALID_O => out_valid_s,
            OUT_READY_I => OUT_READY_I,

            CLEAR_CHANNELS_I => CLEAR_CHANNELS_I,
            CLEAR_VALID_I => clear_valid_s,
            CLEAR_READY_O => clear_ready_s,

            LEVELS_O => levels,
            EMPTY_O => empty_s,
            FULL_O => FULL_O

        );

end architecture;