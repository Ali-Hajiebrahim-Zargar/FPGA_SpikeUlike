library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

use std.env.all;

use work.waveform_ddr_pkg.all;

entity tb_waveform_ddr_read_integration is
end entity;

architecture sim of tb_waveform_ddr_read_integration is

    constant FIRST_ADDRESS : wf_u32 :=
        x"40000FC0";

    constant FIRST_COUNT : natural := 5003;

    constant RECOVERY_ADDRESS : wf_u32 :=
        x"40004000";

    constant RECOVERY_COUNT : natural := 17;

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal req_addr :
        std_logic_vector(31 downto 0) :=
        (others => '0');

    signal req_samples :
        std_logic_vector(31 downto 0) :=
        (others => '0');

    signal req_valid : std_logic := '0';
    signal req_ready : std_logic;

    signal arid : std_logic_vector(0 downto 0);
    signal araddr : std_logic_vector(31 downto 0);
    signal arlen : std_logic_vector(7 downto 0);

    signal arsize : std_logic_vector(2 downto 0);
    signal arburst : std_logic_vector(1 downto 0);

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

    signal beat_data :
        std_logic_vector(127 downto 0);

    signal beat_samples :
        std_logic_vector(3 downto 0);

    signal beat_valid : std_logic;
    signal beat_ready : std_logic;
    signal beat_last : std_logic;

    signal burst_samples :
        std_logic_vector(7 downto 0);

    signal reader_busy : std_logic;
    signal reader_done : std_logic;

    signal reader_error :
        std_logic_vector(2 downto 0);

    signal sample_data :
        std_logic_vector(15 downto 0);

    signal sample_valid : std_logic;
    signal sample_ready : std_logic := '0';
    signal sample_last : std_logic;

    signal unpacker_error : std_logic;

    -- 0: primary waveform
    -- 1: failed burst
    -- 2: recovery waveform

    signal phase : natural range 0 to 2 := 0;

    signal ar_count : natural := 0;
    signal axi_read_beats : natural := 0;
    signal validated_beats : natural := 0;
    signal output_samples : natural := 0;
    signal output_last_count : natural := 0;
    signal done_count : natural := 0;

    signal stalled_cycles : natural := 0;
    signal overlapping_requests : natural := 0;

    signal error_completions : natural := 0;

    -- Deterministic non-periodic test data over
    -- the selected waveform address range.

    function memory_sample(
        address : wf_u32
    ) return std_logic_vector is

        variable index : natural;
        variable value : natural;

    begin

        index := to_integer(
            address-WF_DDR_BASE
        )/2;

        value := (
            index*37 +
            (index mod 97)*113 +
            1234
        ) mod 50000;

        return std_logic_vector(
            to_unsigned(value,16)
        );

    end function;

    function memory_beat(
        address : wf_u32;
        valid_lanes : natural
    ) return std_logic_vector is

        variable data :
            std_logic_vector(127 downto 0);

    begin

        for lane in 0 to 7 loop

            if lane < valid_lanes then

                data(16*lane+15 downto 16*lane) :=
                    memory_sample(
                        address+
                        to_unsigned(2*lane,32)
                    );

            else

                -- Sentinel in unused sample lanes.

                data(16*lane+15 downto 16*lane) :=
                    x"DEAD";

            end if;

        end loop;

        return data;

    end function;

