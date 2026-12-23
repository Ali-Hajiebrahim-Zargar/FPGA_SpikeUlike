library ieee;
use ieee.std_logic_1164.all;

-- Logical integration only: no pad buffers, BD, or hardware permit source.
-- PERMIT, QUIESCENT and CONFIG_TRUST are independent synchronous integration
-- conditions, not signals that may be tied high for real hardware.
-- CONFIG_TRUST certifies actual ASIC enable configuration; loss of trust or
-- manual mode requires a new map commit before classified events resume.
-- Disarm/permit loss resets decoder and FIFO, intentionally discarding
-- un-serialized records. Already captured frames finish unless global reset.
-- Emergency stop does not depend on network delivery of DISARM.
entity snbl_core is
    generic (G_FIFO_DEPTH : positive := 4096);
    port (
        CLK_I, RST_I : in std_logic;
        TIME_I : in std_logic_vector(63 downto 0);
        PERMIT_I, QUIESCENT_I, CONFIG_TRUST_I : in std_logic;
        PAD_IN_I : in std_logic_vector(10 downto 0);
        PAD_OUT_O, PAD_OE_O : out std_logic_vector(7 downto 0);
        S_TDATA_I : in std_logic_vector(7 downto 0);
        S_TKEEP_I : in std_logic_vector(0 downto 0);
        S_TVALID_I, S_TLAST_I : in std_logic;
        S_TREADY_O : out std_logic;
        M_TDATA_O : out std_logic_vector(7 downto 0);
        M_TVALID_O, M_TLAST_O : out std_logic;
        M_TREADY_I : in std_logic;
        M_TIME_O : out std_logic_vector(63 downto 0);
        M_TIME_VALID_O : out std_logic;
        ARMED_O, MANUAL_O, MAP_TRUSTED_O : out std_logic;
        RX_FAULT_O, RX_SESSION_STOPPED_O : out std_logic;
        FIFO_LEVEL_O : out std_logic_vector(15 downto 0)
    );
end entity;

architecture rtl of snbl_core is
    signal logical_in : std_logic_vector(10 downto 0);
    signal auto_out : std_logic_vector(7 downto 0);
    signal armed, manual, run_rx, rx_reset, ack, rx_fault, fifo_full : std_logic;
    signal run_prev, stopped : std_logic := '0';
    signal fault_code : std_logic_vector(1 downto 0);
    signal level : std_logic_vector(15 downto 0);
    signal raw_data, mapped_data : std_logic_vector(135 downto 0);
    signal raw_valid, raw_ready, mapped_valid, mapped_ready : std_logic;
    signal epoch, event_epoch : std_logic_vector(31 downto 0);
    signal cls, event_cls : std_logic_vector(1 downto 0);
    signal taxel, upstream, event_taxel, event_upstream : std_logic_vector(6 downto 0);
    signal map_valid, map_busy, extra, trusted, fresh : std_logic := '0';
    signal map_busy_prev : std_logic := '0';
    signal quiet : std_logic;
    signal cmd_op, rsp_status : std_logic_vector(7 downto 0);
    signal cmd_args : std_logic_vector(127 downto 0);
    signal cmd_valid, cmd_ready, rsp_valid, rsp_ready : std_logic;
    signal rsp_data : std_logic_vector(191 downto 0);
    signal ev_byte, rsp_byte : std_logic_vector(7 downto 0);
    signal ev_valid, ev_ready, ev_last, ev_tv, ev_busy : std_logic;
    signal rp_valid, rp_ready, rp_last, rp_tv : std_logic;
    signal ev_time, rp_time : std_logic_vector(63 downto 0);
    type owner_t is (IDLE, EVENT_FRAME, RESPONSE_FRAME);
    signal owner : owner_t := IDLE;
    signal prefer_reply : std_logic := '1';
