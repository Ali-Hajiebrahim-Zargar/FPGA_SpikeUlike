library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

use std.env.all;

use work.waveform_ddr_pkg.all;

entity tb_waveform_ddr_subsystem is
end entity;

architecture sim of tb_waveform_ddr_subsystem is


    -- TASK 61: independent expected clear-ready calculation.
    -- The reference FIFO exposes raw FIFO readiness.
    -- The production wrapper additionally requires DDR
    -- descriptor and AXI ownership quiescence.

    function expected_clear_ready_task61(
        raw_ready : std_logic_vector(3 downto 0);
        descriptor_enabled : std_logic_vector(31 downto 0);
        owner_valid : std_logic;
        owner_channel : std_logic_vector(4 downto 0);
        clear_channels : std_logic_vector(11 downto 0);
        clear_valid : std_logic_vector(3 downto 0);
        reset_active : std_logic
    ) return std_logic_vector is

        variable result_v : std_logic_vector(3 downto 0)
            := (others => '0');

        variable global_ch : natural range 0 to 31;

    begin

        -- This is the existing no-clear/no-stop equivalence
        -- regression. Active clear/stop is tested separately.

        assert clear_valid = "0000"
            report "Unexpected clear request in legacy regression"
            severity failure;

        if reset_active = '0' then

            for bank in 0 to 3 loop

                global_ch := bank*8 +
                    to_integer(unsigned(
                        clear_channels(3*bank+2 downto 3*bank)
                    ));

                if descriptor_enabled(global_ch) = '0' and
                   not (
                       owner_valid = '1' and
                       to_integer(unsigned(owner_channel)) =
                           global_ch
                   ) then

                    result_v(bank) := raw_ready(bank);

                end if;

            end loop;

        end if;

        return result_v;

    end function;


    constant SAMPLES_PER_CHANNEL : positive := 257;

    constant TOTAL_PRIMARY_SAMPLES : positive := 8224;

    constant ERROR_ADDRESS : wf_u32 :=
        x"40040000";

    constant RECOVERY_ADDRESS : wf_u32 :=
        x"40050000";

    type count_array_t is array(0 to 31) of natural;

    type rr_array_t is array(0 to 3)
        of natural range 0 to 7;

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal phase : natural range 0 to 2 := 0;

    signal release_ch0 : std_logic := '0';

    -- Descriptor publication.

    signal load_channel :
        std_logic_vector(4 downto 0) :=
        (others => '0');

    signal load_addr :
        std_logic_vector(31 downto 0) :=
        (others => '0');

    signal load_samples :
        std_logic_vector(31 downto 0) :=
        (others => '0');

    signal load_valid : std_logic := '0';
    signal load_ready : std_logic;
    signal load_done : std_logic;

    signal load_error :
        std_logic_vector(2 downto 0);

    signal reuse_safe :
        std_logic_vector(31 downto 0);

    signal enabled :
        std_logic_vector(31 downto 0);

    signal finished :
        std_logic_vector(31 downto 0);

    signal addresses :
        std_logic_vector(1023 downto 0);

    signal remaining :
        std_logic_vector(1023 downto 0);

    signal channel_errors :
        std_logic_vector(95 downto 0);

    signal protocol_error : std_logic;

    -- Controller ownership and completion.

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

    -- Reader request.

    signal req_addr :
        std_logic_vector(31 downto 0);

    signal req_samples :
        std_logic_vector(31 downto 0);

    signal req_valid : std_logic;
    signal req_ready : std_logic;

    signal reader_busy : std_logic;
    signal reader_done : std_logic;

    signal reader_error :
        std_logic_vector(2 downto 0);

    -- AXI read interface.

    signal arid : std_logic_vector(0 downto 0);

    signal araddr :
        std_logic_vector(31 downto 0);

    signal arlen :
        std_logic_vector(7 downto 0);

    signal arsize :
        std_logic_vector(2 downto 0);

    signal arburst :
        std_logic_vector(1 downto 0);

    signal arvalid : std_logic;
    signal arready : std_logic := '0';

    signal rdata :
        std_logic_vector(127 downto 0) :=
        (others => '0');

    signal rresp :
        std_logic_vector(1 downto 0) := "00";

    signal rlast : std_logic := '0';
    signal rvalid : std_logic := '0';
    signal rready : std_logic;

    -- Reader to unpacker.

    signal beat_data :
        std_logic_vector(127 downto 0);

    signal beat_count :
        std_logic_vector(3 downto 0);

    signal beat_valid : std_logic;
    signal beat_ready : std_logic;
    signal beat_last : std_logic;

    -- Unpacker to controller.

    signal sample_data :
        std_logic_vector(15 downto 0);

    signal sample_valid : std_logic;
    signal sample_ready : std_logic;
    signal sample_last : std_logic;

    signal unpacker_error : std_logic;

    -- Shared FIFO write interface.

    signal push_channel :
        std_logic_vector(4 downto 0);

    signal push_data :
        std_logic_vector(15 downto 0);

    signal push_valid : std_logic;
    signal push_ready : std_logic;

    -- Four independent FIFO read ports.

    signal pop_channels :
        std_logic_vector(11 downto 0) :=
        (others => '0');

    signal pop_valid :
        std_logic_vector(3 downto 0) :=
        (others => '0');

    signal pop_ready :
        std_logic_vector(3 downto 0);

    signal out_channels :
        std_logic_vector(11 downto 0);

    signal out_data :
        std_logic_vector(63 downto 0);

    signal out_valid :
        std_logic_vector(3 downto 0);

    signal out_ready :
        std_logic_vector(3 downto 0) :=
        (others => '0');

    signal levels :
        std_logic_vector(511 downto 0);

    signal empty_flags :
        std_logic_vector(31 downto 0);

    -- Scoreboard counters.

    signal received : count_array_t :=
        (others => 0);

    signal primary_received : natural := 0;

    signal recovery_received : natural := 0;

    signal ar_count : natural := 0;

    signal read_beats : natural := 0;

    signal push_count : natural := 0;

    signal good_completions : natural := 0;

    signal bad_completions : natural := 0;

    signal parallel_output_cycles : natural := 0;


    -- Production wrapper comparison signals.

    signal ref_bases :
        std_logic_vector(1023 downto 0);

    signal ref_totals :
        std_logic_vector(1023 downto 0);

    signal ref_full :
        std_logic_vector(31 downto 0);

    signal ref_clear_ready :
        std_logic_vector(3 downto 0);

    signal w_load_ready : std_logic;
    signal w_load_done : std_logic;

    signal w_load_error :
        std_logic_vector(2 downto 0);

    signal w_arid :
        std_logic_vector(0 downto 0);

    signal w_araddr :
        std_logic_vector(31 downto 0);

    signal w_arlen :
        std_logic_vector(7 downto 0);

    signal w_arsize :
        std_logic_vector(2 downto 0);

    signal w_arburst :
        std_logic_vector(1 downto 0);

    signal w_arlock : std_logic;

    signal w_arcache :
        std_logic_vector(3 downto 0);

    signal w_arprot :
        std_logic_vector(2 downto 0);

    signal w_arqos :
        std_logic_vector(3 downto 0);

    signal w_arvalid : std_logic;
    signal w_rready : std_logic;

    signal w_pop_ready :
        std_logic_vector(3 downto 0);

    signal w_out_channels :
        std_logic_vector(11 downto 0);

    signal w_out_data :
        std_logic_vector(63 downto 0);

    signal w_out_valid :
        std_logic_vector(3 downto 0);

    signal w_clear_ready :
        std_logic_vector(3 downto 0);

    signal w_levels :
        std_logic_vector(511 downto 0);

    signal w_empty :
        std_logic_vector(31 downto 0);

    signal w_full :
        std_logic_vector(31 downto 0);

    signal w_enabled :
        std_logic_vector(31 downto 0);

    signal w_finished :
        std_logic_vector(31 downto 0);

    signal w_addresses :
        std_logic_vector(1023 downto 0);

    signal w_remaining :
        std_logic_vector(1023 downto 0);

    signal w_bases :
        std_logic_vector(1023 downto 0);

    signal w_totals :
        std_logic_vector(1023 downto 0);

    signal w_channel_errors :
        std_logic_vector(95 downto 0);

    signal w_owner_valid : std_logic;

    signal w_owner_channel :
        std_logic_vector(4 downto 0);

    signal w_reader_busy : std_logic;
    signal w_protocol_error : std_logic;
    signal w_unpacker_error : std_logic;

    signal compared_cycles : natural := 0;

    function channel_base(
        ch : natural
    ) return wf_u32 is
    begin

        return WF_DDR_BASE +
            to_unsigned(ch*8192+4032,32);

    end function;

    function primary_sample(
        ch : natural;
        n : natural
    ) return std_logic_vector is

        variable value : natural;

    begin

        value := ch*512+n+1;

        return std_logic_vector(
            to_unsigned(value,16)
        );

    end function;