begin

    clk <= not clk after 5 ns;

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
            VALID_SAMPLES_O => beat_samples,
            DATA_VALID_O => beat_valid,
            DATA_READY_I => beat_ready,
            DATA_LAST_O => beat_last,

            BURST_SAMPLES_O => burst_samples,

            BUSY_O => reader_busy,
            DONE_O => reader_done,
            ERROR_O => reader_error

        );

    unpacker : entity work.waveform_sample_unpacker

        port map (

            CLK_I => clk,
            RST_I => rst,

            S_DATA_I => beat_data,
            S_VALID_SAMPLES_I => beat_samples,
            S_VALID_I => beat_valid,
            S_READY_O => beat_ready,
            S_LAST_I => beat_last,

            M_DATA_O => sample_data,
            M_VALID_O => sample_valid,
            M_READY_I => sample_ready,
            M_LAST_O => sample_last,

            ERROR_O => unpacker_error

        );

    -- Apply initial and recurring receiver stalls.

    downstream : process

        variable cycle : natural := 0;

    begin

        wait until falling_edge(clk);

        if rst = '1' then

            cycle := 0;
            sample_ready <= '0';

        else

            cycle := cycle+1;

            if cycle <= 40 then

                sample_ready <= '0';

            elsif cycle mod 200 < 20 then

                sample_ready <= '0';

            elsif cycle mod 7 < 5 then

                sample_ready <= '1';

            else

                sample_ready <= '0';

            end if;

        end if;

    end process;

    scoreboard : process(clk)

        variable n : natural;
        variable expected_address : wf_u32;

        variable expected_last : std_logic;

        variable was_stalled : boolean := false;

        variable saved_sample :
            std_logic_vector(15 downto 0);

        variable saved_last : std_logic;

        variable beat_was_stalled : boolean := false;

        variable saved_beat :
            std_logic_vector(127 downto 0);

        variable saved_count :
            std_logic_vector(3 downto 0);

        variable saved_beat_last : std_logic;

    begin

        if rising_edge(clk) then

            if rst = '1' then

                ar_count <= 0;
                axi_read_beats <= 0;
                validated_beats <= 0;
                output_samples <= 0;
                output_last_count <= 0;
                done_count <= 0;

                stalled_cycles <= 0;
                overlapping_requests <= 0;
                error_completions <= 0;

                was_stalled := false;
                beat_was_stalled := false;

            else

                assert unpacker_error = '0'
                    report "Unexpected unpacker error"
                    severity failure;

                if req_valid = '1' and
                   req_ready = '1' and
                   sample_valid = '1' then

                    overlapping_requests <=
                        overlapping_requests+1;

                end if;

                if arvalid = '1' and
                   arready = '1' then

                    ar_count <= ar_count+1;

                    assert arid = "0" and
                           arsize = "100" and
                           arburst = "01"

                        report "Invalid AXI attributes"
                        severity failure;

                    assert unsigned(arlen) < 16
                        severity failure;

                    assert unsigned(araddr) >=
                           WF_DDR_BASE
                        severity failure;

                    assert resize(
                        unsigned(araddr),64
                    ) + to_unsigned(
                        (
                            to_integer(
                                unsigned(arlen)
                            )+1
                        )*16,64
                    ) <= resize(WF_DDR_LIMIT,64)

                        report "AXI address outside waveform pool"
                        severity failure;

                    assert to_integer(
                        unsigned(araddr(11 downto 0))
                    ) + (
                        to_integer(unsigned(arlen))+1
                    )*16 <= 4096

                        report "AXI burst crossed 4 KiB"
                        severity failure;

                end if;

                if rvalid = '1' and
                   rready = '1' then

                    axi_read_beats <=
                        axi_read_beats+1;

                end if;

                if reader_done = '1' then

                    done_count <= done_count+1;

                    if reader_error /= "000" then

                        error_completions <=
                            error_completions+1;

                    end if;

                end if;

                -- Verify stability between the reader
                -- and unpacker under backpressure.

                if beat_was_stalled then

                    assert beat_valid = '1' and
                           beat_data = saved_beat and
                           beat_samples = saved_count and
                           beat_last = saved_beat_last

                        report "Reader output changed while stalled"
                        severity failure;

                end if;

                beat_was_stalled :=
                    beat_valid = '1' and
                    beat_ready = '0';

                saved_beat := beat_data;
                saved_count := beat_samples;
                saved_beat_last := beat_last;

                if beat_valid = '1' and
                   beat_ready = '1' then

                    validated_beats <=
                        validated_beats+1;

                    assert unsigned(beat_samples) >= 1
                        and unsigned(beat_samples) <= 8

                        report "Invalid sample count from reader"
                        severity failure;

                end if;

                -- No data from a failed burst may
                -- reach either output interface.

                if phase = 1 then

                    assert beat_valid = '0' and
                           sample_valid = '0'

                        report "Failed AXI burst leaked data"
                        severity failure;

                end if;

                -- Verify the unpacker's output remains
                -- stable whenever the receiver stalls.

                if was_stalled then

                    assert sample_valid = '1' and
                           sample_data = saved_sample and
                           sample_last = saved_last

                        report "Sample changed under backpressure"
                        severity failure;

                end if;

                was_stalled :=
                    sample_valid = '1' and
                    sample_ready = '0';

                saved_sample := sample_data;
                saved_last := sample_last;

                if was_stalled then

                    stalled_cycles <=
                        stalled_cycles+1;

                end if;

                if sample_valid = '1' and
                   sample_ready = '1' then

                    expected_last := '0';

                    if phase = 0 then

                        n := output_samples;

                        assert n < FIRST_COUNT
                            report "Unexpected extra sample"
                            severity failure;

                        expected_address :=
                            FIRST_ADDRESS+
                            to_unsigned(n*2,32);

                        -- First burst has 32 samples.
                        -- Subsequent full bursts have 128.
                        -- Last burst has 107 samples.

                        if n+1 = 32 or
                           n+1 = FIRST_COUNT then

                            expected_last := '1';

                        elsif n+1 > 32 then

                            if (n+1-32) mod 128 = 0 then

                                expected_last := '1';

                            end if;

                        end if;

                    elsif phase = 2 then

                        n := output_samples-FIRST_COUNT;

                        assert n < RECOVERY_COUNT
                            severity failure;

                        expected_address :=
                            RECOVERY_ADDRESS+
                            to_unsigned(n*2,32);

                        if n+1 = RECOVERY_COUNT then

                            expected_last := '1';

                        end if;

                    else

                        assert false
                            report "Output during failed-burst phase"
                            severity failure;

                    end if;

                    assert sample_data =
                        memory_sample(expected_address)

                        report "Sample value or sequence mismatch"
                        severity failure;

                    assert sample_data /= x"DEAD"
                        report "Padding sample leaked"
                        severity failure;

                    assert sample_last = expected_last
                        report "Burst boundary mismatch"
                        severity failure;

                    output_samples <=
                        output_samples+1;

                    if sample_last = '1' then

                        output_last_count <=
                            output_last_count+1;

                    end if;

                end if;

            end if;

        end if;

    end process;

    stimulus : process

        procedure run_burst(
            address : wf_u32;
            remaining : natural;
            expected_beats : natural;
            expected_samples : natural;
            inject_error : boolean := false
        ) is

            variable lanes : natural;
            variable complete : boolean := false;

        begin

            assert req_ready = '1'
                report "Reader not ready for burst"
                severity failure;

            req_addr <= std_logic_vector(address);

            req_samples <= std_logic_vector(
                to_unsigned(remaining,32)
            );

            req_valid <= '1';

            wait until rising_edge(clk);

            assert req_ready = '1'
                severity failure;

            wait until falling_edge(clk);

            req_valid <= '0';

            -- Simulate delayed AXI address acceptance.

            for k in 1 to 3 loop

                assert arvalid = '1' and
                       araddr = std_logic_vector(address)
                       and (to_integer(unsigned(arlen)) + 1 = expected_beats)

                    report "Unexpected planned AXI burst"
                    severity failure;

                wait until falling_edge(clk);

            end loop;

            arready <= '1';

            wait until rising_edge(clk);

            assert arvalid = '1'
                severity failure;

            wait until falling_edge(clk);

            arready <= '0';

            -- Simulated DDR4 response with variable
            -- latency between beats.

            for i in 0 to 15 loop

                exit when i >= expected_beats;

                if i mod 3 = 0 then

                    wait until falling_edge(clk);

                end if;

                lanes := expected_samples-i*8;

                if lanes > 8 then
                    lanes := 8;
                end if;

                rdata <= memory_beat(
                    address+to_unsigned(i*16,32),
                    lanes
                );

                rlast <= '0';

                if i + 1 = expected_beats then
                    rlast <= '1';
                end if;

                rresp <= "00";

                if inject_error and i = 2 then

                    rresp <= "10";

                end if;

                rvalid <= '1';

                wait until rising_edge(clk);

                assert rready = '1'
                    report "AXI read response not accepted"
                    severity failure;

                wait until falling_edge(clk);

                rvalid <= '0';
                rlast <= '0';
                rresp <= "00";

            end loop;

            -- The reader finishes after handing all
            -- validated beats to the unpacker.
            --
            -- Its final beat may still be unpacking.

            for k in 0 to 10000 loop

                if reader_done = '1' then

                    complete := true;
                    exit;

                end if;

                wait until falling_edge(clk);

            end loop;

            assert complete
                report "Reader completion timeout"
                severity failure;

            assert req_ready = '1' and
                   reader_busy = '0'

                report "Reader failed to return to idle"
                severity failure;

            if inject_error then

                assert reader_error = "010"
                    report "Incorrect integrated error code"
                    severity failure;

            else

                assert reader_error = "000"
                    severity failure;

                assert unsigned(burst_samples) =
                       to_unsigned(expected_samples,8)

                    report "Reader burst sample total mismatch"
                    severity failure;

            end if;

        end procedure;

        procedure wait_for_drain(
            expected : natural
        ) is

            variable complete : boolean := false;

        begin

            for k in 0 to 10000 loop

                wait until falling_edge(clk);

                if output_samples = expected and
                   sample_valid = '0' and
                   beat_valid = '0' then

                    complete := true;
                    exit;

                end if;

            end loop;

            assert complete
                report "Integrated pipeline drain timeout"
                severity failure;

        end procedure;

        variable address : wf_u32;
        variable remaining : natural;

        variable beats : natural;
        variable samples : natural;

        variable page_offset : natural;

        variable planned_bursts : natural := 0;
        variable planned_beats : natural := 0;

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        rst <= '0';

        wait until falling_edge(clk);

        address := FIRST_ADDRESS;
        remaining := FIRST_COUNT;

        assert wf_descriptor_valid(
            address,
            to_unsigned(remaining,32)
        )
            severity failure;

        -- The testbench independently determines
        -- the expected size of each burst.

        while remaining > 0 loop

            beats := 0;
            samples := 0;

            page_offset :=
                to_integer(address(11 downto 0));

            for k in 0 to 15 loop

                exit when samples = remaining;

                exit when page_offset+k*16+15 > 4095;

                beats := beats+1;

                for lane in 0 to 7 loop

                    if samples < remaining then

                        samples := samples+1;

                    end if;

                end loop;

            end loop;

            assert beats > 0 and samples > 0
                severity failure;

            run_burst(
                address,
                remaining,
                beats,
                samples
            );

            address :=
                address+to_unsigned(beats*16,32);

            remaining :=
                remaining-samples;

            planned_bursts :=
                planned_bursts+1;

            planned_beats :=
                planned_beats+beats;

        end loop;

        wait_for_drain(FIRST_COUNT);

        assert planned_bursts = 40 and
               planned_beats = 626
            severity failure;

        assert ar_count = 40 and
               validated_beats = 626 and
               axi_read_beats = 626
            severity failure;

        assert output_samples = 5003 and
               output_last_count = 40
            severity failure;

        assert done_count = 40
            severity failure;

        assert stalled_cycles > 100
            report "Insufficient stall coverage"
            severity failure;

        assert overlapping_requests > 0

            report "No overlap between successive bursts"
            severity failure;

        report "LONG_WAVEFORM_SAMPLES=5003";
        report "LONG_WAVEFORM_BURSTS=40";
        report "LONG_WAVEFORM_BEATS=626";

        report "LONG_WAVEFORM_EXACT_SEQUENCE_PASS";
        report "MULTIPLE_FOUR_KIB_BOUNDARIES_PASS";
        report "FINAL_PADDING_REMOVAL_PASS";
        report "INTEGRATED_BACKPRESSURE_PASS";
        report "BURST_TO_BURST_OVERLAP_PASS";

        -- Inject SLVERR after two successful
        -- response beats in the same burst.

        phase <= 1;

        run_burst(
            x"40003000",
            32,
            4,
            32,
            true
        );

        for k in 1 to 20 loop

            wait until falling_edge(clk);

            assert output_samples = FIRST_COUNT
                severity failure;

            assert validated_beats = 626
                severity failure;

        end loop;

        assert error_completions = 1
            severity failure;

        report "FAILED_BURST_INTEGRATED_DISCARD_PASS";

        -- Read a different waveform after the error.

        phase <= 2;

        run_burst(
            RECOVERY_ADDRESS,
            RECOVERY_COUNT,
            3,
            RECOVERY_COUNT
        );

        wait_for_drain(
            FIRST_COUNT+RECOVERY_COUNT
        );

        for k in 1 to 20 loop

            wait until falling_edge(clk);

            assert sample_valid = '0' and
                   beat_valid = '0'

                report "Unexpected data after final drain"
                severity failure;

        end loop;

        assert ar_count = 42
            severity failure;

        assert axi_read_beats = 633
            severity failure;

        assert validated_beats = 629
            severity failure;

        assert output_samples = 5020
            severity failure;

        assert output_last_count = 41
            severity failure;

        assert done_count = 42 and
               error_completions = 1
            severity failure;

        assert reader_error = "000"
            severity failure;

        report "INTEGRATED_ERROR_RECOVERY_PASS";
        report "ZERO_MISSING_OR_DUPLICATED_SAMPLES_PASS";

        report "TOTAL_AXI_REQUESTS=" &
            integer'image(ar_count);

        report "TOTAL_AXI_READ_BEATS=" &
            integer'image(axi_read_beats);

        report "TOTAL_VALIDATED_BEATS=" &
            integer'image(validated_beats);

        report "TOTAL_OUTPUT_SAMPLES=" &
            integer'image(output_samples);

        report "TOTAL_OUTPUT_BURST_LAST=" &
            integer'image(output_last_count);

        report "TOTAL_COMPLETIONS=" &
            integer'image(done_count);

        report "TOTAL_ERROR_COMPLETIONS=" &
            integer'image(error_completions);

        report "TOTAL_STALLED_CYCLES=" &
            integer'image(stalled_cycles);

        report "TOTAL_OVERLAPPING_REQUESTS=" &
            integer'image(overlapping_requests);

        report "WAVEFORM_DDR_READ_INTEGRATION_TEST_PASS";

        finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 500 us;

        assert false
            report "DDR integration watchdog expired"
            severity failure;

        wait;

    end process;

end architecture;