begin
    ARMED_O <= armed;
    MANUAL_O <= manual;
    MAP_TRUSTED_O <= trusted;
    RX_FAULT_O <= rx_fault;
    RX_SESSION_STOPPED_O <= stopped;
    FIFO_LEVEL_O <= level;

    run_rx <= armed and not manual and PERMIT_I and not RST_I;
    rx_reset <= not run_rx;
    trusted <= fresh and map_valid and CONFIG_TRUST_I and PERMIT_I and not manual;
    -- FIRST, T0, T1 idle; no automatic injection implemented yet.
    -- EXTRA follows the trusted effective configuration only.
    auto_out <= ack & (extra and trusted) & "000000";
    quiet <= QUIESCENT_I when level=x"0000" and raw_valid='0' and ev_busy='0' else '0';
    event_epoch <= epoch when trusted='1' else (others=>'0');
    event_cls <= cls when trusted='1' else "00";
    event_taxel <= taxel when trusted='1' else (others=>'0');
    event_upstream <= upstream when trusted='1' else (others=>'0');

    process(CLK_I)
    begin
        if rising_edge(CLK_I) then
            if RST_I='1' then
                fresh<='0'; map_busy_prev<='0'; run_prev<='0'; stopped<='0';
            else
                map_busy_prev<=map_busy;
                run_prev<=run_rx;
                if run_prev='1' and run_rx='0' then stopped<='1';end if;
                if manual='1' or PERMIT_I/='1' or CONFIG_TRUST_I/='1' then
                    fresh<='0';
                elsif map_busy_prev='1' and map_busy='0' then
                    fresh<=map_valid;
                end if;
            end if;
        end if;
    end process;

    rx : entity work.snbl_rx_buffered
        generic map (G_FIFO_DEPTH=>G_FIFO_DEPTH)
        port map (CLK_I=>CLK_I,RST_I=>rx_reset,TIME_I=>TIME_I,
            RAIL_I=>logical_in(3 downto 0),ENABLE_O=>ack,
            EVENT_DATA_O=>raw_data,EVENT_VALID_O=>raw_valid,EVENT_READY_I=>raw_ready,
            FIFO_LEVEL_O=>level,FIFO_FULL_O=>fifo_full,FAULT_O=>rx_fault,FAULT_CODE_O=>fault_code);

    command : entity work.axis_snbl_command_interface
        port map (CLK_I=>CLK_I,RST_I=>RST_I,TIME_I=>TIME_I,
            S_TDATA_I=>S_TDATA_I,S_TKEEP_I=>S_TKEEP_I,S_TVALID_I=>S_TVALID_I,
            S_TLAST_I=>S_TLAST_I,S_TREADY_O=>S_TREADY_O,
            CMD_OPCODE_O=>cmd_op,CMD_TXID_O=>open,CMD_ARGS_O=>cmd_args,
            CMD_VALID_O=>cmd_valid,CMD_READY_I=>cmd_ready,
            RSP_STATUS_I=>rsp_status,RSP_DATA_I=>rsp_data,RSP_VALID_I=>rsp_valid,RSP_READY_O=>rsp_ready,
            M_TDATA_O=>rsp_byte,M_TVALID_O=>rp_valid,M_TLAST_O=>rp_last,M_TREADY_I=>rp_ready,
            M_TIME_O=>rp_time,M_TIME_VALID_O=>rp_tv,BUSY_O=>open);

    control : entity work.snbl_control_backend
        port map (CLK_I=>CLK_I,RST_I=>RST_I,PERMIT_I=>PERMIT_I,QUIESCENT_I=>quiet,
            PAD_IN_I=>PAD_IN_I,PAD_OUT_O=>PAD_OUT_O,PAD_OE_O=>PAD_OE_O,
            LOGICAL_IN_O=>logical_in,AUTO_OUT_I=>auto_out,ARMED_O=>armed,MANUAL_O=>manual,
            CMD_OPCODE_I=>cmd_op,CMD_ARGS_I=>cmd_args,CMD_VALID_I=>cmd_valid,CMD_READY_O=>cmd_ready,
            RSP_STATUS_O=>rsp_status,RSP_DATA_O=>rsp_data,RSP_VALID_O=>rsp_valid,RSP_READY_I=>rsp_ready,
            FIFO_LEVEL_I=>level,FIFO_FULL_I=>fifo_full,RX_FAULT_I=>rx_fault,RX_FAULT_CODE_I=>fault_code,
            S_DATA_I=>raw_data,S_VALID_I=>raw_valid,S_READY_O=>raw_ready,
            M_DATA_O=>mapped_data,M_VALID_O=>mapped_valid,M_READY_I=>mapped_ready,
            M_EPOCH_O=>epoch,M_CLASS_O=>cls,M_TAXEL_O=>taxel,M_UPSTREAM_ADDR_O=>upstream,
            MAP_VALID_O=>map_valid,MAP_BUSY_O=>map_busy,ACTIVE_EXTRA_O=>extra);

    telemetry : entity work.axis_snbl_telemetry_adapter
        port map (CLK_I=>CLK_I,RST_I=>RST_I,S_DATA_I=>mapped_data,
            S_EPOCH_I=>event_epoch,S_CLASS_I=>event_cls,S_TAXEL_I=>event_taxel,
            S_UPSTREAM_ADDR_I=>event_upstream,S_VALID_I=>mapped_valid,S_READY_O=>mapped_ready,
            M_TDATA_O=>ev_byte,M_TVALID_O=>ev_valid,M_TREADY_I=>ev_ready,M_TLAST_O=>ev_last,
            M_TIME_O=>ev_time,M_TIME_VALID_O=>ev_tv,BUSY_O=>ev_busy,EVENT_SENT_O=>open);

    -- Select a source before exposing VALID. Lock ownership through accepted
    -- TLAST, including stalls on the first or final byte. Alternate if both
    -- sources continuously request service.
    ev_ready <= M_TREADY_I when owner=EVENT_FRAME and RST_I='0' else '0';
    rp_ready <= M_TREADY_I when owner=RESPONSE_FRAME and RST_I='0' else '0';
    M_TDATA_O <= ev_byte when owner=EVENT_FRAME else rsp_byte when owner=RESPONSE_FRAME else x"00";
    M_TVALID_O <= ev_valid when owner=EVENT_FRAME and RST_I='0' else
                  rp_valid when owner=RESPONSE_FRAME and RST_I='0' else '0';
    M_TLAST_O <= ev_last when owner=EVENT_FRAME and RST_I='0' else
                 rp_last when owner=RESPONSE_FRAME and RST_I='0' else '0';
    M_TIME_O <= ev_time when owner=EVENT_FRAME else rp_time when owner=RESPONSE_FRAME else (others=>'0');
    M_TIME_VALID_O <= ev_tv when owner=EVENT_FRAME and RST_I='0' else
                      rp_tv when owner=RESPONSE_FRAME and RST_I='0' else '0';
    process(CLK_I)
    begin
        if rising_edge(CLK_I) then
            if RST_I='1' then owner<=IDLE;prefer_reply<='1';
            else
                case owner is
                    when IDLE =>
                        if rp_valid='1' and (ev_valid='0' or prefer_reply='1') then owner<=RESPONSE_FRAME;
                        elsif ev_valid='1' then owner<=EVENT_FRAME;end if;
                    when EVENT_FRAME =>
                        if ev_valid='1' and ev_ready='1' and ev_last='1' then
                            owner<=IDLE;prefer_reply<='1';
                        end if;
                    when RESPONSE_FRAME =>
                        if rp_valid='1' and rp_ready='1' and rp_last='1' then
                            owner<=IDLE;prefer_reply<='0';
                        end if;
                end case;
            end if;
        end if;
    end process;
end architecture;
