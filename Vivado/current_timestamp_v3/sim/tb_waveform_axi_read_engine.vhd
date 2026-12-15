library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

use std.env.all;

entity tb_waveform_axi_read_engine is
end entity;

architecture sim of tb_waveform_axi_read_engine is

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

    signal rid : std_logic_vector(0 downto 0) := "0";

    signal rdata :
        std_logic_vector(127 downto 0) :=
        (others => '0');

    signal rresp : std_logic_vector(1 downto 0) := "00";

    signal rlast : std_logic := '0';
    signal rvalid : std_logic := '0';
    signal rready : std_logic;

    signal data_out : std_logic_vector(127 downto 0);

    signal valid_samples :
        std_logic_vector(3 downto 0);

    signal data_valid : std_logic;
    signal data_ready : std_logic := '0';
    signal data_last : std_logic;

    signal burst_samples :
        std_logic_vector(7 downto 0);

    signal busy : std_logic;
    signal done : std_logic;

    signal error_code :
        std_logic_vector(2 downto 0);

    signal ar_count : natural := 0;
    signal output_count : natural := 0;
    signal done_count : natural := 0;

    function make_data(
        seed : natural;
        beat : natural
    ) return std_logic_vector is

        variable value :
            std_logic_vector(127 downto 0);

    begin

        for i in 0 to 7 loop

            value(i*16+15 downto i*16) :=
                std_logic_vector(
                    to_unsigned(seed+beat*8+i,16)
                );

        end loop;

        return value;

    end function;