begin

    clk <= not clk after 5 ns;

    -- ==================================================
    -- Actual production descriptor manager.
    -- ==================================================

    manager : entity work.waveform_descriptor_manager

        port map (

            CLK_I => clk,
            RST_I => rst,

            LOAD_CHANNEL_I => load_channel,
            LOAD_ADDR_I => load_addr,
            LOAD_SAMPLES_I => load_samples,
            LOAD_VALID_I => load_valid,
            LOAD_READY_O => load_ready,

            LOAD_DONE_O => load_done,
            LOAD_ERROR_O => load_error,

            REUSE_SAFE_I => reuse_safe,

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

            DESC_BASE_O => ref_bases,
            DESC_TOTAL_O => ref_totals,

            FETCH_FINISHED_O => finished,

            CHANNEL_ERROR_O => channel_errors,

            PROTOCOL_ERROR_O => protocol_error

        );

    -- ==================================================
    -- Actual production DDR controller.
    -- ==================================================

    controller : entity work.waveform_ddr_controller

        generic map (
            G_FIFO_DEPTH => 256
        )

        port map (

            CLK_I => clk,
            RST_I => rst,

            DESC_ENABLE_I => enabled,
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

    -- ==================================================
    -- Actual production AXI read engine.
    -- ==================================================

    reader : entity work.waveform_axi_read_engine

        port map (

            CLK_I => clk,
            RST_I => rst,

            REQ_ADDR_I => req_addr,
            REQ_SAMPLES_I => req_samples,
            REQ_VALID_I => req_valid,
            REQ_READY_O => req_ready,

            M_AXI_ARID => arid,
            M_AXI_ARADDR => araddr,
            M_AXI_ARLEN => arlen,
            M_AXI_ARSIZE => arsize,
            M_AXI_ARBURST => arburst,

            M_AXI_ARLOCK => open,
            M_AXI_ARCACHE => open,
            M_AXI_ARPROT => open,
            M_AXI_ARQOS => open,

            M_AXI_ARVALID => arvalid,
            M_AXI_ARREADY => arready,

            M_AXI_RID => "0",
            M_AXI_RDATA => rdata,
            M_AXI_RRESP => rresp,
            M_AXI_RLAST => rlast,
            M_AXI_RVALID => rvalid,
            M_AXI_RREADY => rready,

            DATA_O => beat_data,
            VALID_SAMPLES_O => beat_count,
            DATA_VALID_O => beat_valid,
            DATA_READY_I => beat_ready,
            DATA_LAST_O => beat_last,

            BURST_SAMPLES_O => open,

            BUSY_O => reader_busy,
            DONE_O => reader_done,
            ERROR_O => reader_error

        );

    -- ==================================================
    -- Actual production sample unpacker.
    -- ==================================================

    unpacker : entity work.waveform_sample_unpacker

        port map (

            CLK_I => clk,
            RST_I => rst,

            S_DATA_I => beat_data,
            S_VALID_SAMPLES_I => beat_count,
            S_VALID_I => beat_valid,
            S_READY_O => beat_ready,
            S_LAST_I => beat_last,

            M_DATA_O => sample_data,
            M_VALID_O => sample_valid,
            M_READY_I => sample_ready,
            M_LAST_O => sample_last,

            ERROR_O => unpacker_error

        );

    -- ==================================================
    -- Actual production 32-channel prefetch memory.
    -- ==================================================

    prefetch : entity work.waveform_prefetch_32ch

        generic map (
            G_DEPTH => 256
        )

        port map (

            CLK_I => clk,
            RST_I => rst,

            PUSH_CHANNEL_I => push_channel,
            PUSH_DATA_I => push_data,
            PUSH_VALID_I => push_valid,
            PUSH_READY_O => push_ready,

            POP_CHANNELS_I => pop_channels,
            POP_VALID_I => pop_valid,
            POP_READY_O => pop_ready,

            OUT_CHANNELS_O => out_channels,
            OUT_DATA_O => out_data,
            OUT_VALID_O => out_valid,
            OUT_READY_I => out_ready,

            CLEAR_CHANNELS_I =>
                (others => '0'),

            CLEAR_VALID_I =>
                (others => '0'),

            CLEAR_READY_O => ref_clear_ready,

            LEVELS_O => levels,
            EMPTY_O => empty_flags,
            FULL_O => ref_full

        );

    -- Testbench-only reuse protection.
    -- Real DAC playback state will be added later.


    -- The exact production wrapper synthesized
    -- during TASK 48.

    production : entity work.waveform_ddr_subsystem

        generic map (
            G_FIFO_DEPTH => 256
        )

        port map (

            CLK_I => clk,
            RST_I => rst,

            LOAD_CHANNEL_I => load_channel,
            LOAD_ADDR_I => load_addr,
            LOAD_SAMPLES_I => load_samples,

            LOAD_VALID_I => load_valid,
            LOAD_READY_O => w_load_ready,
            LOAD_DONE_O => w_load_done,
            LOAD_ERROR_O => w_load_error,

            REUSE_SAFE_I => reuse_safe,

            M_AXI_ARID => w_arid,
            M_AXI_ARADDR => w_araddr,
            M_AXI_ARLEN => w_arlen,
            M_AXI_ARSIZE => w_arsize,
            M_AXI_ARBURST => w_arburst,

            M_AXI_ARLOCK => w_arlock,
            M_AXI_ARCACHE => w_arcache,
            M_AXI_ARPROT => w_arprot,
            M_AXI_ARQOS => w_arqos,

            M_AXI_ARVALID => w_arvalid,
            M_AXI_ARREADY => arready,

            M_AXI_RID => "0",
            M_AXI_RDATA => rdata,
            M_AXI_RRESP => rresp,
            M_AXI_RLAST => rlast,
            M_AXI_RVALID => rvalid,
            M_AXI_RREADY => w_rready,

            POP_CHANNELS_I => pop_channels,
            POP_VALID_I => pop_valid,
            POP_READY_O => w_pop_ready,

            OUT_CHANNELS_O => w_out_channels,
            OUT_DATA_O => w_out_data,
            OUT_VALID_O => w_out_valid,
            OUT_READY_I => out_ready,

            CLEAR_CHANNELS_I => (others => '0'),
            CLEAR_VALID_I => (others => '0'),
            CLEAR_READY_O => w_clear_ready,

            LEVELS_O => w_levels,
            EMPTY_O => w_empty,
            FULL_O => w_full,

            DESC_ENABLE_O => w_enabled,

            DESC_ADDR_O => w_addresses,
            DESC_REMAIN_O => w_remaining,
            DESC_BASE_O => w_bases,
            DESC_TOTAL_O => w_totals,

            FETCH_FINISHED_O => w_finished,
            CHANNEL_ERROR_O => w_channel_errors,

            OWNER_VALID_O => w_owner_valid,
            OWNER_CHANNEL_O => w_owner_channel,

            READER_BUSY_O => w_reader_busy,

            PROTOCOL_ERROR_O => w_protocol_error,
            UNPACKER_ERROR_O => w_unpacker_error

        );

    -- Compare externally observable signals on
    -- every clock edge. Invalid payloads are ignored.

    wrapper_comparator : process(clk)
    begin

        if rising_edge(clk) then

            if rst = '1' then

                compared_cycles <= 0;

            else

                compared_cycles <= compared_cycles+1;

                assert w_load_ready = load_ready and
                       w_load_done = load_done and
                       w_load_error = load_error

                    report "Wrapper publication interface mismatch"
                    severity failure;

                assert w_arvalid = arvalid and
                       w_rready = rready

                    report "Wrapper AXI handshake mismatch"
                    severity failure;

                if arvalid = '1' then

                    assert w_arid = arid and
                           w_araddr = araddr and
                           w_arlen = arlen and
                           w_arsize = arsize and
                           w_arburst = arburst

                        report "Wrapper AXI request mismatch"
                        severity failure;

                    assert w_arlock = '0' and
                           w_arcache = "0010" and
                           w_arprot = "000" and
                           w_arqos = "0000"

                        report "Wrapper AXI sideband mismatch"
                        severity failure;

                end if;

                assert w_pop_ready = pop_ready and
                       w_out_valid = out_valid and
                       w_clear_ready = expected_clear_ready_task61(ref_clear_ready, enabled, owner_valid, owner_channel, (others => '0'), (others => '0'), rst)

                    report "Wrapper FIFO handshake mismatch"
                    severity failure;

                for b in 0 to 3 loop

                    if out_valid(b) = '1' then

                        assert w_out_channels(
                            3*b+2 downto 3*b
                        ) = out_channels(
                            3*b+2 downto 3*b
                        )

                            report "Wrapper channel tag mismatch"
                            severity failure;

                        assert w_out_data(
                            16*b+15 downto 16*b
                        ) = out_data(
                            16*b+15 downto 16*b
                        )

                            report "Wrapper DAC sample mismatch"
                            severity failure;

                    end if;

                end loop;

                assert w_levels = levels and
                       w_empty = empty_flags and
                       w_full = ref_full

                    report "Wrapper FIFO status mismatch"
                    severity failure;

                assert w_enabled = enabled and
                       w_finished = finished and
                       w_addresses = addresses and
                       w_remaining = remaining and
                       w_bases = ref_bases and
                       w_totals = ref_totals

                    report "Wrapper descriptor metadata mismatch"
                    severity failure;

                assert w_channel_errors = channel_errors and
                       w_protocol_error = protocol_error and
                       w_unpacker_error = unpacker_error

                    report "Wrapper error status mismatch"
                    severity failure;

                assert w_owner_valid = owner_valid and
                       w_reader_busy = reader_busy

                    report "Wrapper ownership or busy mismatch"
                    severity failure;

                if owner_valid = '1' then

                    assert w_owner_channel = owner_channel
                        report "Wrapper owner channel mismatch"
                        severity failure;

                end if;

            end if;

        end if;

    end process;

    reuse_logic : process(all)

        variable b : natural;
        variable pending_output : boolean;
        variable owned : boolean;

    begin

        for ch in 0 to 31 loop

            b := ch/8;

            pending_output :=
                out_valid(b) = '1' and
                unsigned(
                    out_channels(3*b+2 downto 3*b)
                ) = to_unsigned(ch mod 8,3);

            owned :=
                owner_valid = '1' and
                unsigned(owner_channel) =
                    to_unsigned(ch,5);

            reuse_safe(ch) <= '0';

            if empty_flags(ch) = '1' and
               not pending_output and
               not owned then

                reuse_safe(ch) <= '1';

            end if;

        end loop;

    end process;

    -- ==================================================
    -- Behavioral AXI DDR memory model.
    -- Independent expected burst sequence.
    --
    -- Each primary waveform starts 64 bytes before
    -- a 4 KiB boundary.
    --
    -- Expected bursts:
    -- 32 samples  =  4 beats
    -- 128 samples = 16 beats
    -- 97 samples  = 13 beats
    -- ==================================================

    memory_model : process

        variable sequences : count_array_t :=
            (others => 0);

        variable address : wf_u32;
        variable expected_address : wf_u32;

        variable offset : natural;
        variable ch : natural;

        variable first_sample : natural;
        variable expected_beats : natural;
        variable beats : natural;

        variable word :
            std_logic_vector(127 downto 0);

        variable index : natural;
        variable mode : natural;

    begin

        wait until falling_edge(clk);

        if rst = '0' and arvalid = '1' then

            address := unsigned(araddr);

            -- Variable address response latency.

            wait until falling_edge(clk);
            wait until falling_edge(clk);

            assert arvalid = '1' and
                   unsigned(araddr) = address

                report "AR changed during DDR stall"
                severity failure;

            arready <= '1';

            wait until rising_edge(clk);

            assert arvalid = '1'
                severity failure;

            mode := phase;

            beats :=
                to_integer(unsigned(arlen))+1;

            assert arsize = "100" and
                   arburst = "01" and
                   arid = "0"
                severity failure;

            assert beats >= 1 and beats <= 16
                severity failure;

            assert to_integer(
                address(11 downto 0)
            ) + beats*16 <= 4096

                report "AXI burst crossed 4 KiB"
                severity failure;

            assert address >= WF_DDR_BASE and
                   resize(address,64) +
                       to_unsigned(beats*16,64)
                   <= resize(WF_DDR_LIMIT,64)

                report "AXI access outside reserved pool"
                severity failure;

            ch := 5;
            first_sample := 0;

            if mode = 0 then

                offset :=
                    to_integer(address-WF_DDR_BASE);

                ch := offset/8192;

                assert ch < 32
                    report "Unexpected DDR channel address"
                    severity failure;

                case sequences(ch) is

                    when 0 =>

                        expected_address :=
                            channel_base(ch);

                        expected_beats := 4;
                        first_sample := 0;

                    when 1 =>

                        expected_address :=
                            channel_base(ch)+64;

                        expected_beats := 16;
                        first_sample := 32;

                    when 2 =>

                        expected_address :=
                            channel_base(ch)+320;

                        expected_beats := 13;
                        first_sample := 160;

                    when others =>

                        assert false
                            report "Unexpected extra channel burst"
                            severity failure;

                        expected_address :=
                            (others => '0');

                        expected_beats := 0;

                end case;

                sequences(ch) :=
                    sequences(ch)+1;

            elsif mode = 1 then

                expected_address := ERROR_ADDRESS;
                expected_beats := 4;

            else

                expected_address := RECOVERY_ADDRESS;
                expected_beats := 3;

            end if;

            assert address = expected_address and
                   beats = expected_beats

                report "Incorrect sequential DDR read plan"
                severity failure;

            assert owner_valid = '1' and
                   unsigned(owner_channel) =
                       to_unsigned(ch,5)

                report "DDR request channel ownership mismatch"
                severity failure;

            wait until falling_edge(clk);

            arready <= '0';

            for i in 0 to 15 loop

                exit when i >= beats;

                -- Insert occasional response gaps.

                if i mod 3 = 0 then
                    wait until falling_edge(clk);
                end if;

                for lane in 0 to 7 loop

                    index := first_sample+i*8+lane;

                    if mode = 0 and
                       index < SAMPLES_PER_CHANNEL then

                        word(16*lane+15 downto 16*lane) :=
                            primary_sample(ch,index);

                    elsif mode = 2 and index < 17 then

                        word(16*lane+15 downto 16*lane) :=
                            std_logic_vector(
                                to_unsigned(40000+index,16)
                            );

                    else

                        word(16*lane+15 downto 16*lane) :=
                            x"DEAD";

                    end if;

                end loop;

                rdata <= word;

                rresp <= "00";

                if mode = 1 and i = 2 then
                    rresp <= "10";
                end if;

                rlast <= '0';

                if i+1 = beats then
                    rlast <= '1';
                end if;

                rvalid <= '1';

                loop

                    wait until rising_edge(clk);

                    exit when rready = '1';

                end loop;

                wait until falling_edge(clk);

                rvalid <= '0';
                rlast <= '0';
                rresp <= "00";

            end loop;

        end if;

    end process;

    -- ==================================================
    -- Four independent simulated DAC consumers.
    --
    -- Channel zero is intentionally not drained.
    -- Other channels continue round-robin consumption.
    -- ==================================================

    consumers : process

        variable rr : rr_array_t :=
            (others => 0);

        variable cycle : natural := 0;

        variable chosen : integer;
        variable local_ch : natural;
        variable global_ch : natural;

        variable ready_now : boolean;

    begin

        wait until falling_edge(clk);

        pop_valid <= (others => '0');

        out_ready <= (others => '0');

        if rst = '1' then

            cycle := 0;

            rr := (others => 0);

        else

            cycle := cycle+1;

            for b in 0 to 3 loop

                ready_now :=
                    (cycle+b*3) mod 7 < 5;

                if ready_now then
                    out_ready(b) <= '1';
                end if;

                chosen := -1;

                if out_valid(b) = '0' or
                   ready_now then

                    for k in 0 to 7 loop

                        local_ch := (rr(b)+k) mod 8;

                        global_ch := b*8+local_ch;

                        if empty_flags(global_ch) = '0'
                           and not (
                               global_ch = 0 and
                               release_ch0 = '0'
                           ) then

                            chosen := local_ch;
                            exit;

                        end if;

                    end loop;

                end if;

                if chosen >= 0 then

                    pop_channels(3*b+2 downto 3*b) <=
                        std_logic_vector(
                            to_unsigned(chosen,3)
                        );

                    pop_valid(b) <= '1';

                end if;

            end loop;

            wait until rising_edge(clk);

            for b in 0 to 3 loop

                if pop_valid(b) = '1' then

                    assert pop_ready(b) = '1'
                        report "Consumer pop was unexpectedly blocked"
                        severity failure;

                    rr(b) :=
                        (
                            to_integer(
                                unsigned(
                                    pop_channels(
                                        3*b+2 downto 3*b
                                    )
                                )
                            )+1
                        ) mod 8;

                end if;

            end loop;

        end if;

    end process;

    -- ==================================================
    -- End-to-end scoreboard.
    -- Every accepted sample is checked by channel.
    -- ==================================================

    scoreboard : process(clk)

        variable ch : natural;
        variable value : std_logic_vector(15 downto 0);

        variable accepted : natural;

        variable prior_stall :
            std_logic_vector(3 downto 0) :=
            (others => '0');

        variable prior_data :
            std_logic_vector(63 downto 0);

        variable prior_channels :
            std_logic_vector(11 downto 0);

    begin

        if rising_edge(clk) then

            if rst = '1' then

                received <= (others => 0);

                primary_received <= 0;
                recovery_received <= 0;

                ar_count <= 0;
                read_beats <= 0;
                push_count <= 0;

                good_completions <= 0;
                bad_completions <= 0;

                parallel_output_cycles <= 0;

                prior_stall :=
                    (others => '0');

            else

                assert protocol_error = '0'
                    report "Descriptor protocol error"
                    severity failure;

                assert unpacker_error = '0'
                    report "Unexpected unpacker error"
                    severity failure;

                if arvalid = '1' and
                   arready = '1' then

                    ar_count <= ar_count+1;

                end if;

                if rvalid = '1' and
                   rready = '1' then

                    read_beats <= read_beats+1;

                end if;

                -- Capacity reservation should prevent
                -- any FIFO stall during an admitted burst.

                if push_valid = '1' then

                    assert push_ready = '1'
                        report "Admitted burst exceeded FIFO capacity"
                        severity failure;

                    assert owner_valid = '1' and
                           push_channel = owner_channel
                        report "FIFO write owner mismatch"
                        severity failure;

                    assert phase /= 1
                        report "Failed burst leaked FIFO data"
                        severity failure;

                    push_count <= push_count+1;

                end if;

                if comp_valid = '1' and
                   comp_ready = '1' then

                    if comp_error = "000" then

                        assert phase /= 1
                            severity failure;

                        good_completions <=
                            good_completions+1;

                    else

                        assert phase = 1 and
                               comp_error = "010" and
                               comp_channel = "00101" and
                               comp_samples = x"00"

                            report "Unexpected completion error"
                            severity failure;

                        bad_completions <=
                            bad_completions+1;

                    end if;

                end if;

                accepted := 0;

                for b in 0 to 3 loop

                    if prior_stall(b) = '1' then

                        assert out_valid(b) = '1'
                            severity failure;

                        assert out_data(
                            16*b+15 downto 16*b
                        ) = prior_data(
                            16*b+15 downto 16*b
                        )

                            report "FIFO data changed during stall"
                            severity failure;

                        assert out_channels(
                            3*b+2 downto 3*b
                        ) = prior_channels(
                            3*b+2 downto 3*b
                        )

                            report "FIFO tag changed during stall"
                            severity failure;

                    end if;

                    if out_valid(b) = '1' then

                        assert phase /= 1
                            report "Output during failed-burst phase"
                            severity failure;

                        ch := b*8+
                            to_integer(
                                unsigned(
                                    out_channels(
                                        3*b+2 downto 3*b
                                    )
                                )
                            );

                        if phase = 0 then

                            assert received(ch) <
                                SAMPLES_PER_CHANNEL

                                report "Extra primary sample"
                                severity failure;

                            value := primary_sample(
                                ch,received(ch)
                            );

                        else

                            assert ch = 5 and
                                   recovery_received < 17
                                severity failure;

                            value := std_logic_vector(
                                to_unsigned(
                                    40000+recovery_received,
                                    16
                                )
                            );

                        end if;

                        assert out_data(
                            16*b+15 downto 16*b
                        ) = value

                            report "End-to-end data/order/channel mismatch"
                            severity failure;

                        if out_ready(b) = '1' then

                            accepted := accepted+1;

                            if phase = 0 then

                                received(ch) <=
                                    received(ch)+1;

                            else

                                recovery_received <=
                                    recovery_received+1;

                            end if;

                        end if;

                    end if;

                    prior_stall(b) :=
                        out_valid(b) and
                        not out_ready(b);

                end loop;

                if phase = 0 then

                    primary_received <=
                        primary_received+accepted;

                end if;

                if accepted >= 2 then

                    parallel_output_cycles <=
                        parallel_output_cycles+1;

                end if;

                prior_data := out_data;

                prior_channels := out_channels;

            end if;

        end if;

    end process;

    -- ==================================================
    -- Main test sequence.
    -- ==================================================

    stimulus : process

        procedure publish(
            ch : natural;
            address : wf_u32;
            count : natural
        ) is
        begin

            load_channel <= std_logic_vector(
                to_unsigned(ch,5)
            );

            load_addr <= std_logic_vector(address);

            load_samples <= std_logic_vector(
                to_unsigned(count,32)
            );

            load_valid <= '1';

            wait until rising_edge(clk);

            assert load_ready = '1'
                report "Descriptor publication rejected"
                severity failure;

            wait until falling_edge(clk);

            load_valid <= '0';

            assert load_done = '1' and
                   load_error = "000"
                severity failure;

        end procedure;

        variable completed : boolean;
        variable requests_before : natural;

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        rst <= '0';

        wait until falling_edge(clk);

        -- Publish all 32 independent waveforms.

        for ch in 0 to 31 loop

            publish(
                ch,
                channel_base(ch),
                SAMPLES_PER_CHANNEL
            );

        end loop;

        report "ALL_32_WAVEFORMS_PUBLISHED_PASS";

        -- Channel zero must stop at 160 samples.
        --
        -- Its final burst requires 97 free slots.
        -- At occupancy 160, only 96 slots are free.
        --
        -- All other channels must finish first.

        completed := false;

        for k in 0 to 100000 loop

            wait until falling_edge(clk);

            if primary_received = 31*257 and
               finished = x"FFFFFFFE" and
               unsigned(levels(15 downto 0)) =
                   to_unsigned(160,16) and
               owner_valid = '0' then

                completed := true;
                exit;

            end if;

        end loop;

        assert completed

            report "Blocked channel prevented other channels from completing"
            severity failure;

        assert received(0) = 0 and
               enabled(0) = '1' and
               finished(0) = '0'
            severity failure;

        assert remaining(31 downto 0) =
            x"00000061"
            severity failure;

        assert addresses(31 downto 0) =
            std_logic_vector(
                channel_base(0)+320
            )
            severity failure;

        for ch in 1 to 31 loop

            assert received(ch) = 257
                severity failure;

        end loop;

        assert ar_count = 95
            severity failure;

        assert good_completions = 95
            severity failure;

        -- Observe several complete arbitration rounds
        -- while channel zero lacks sufficient capacity.

        requests_before := ar_count;

        for k in 1 to 100 loop

            wait until falling_edge(clk);

            assert ar_count = requests_before and
                   arvalid = '0'

                report "Controller read into insufficient FIFO capacity"
                severity failure;

        end loop;

        report "CHANNEL_ZERO_CAPACITY_BLOCK_PASS";

        report "OTHER_31_CHANNELS_COMPLETE_PASS";

        report "NO_SHARED_READER_HEAD_OF_LINE_BLOCK_PASS";

        -- Release the previously blocked channel.

        release_ch0 <= '1';

        completed := false;

        for k in 0 to 100000 loop

            wait until falling_edge(clk);

            if primary_received =
                   TOTAL_PRIMARY_SAMPLES and
               finished = x"FFFFFFFF" and
               empty_flags = x"FFFFFFFF" and
               out_valid = "0000" and
               owner_valid = '0' then

                completed := true;
                exit;

            end if;

        end loop;

        assert completed
            report "Primary waveform drain timeout"
            severity failure;

        for ch in 0 to 31 loop

            assert received(ch) = 257
                report "Channel sample accounting mismatch"
                severity failure;

        end loop;

        assert ar_count = 96
            severity failure;

        assert read_beats = 1056
            severity failure;

        assert push_count = 8224
            severity failure;

        assert good_completions = 96
            severity failure;

        assert bad_completions = 0
            severity failure;

        assert enabled = x"00000000"
            severity failure;

        assert parallel_output_cycles > 0
            severity failure;

        report "BLOCKED_CHANNEL_RESUME_PASS";

        report "ALL_32_CHANNELS_EXACT_SEQUENCE_PASS";

        report "PRIMARY_WAVEFORM_SAMPLES=8224";

        report "PRIMARY_AXI_BURSTS=96";

        report "PRIMARY_AXI_BEATS=1056";

        report "PARALLEL_BANK_CONSUMPTION_PASS";

        -- Inject SLVERR into a new channel 5 waveform.
        -- All response beats of this failed burst must
        -- be discarded before any FIFO write.

        phase <= 1;

        publish(
            5,ERROR_ADDRESS,32
        );

        completed := false;

        for k in 0 to 10000 loop

            wait until falling_edge(clk);

            if bad_completions = 1 and
               owner_valid = '0' and
               enabled(5) = '0' then

                completed := true;
                exit;

            end if;

        end loop;

        assert completed
            report "AXI error completion timeout"
            severity failure;

        assert channel_errors(17 downto 15) =
            "010"
            severity failure;

        assert finished(5) = '0'
            severity failure;

        assert addresses(191 downto 160) =
            std_logic_vector(ERROR_ADDRESS)
            severity failure;

        assert remaining(191 downto 160) =
            x"00000020"
            severity failure;

        assert push_count = 8224 and
               empty_flags = x"FFFFFFFF" and
               out_valid = "0000"
            severity failure;

        assert ar_count = 97 and
               read_beats = 1060
            severity failure;

        report "INTEGRATED_AXI_ERROR_FAIL_STOP_PASS";

        report "FAILED_BURST_ZERO_FIFO_WRITES_PASS";

        report "FAILED_DESCRIPTOR_CURSOR_PRESERVED_PASS";

        -- Publish a replacement waveform once
        -- the failed channel is safe to reuse.

        phase <= 2;

        publish(
            5,RECOVERY_ADDRESS,17
        );

        completed := false;

        for k in 0 to 10000 loop

            wait until falling_edge(clk);

            if recovery_received = 17 and
               finished(5) = '1' and
               empty_flags = x"FFFFFFFF" and
               out_valid = "0000" and
               owner_valid = '0' then

                completed := true;
                exit;

            end if;

        end loop;

        assert completed
            report "Channel recovery timeout"
            severity failure;

        assert channel_errors =
            (channel_errors'range => '0')
            severity failure;

        assert protocol_error = '0'
            severity failure;

        -- Check for stale or duplicated output.

        for k in 1 to 100 loop

            wait until falling_edge(clk);

            assert out_valid = "0000" and
                   sample_valid = '0' and
                   push_valid = '0' and
                   arvalid = '0'
                severity failure;

        end loop;

        assert ar_count = 98
            severity failure;

        assert read_beats = 1063
            severity failure;

        assert push_count = 8241
            severity failure;

        assert primary_received+
               recovery_received = 8241
            severity failure;

        assert good_completions = 97
            severity failure;

        assert bad_completions = 1
            severity failure;

        assert finished = x"FFFFFFFF"
            severity failure;

        assert enabled = x"00000000"
            severity failure;

        report "CHANNEL_REPUBLICATION_RECOVERY_PASS";

        report "FINAL_PADDING_REMOVAL_PASS";

        report "ZERO_MISSING_OR_DUPLICATED_SAMPLES_PASS";

        report "TOTAL_AXI_REQUESTS=" &
            integer'image(ar_count);

        report "TOTAL_AXI_READ_BEATS=" &
            integer'image(read_beats);

        report "TOTAL_FIFO_WRITES=" &
            integer'image(push_count);

        report "TOTAL_OUTPUT_SAMPLES=" &
            integer'image(
                primary_received+
                recovery_received
            );

        report "TOTAL_SUCCESSFUL_COMPLETIONS=" &
            integer'image(good_completions);

        report "TOTAL_FAILED_COMPLETIONS=" &
            integer'image(bad_completions);

        report "TOTAL_PARALLEL_OUTPUT_CYCLES=" &
            integer'image(parallel_output_cycles);


        assert compared_cycles > 10000
            report "Insufficient wrapper comparison coverage"
            severity failure;

        report "WRAPPER_AXI_EQUIVALENCE_PASS";
        report "WRAPPER_SAMPLE_EQUIVALENCE_PASS";
        report "WRAPPER_FIFO_STATUS_EQUIVALENCE_PASS";
        report "WRAPPER_DESCRIPTOR_EQUIVALENCE_PASS";
        report "WRAPPER_ERROR_STATUS_EQUIVALENCE_PASS";

        report "TOTAL_COMPARED_CYCLES=" &
            integer'image(compared_cycles);

        report "TOTAL_WRAPPER_MISMATCHES=0";

        report "WAVEFORM_DDR_32CH_INTEGRATION_TEST_PASS";
        report "WAVEFORM_DDR_SUBSYSTEM_TEST_PASS";

        finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 2 ms;

        assert false
            report "Full DDR integration watchdog expired"
            severity failure;

        wait;

    end process;

end architecture;