library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity waveform_ddr_lifecycle_subsystem is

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

        CLEAR_CHANNELS_O : out std_logic_vector(11 downto 0);
        CLEAR_VALID_O : out std_logic_vector(3 downto 0);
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
        -- Automatic lifecycle interface.

        STOP_REQUEST_I : in std_logic_vector(31 downto 0);
        STOP_READY_O : out std_logic_vector(31 downto 0);
        STOP_BUSY_O : out std_logic_vector(31 downto 0);
        STOP_DONE_O : out std_logic_vector(31 downto 0);

        DAC_QUIESCE_REQ_O : out std_logic_vector(31 downto 0);
        DAC_QUIESCENT_I : in std_logic_vector(31 downto 0);

        FETCH_ADMIT_O : out std_logic_vector(31 downto 0)
            := (others => '0');

        STOP_PENDING_O : out std_logic_vector(31 downto 0)
            := (others => '0');
        LOOP_ENABLE_I : in std_logic_vector(31 downto 0) := (others => '0')
    );

end entity;

architecture rtl of waveform_ddr_lifecycle_subsystem is

    signal enabled_s : std_logic_vector(31 downto 0);
    signal stop_pending_s : std_logic_vector(31 downto 0);

    signal owner_valid_s : std_logic;
    signal owner_channel_s : std_logic_vector(4 downto 0);

    signal ddr_stop_s : std_logic_vector(31 downto 0);
    signal reuse_allow_s : std_logic_vector(31 downto 0);
    signal reuse_safe_s : std_logic_vector(31 downto 0);

    signal clear_channels_s : std_logic_vector(11 downto 0);
    signal clear_valid_s : std_logic_vector(3 downto 0);
    signal clear_ready_s : std_logic_vector(3 downto 0);

    signal pop_gate_s : std_logic_vector(3 downto 0);
    signal pop_valid_s : std_logic_vector(3 downto 0);
    signal pop_ready_s : std_logic_vector(3 downto 0);

begin

    DESC_ENABLE_O <= enabled_s;
    STOP_PENDING_O <= stop_pending_s;

    OWNER_VALID_O <= owner_valid_s;
    OWNER_CHANNEL_O <= owner_channel_s;

    CLEAR_CHANNELS_O <= clear_channels_s;
    CLEAR_VALID_O <= clear_valid_s;
    CLEAR_READY_O <= clear_ready_s;

    -- Lifecycle permission cannot override the external
    -- allocator permission or the internal DDR/FIFO guards.

    reuse_safe_s <= REUSE_SAFE_I and reuse_allow_s;

    -- Prevent new pop acceptance for stopping channels.
    -- Outstanding registered responses remain accessible.
    -- An upstream requester must retire unaccepted pop
    -- requests when acknowledging channel quiescence.

    pop_safety : for bank in 0 to 3 generate

    begin

        pop_gate_s(bank) <= '1'
            when RST_I = '0' and
                 ddr_stop_s(
                     8*bank + to_integer(unsigned(
                         POP_CHANNELS_I(
                             3*bank+2 downto 3*bank
                         )
                     ))
                 ) = '0'
            else '0';

        pop_valid_s(bank) <=
            POP_VALID_I(bank) and pop_gate_s(bank);

        POP_READY_O(bank) <=
            pop_ready_s(bank) and pop_gate_s(bank);

    end generate;

    lifecycle : entity work.waveform_lifecycle_controller
        port map (

            CLK_I => CLK_I,
            RST_I => RST_I,

            STOP_REQUEST_I => STOP_REQUEST_I,
            STOP_READY_O => STOP_READY_O,

            DDR_DESC_ENABLE_I => enabled_s,
            DDR_STOP_PENDING_I => stop_pending_s,

            DDR_OWNER_VALID_I => owner_valid_s,
            DDR_OWNER_CHANNEL_I => owner_channel_s,

            DDR_STOP_MASK_O => ddr_stop_s,

            DAC_QUIESCE_REQ_O => DAC_QUIESCE_REQ_O,
            DAC_QUIESCENT_I => DAC_QUIESCENT_I,

            CLEAR_CHANNELS_O => clear_channels_s,
            CLEAR_VALID_O => clear_valid_s,
            CLEAR_READY_I => clear_ready_s,

            STOP_BUSY_O => STOP_BUSY_O,
            STOP_DONE_O => STOP_DONE_O,

            REUSE_ALLOW_O => reuse_allow_s

        );

    ddr : entity work.waveform_ddr_subsystem

        generic map (
            G_FIFO_DEPTH => G_FIFO_DEPTH
        )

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

            POP_CHANNELS_I => POP_CHANNELS_I,
            POP_VALID_I => pop_valid_s,
            POP_READY_O => pop_ready_s,

            OUT_CHANNELS_O => OUT_CHANNELS_O,
            OUT_DATA_O => OUT_DATA_O,
            OUT_VALID_O => OUT_VALID_O,
            OUT_READY_I => OUT_READY_I,

            CLEAR_CHANNELS_I => clear_channels_s,
            CLEAR_VALID_I => clear_valid_s,
            CLEAR_READY_O => clear_ready_s,

            LEVELS_O => LEVELS_O,
            EMPTY_O => EMPTY_O,
            FULL_O => FULL_O,

            DESC_ENABLE_O => enabled_s,
            DESC_ADDR_O => DESC_ADDR_O,
            DESC_REMAIN_O => DESC_REMAIN_O,
            DESC_BASE_O => DESC_BASE_O,
            DESC_TOTAL_O => DESC_TOTAL_O,

            FETCH_FINISHED_O => FETCH_FINISHED_O,
            CHANNEL_ERROR_O => CHANNEL_ERROR_O,

            OWNER_VALID_O => owner_valid_s,
            OWNER_CHANNEL_O => owner_channel_s,

            READER_BUSY_O => READER_BUSY_O,
            PROTOCOL_ERROR_O => PROTOCOL_ERROR_O,
            UNPACKER_ERROR_O => UNPACKER_ERROR_O,

            STOP_MASK_I => ddr_stop_s,
            FETCH_ADMIT_O => FETCH_ADMIT_O,
            STOP_PENDING_O => stop_pending_s,
            LOOP_ENABLE_I => LOOP_ENABLE_I
        );

end architecture;