begin

    clk <= not clk after 5 ns;

    dut : entity work.waveform_axi_read_engine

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

            M_AXI_RID => rid,
            M_AXI_RDATA => rdata,
            M_AXI_RRESP => rresp,
            M_AXI_RLAST => rlast,
            M_AXI_RVALID => rvalid,
            M_AXI_RREADY => rready,

            DATA_O => data_out,
            VALID_SAMPLES_O => valid_samples,
            DATA_VALID_O => data_valid,
            DATA_READY_I => data_ready,
            DATA_LAST_O => data_last,

            BURST_SAMPLES_O => burst_samples,

            BUSY_O => busy,
            DONE_O => done,
            ERROR_O => error_code
        );

    monitor : process(clk)
    begin

        if rising_edge(clk) then

            if rst = '1' then

                ar_count <= 0;
                output_count <= 0;
                done_count <= 0;

            else

                if arvalid = '1' and arready = '1' then

                    ar_count <= ar_count+1;

                    assert arid = "0" and
                           arsize = "100" and
                           arburst = "01"

                        report "Incorrect AXI request attributes"
                        severity failure;

                    assert unsigned(arlen) < 16
                        severity failure;

                    assert to_integer(
                        unsigned(araddr(11 downto 0))
                    ) +
                    (to_integer(unsigned(arlen))+1)*16
                    <= 4096

                        report "AXI burst crossed 4 KiB boundary"
                        severity failure;

                end if;

                if data_valid = '1' and
                   data_ready = '1' then

                    output_count <= output_count+1;

                end if;

                if done = '1' then

                    done_count <= done_count+1;

                end if;

                if busy = '1' then

                    assert req_ready = '0'
                        report "Accepted overlapping request"
                        severity failure;

                end if;

            end if;

        end if;

    end process;

    stimulus : process

        procedure submit_request(
            address : std_logic_vector(31 downto 0);
            count : std_logic_vector(31 downto 0)
        ) is
        begin

            wait until falling_edge(clk);

            assert req_ready = '1'
                report "Reader not ready for new request"
                severity failure;

            req_addr <= address;
            req_samples <= count;
            req_valid <= '1';

            wait until rising_edge(clk);

            assert req_ready = '1'
                severity failure;

            wait until falling_edge(clk);

            req_valid <= '0';

        end procedure;


        procedure accept_address(
            address : std_logic_vector(31 downto 0);
            beats : natural
        ) is
        begin

            -- Hold ARREADY low to verify AR stability.

            for k in 1 to 5 loop

                assert arvalid = '1' and
                       araddr = address and
                       unsigned(arlen) =
                           to_unsigned(beats-1,8)

                    report "AR channel stability failure"
                    severity failure;

                assert data_valid = '0'
                    severity failure;

                wait until falling_edge(clk);

            end loop;

            arready <= '1';

            wait until rising_edge(clk);

            assert arvalid = '1'
                severity failure;

            wait until falling_edge(clk);

            arready <= '0';

            assert arvalid = '0'
                report "Repeated AR transaction"
                severity failure;

        end procedure;


        procedure send_response(
            value : std_logic_vector(127 downto 0);
            last : std_logic;
            response : std_logic_vector(1 downto 0) := "00";
            response_id : std_logic_vector(0 downto 0) := "0"
        ) is
        begin

            wait until falling_edge(clk);

            rdata <= value;
            rresp <= response;
            rid <= response_id;
            rlast <= last;
            rvalid <= '1';

            wait until rising_edge(clk);

            assert rready = '1'
                report "Reader failed to receive AXI beat"
                severity failure;

            wait until falling_edge(clk);

            rvalid <= '0';
            rlast <= '0';
            rresp <= "00";
            rid <= "0";

        end procedure;


        procedure check_completion(
            expected_error : std_logic_vector(2 downto 0)
        ) is
        begin

            assert done = '1' and
                   error_code = expected_error

                report "Completion or error code mismatch"
                severity failure;

            assert busy = '0' and req_ready = '1'
                report "Reader did not return to idle"
                severity failure;

            assert data_valid = '0'
                severity failure;

            wait until falling_edge(clk);

            assert done = '0'
                report "DONE pulse repeated"
                severity failure;

        end procedure;


        procedure check_successful_burst(
            address : std_logic_vector(31 downto 0);
            count : natural;
            beats : natural;
            samples : natural;
            seed : natural
        ) is

            variable n : natural;
            variable last : std_logic;

        begin

            submit_request(
                address,
                std_logic_vector(to_unsigned(count,32))
            );

            accept_address(address,beats);

            for i in 0 to beats-1 loop

                last := '0';

                if i = beats-1 then
                    last := '1';
                end if;

                send_response(
                    make_data(seed,i),last
                );

                if i /= beats-1 then

                    assert data_valid = '0'
                        report "Unvalidated burst data leaked"
                        severity failure;

                end if;

            end loop;

            assert unsigned(burst_samples) =
                to_unsigned(samples,8)

                report "Burst sample count mismatch"
                severity failure;

            for i in 0 to beats-1 loop

                n := samples-i*8;

                if n > 8 then
                    n := 8;
                end if;

                -- Hold each output beat for four
                -- cycles before accepting it.

                for stall in 1 to 4 loop

                    assert data_valid = '1' and
                           data_out = make_data(seed,i)

                        report "Output data/order/stability error"
                        severity failure;

                    assert unsigned(valid_samples) =
                        to_unsigned(n,4)

                        report "Incorrect valid sample count"
                        severity failure;

                    assert (data_last = '1') =
                        (i = beats-1)

                        report "Output LAST mismatch"
                        severity failure;

                    assert done = '0'
                        severity failure;

                    wait until falling_edge(clk);

                end loop;

                data_ready <= '1';

                wait until rising_edge(clk);

                assert data_valid = '1' and
                       data_out = make_data(seed,i)
                    severity failure;

                wait until falling_edge(clk);

                data_ready <= '0';

            end loop;

            check_completion("000");

        end procedure;

        variable ar_before : natural;
        variable output_before : natural;

    begin

        wait for 100 ns;
        wait until falling_edge(clk);

        rst <= '0';

        wait until falling_edge(clk);

        -- Test partial beats and full bursts.

        check_successful_burst(
            x"40000000",1,1,1,100
        );

        check_successful_burst(
            x"40000040",9,2,9,200
        );

        check_successful_burst(
            x"40000100",127,16,127,300
        );

        check_successful_burst(
            x"40000200",128,16,128,500
        );

        check_successful_burst(
            x"40000300",129,16,128,700
        );

        report "NORMAL_AXI_READS_PASS";
        report "AR_BACKPRESSURE_STABILITY_PASS";
        report "OUTPUT_BACKPRESSURE_STABILITY_PASS";
        report "PARTIAL_BEAT_SAMPLE_COUNT_PASS";

        -- A 129-sample waveform split at 4 KiB.

        check_successful_burst(
            x"40000FC0",129,4,32,1000
        );

        check_successful_burst(
            x"40001000",97,13,97,1032
        );

        -- Final legal beat inside the DDR pool.

        check_successful_burst(
            x"5FFFFFF0",8,1,8,2000
        );

        report "FOUR_KIB_SPLIT_READ_PASS";
        report "DDR_END_BOUNDARY_READ_PASS";

        -- Invalid requests must produce no AR.

        ar_before := ar_count;

        submit_request(
            x"60000000",x"00000001"
        );
        check_completion("001");

        submit_request(
            x"40000001",x"00000001"
        );
        check_completion("001");

        submit_request(
            x"5FFFFFF0",x"00000009"
        );
        check_completion("001");

        submit_request(
            x"40000000",x"FFFFFFFF"
        );
        check_completion("001");

        submit_request(
            x"40000000",x"00000000"
        );
        check_completion("001");

        assert ar_count = ar_before
            report "Invalid request generated AXI access"
            severity failure;

        report "INVALID_REQUEST_NO_AXI_ACCESS_PASS";

        output_before := output_count;

        -- SLVERR on the second beat of four.

        submit_request(
            x"40002000",x"00000020"
        );

        accept_address(x"40002000",4);

        send_response(make_data(3000,0),'0');

        send_response(
            make_data(3000,1),'0',"10"
        );

        assert error_code = "010" and
               busy = '1' and
               done = '0' and
               data_valid = '0'

            report "RRESP error handling failed"
            severity failure;

        send_response(make_data(3000,2),'0');

        send_response(make_data(3000,3),'1');

        check_completion("010");

        report "SLVERR_DRAIN_AND_DISCARD_PASS";

        -- DECERR on the final beat.

        submit_request(
            x"40002100",x"00000008"
        );

        accept_address(x"40002100",1);

        send_response(
            make_data(4000,0),'1',"11"
        );

        check_completion("010");

        report "DECERR_DISCARD_PASS";

        -- Unexpected transaction ID.

        submit_request(
            x"40002200",x"00000008"
        );

        accept_address(x"40002200",1);

        send_response(
            make_data(5000,0),'1',"00","1"
        );

        check_completion("100");

        report "RID_ERROR_REJECTION_PASS";

        -- Premature RLAST.

        submit_request(
            x"40002300",x"00000020"
        );

        accept_address(x"40002300",4);

        send_response(
            make_data(6000,0),'1'
        );

        check_completion("011");

        report "EARLY_RLAST_REJECTION_PASS";

        -- Missing RLAST at expected final beat.
        -- No new request is allowed until RLAST
        -- arrives on the malformed response.

        submit_request(
            x"40002400",x"00000008"
        );

        accept_address(x"40002400",1);

        send_response(
            make_data(7000,0),'0'
        );

        for k in 1 to 10 loop

            assert error_code = "011" and
                   busy = '1' and
                   req_ready = '0' and
                   data_valid = '0' and
                   done = '0'

                report "Missing RLAST recovery failure"
                severity failure;

            wait until falling_edge(clk);

        end loop;

        send_response(
            make_data(7000,1),'1'
        );

        check_completion("011");

        report "LATE_RLAST_DRAIN_PASS";

        assert output_count = output_before

            report "Failed burst leaked output data"
            severity failure;

        report "NO_FAILED_BURST_DATA_LEAK_PASS";

        -- Confirm recovery after all error cases.

        check_successful_burst(
            x"40003000",17,3,17,8000
        );

        report "READ_ENGINE_ERROR_RECOVERY_PASS";

        wait for 100 ns;

        assert ar_count = 14
            report "Unexpected AXI request count"
            severity failure;

        assert output_count = 72
            report "Unexpected output beat count"
            severity failure;

        assert done_count = 19
            report "Unexpected completion count"
            severity failure;

        report "TOTAL_AXI_REQUESTS=" &
            integer'image(ar_count);

        report "TOTAL_VALIDATED_OUTPUT_BEATS=" &
            integer'image(output_count);

        report "TOTAL_REQUEST_COMPLETIONS=" &
            integer'image(done_count);

        report "WAVEFORM_AXI_READ_ENGINE_TEST_PASS";

        finish;
        wait;

    end process;

    watchdog : process
    begin

        wait for 100 us;

        assert false
            report "AXI reader test watchdog expired"
            severity failure;

        wait;

    end process;

end architecture;