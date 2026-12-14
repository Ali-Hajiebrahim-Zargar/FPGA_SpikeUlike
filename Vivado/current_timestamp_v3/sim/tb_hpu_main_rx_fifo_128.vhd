library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_hpu_main_rx_fifo_128 is
end entity;

architecture sim of tb_hpu_main_rx_fifo_128 is

    component RXFIFO_HPU_ZYNQUPLUS is
        port (
            rst           : in  std_logic;
            wr_clk        : in  std_logic;
            rd_clk        : in  std_logic;

            din           : in  std_logic_vector(127 downto 0);
            wr_en         : in  std_logic;
            rd_en         : in  std_logic;

            dout          : out std_logic_vector(127 downto 0);

            full          : out std_logic;
            almost_full   : out std_logic;
            overflow      : out std_logic;

            empty         : out std_logic;
            almost_empty  : out std_logic;
            underflow     : out std_logic;

            rd_data_count : out std_logic_vector(10 downto 0);
            wr_data_count : out std_logic_vector(10 downto 0);

            wr_rst_busy   : out std_logic;
            rd_rst_busy   : out std_logic
        );
    end component;

    signal wr_clk : std_logic := '0';
    signal rd_clk : std_logic := '0';

    signal rst    : std_logic := '1';

    signal din    : std_logic_vector(127 downto 0)
                    := (others => '0');

    signal dout   : std_logic_vector(127 downto 0);

    signal wr_en  : std_logic := '0';
    signal rd_en  : std_logic := '0';

    signal full, almost_full, overflow : std_logic;
    signal empty, almost_empty, underflow : std_logic;

    signal wr_busy, rd_busy : std_logic;

    signal wr_count : std_logic_vector(10 downto 0);
    signal rd_count : std_logic_vector(10 downto 0);

    signal test_pass : std_logic := '0';

    function record_word(n : natural)
        return std_logic_vector is

        variable seq : std_logic_vector(31 downto 0);

    begin

        seq := std_logic_vector(to_unsigned(n,32));

        return
            x"FEDCBA98" &
            seq &
            (x"80000000" xor seq) &
            (x"12340000" xor seq);

    end function;

begin

    wr_clk <= not wr_clk after 5 ns;
    rd_clk <= not rd_clk after 7 ns;

    dut : RXFIFO_HPU_ZYNQUPLUS
        port map (
            rst           => rst,
            wr_clk        => wr_clk,
            rd_clk        => rd_clk,

            din           => din,
            wr_en         => wr_en,
            rd_en         => rd_en,

            dout          => dout,

            full          => full,
            almost_full   => almost_full,
            overflow      => overflow,

            empty         => empty,
            almost_empty  => almost_empty,
            underflow     => underflow,

            rd_data_count => rd_count,
            wr_data_count => wr_count,

            wr_rst_busy   => wr_busy,
            rd_rst_busy   => rd_busy
        );

    monitor_write : process(wr_clk)
    begin

        if rising_edge(wr_clk) then

            if rst = '0' and wr_busy = '0' then

                assert overflow = '0'
                    report "FIFO OVERFLOW"
                    severity failure;

            end if;

        end if;

    end process;

    monitor_read : process(rd_clk)
    begin

        if rising_edge(rd_clk) then

            if rst = '0' and rd_busy = '0' then

                assert underflow = '0'
                    report "FIFO UNDERFLOW"
                    severity failure;

            end if;

        end if;

    end process;

    stimulus : process

        variable written : natural := 0;
        variable held : std_logic_vector(127 downto 0);

        procedure reset_fifo is
        begin

            wr_en <= '0';
            rd_en <= '0';

            rst <= '1';

            wait for 200 ns;
            wait until falling_edge(wr_clk);

            rst <= '0';

            for k in 1 to 500 loop

                wait until falling_edge(wr_clk);

                exit when wr_busy = '0' and
                          rd_busy = '0' and
                          full = '0' and
                          empty = '1';

            end loop;

            assert wr_busy = '0' and rd_busy = '0'
                report "FIFO RESET BUSY TIMEOUT"
                severity failure;

            assert full = '0' and empty = '1'
                report "FIFO RESET STATE FAILURE"
                severity failure;

            wait for 200 ns;

            report "RESET WR_COUNT HEX = " & to_hstring(wr_count);
            report "RESET RD_COUNT HEX = " & to_hstring(rd_count);

            assert not is_x(wr_count) and not is_x(rd_count)
                report "UNKNOWN FIFO RESET COUNT"
                severity failure;

            report "RESET WR_COUNT = " &
                integer'image(to_integer(unsigned(wr_count)));

            report "RESET RD_COUNT = " &
                integer'image(to_integer(unsigned(rd_count)));

            -- PG057 v13.2, Table 3-3:
            -- Symmetric FWFT with accurate data count
            -- reports two write words at empty.

            assert unsigned(wr_count) = 2 and
                   unsigned(rd_count) = 0
                report "FWFT RESET COUNT FAILURE"
                severity failure;

            report "FWFT RESET COUNT SEMANTICS: PASS";

        end procedure;

        procedure write_record(n : natural) is
        begin

            wait until falling_edge(wr_clk);

            assert full = '0'
                report "WRITE ATTEMPT WHILE FULL"
                severity failure;

            din <= record_word(n);
            wr_en <= '1';

            wait until rising_edge(wr_clk);
            wait until falling_edge(wr_clk);

            wr_en <= '0';

        end procedure;

        procedure read_record(n : natural) is
        begin

            wait until falling_edge(rd_clk);

            assert empty = '0'
                report "READ ATTEMPT WHILE EMPTY"
                severity failure;

            assert dout = record_word(n)
                report "128-BIT RECORD OR ORDER MISMATCH"
                severity failure;

            rd_en <= '1';

            wait until rising_edge(rd_clk);
            wait until falling_edge(rd_clk);

            rd_en <= '0';

        end procedure;

    begin

        reset_fifo;

        report "INITIAL FIFO RESET: PASS";

        -- Write eight records, then stop the reader.

        for n in 1 to 8 loop
            write_record(n);
        end loop;

        wait for 300 ns;

        assert empty = '0'
            report "FWFT OUTPUT NOT AVAILABLE"
            severity failure;

        assert dout = record_word(1)
            report "FIRST WORD FALL THROUGH FAILURE"
            severity failure;

        held := dout;

        for k in 1 to 30 loop

            wait until falling_edge(rd_clk);

            assert dout = held
                report "FIFO OUTPUT CHANGED DURING STALL"
                severity failure;

            assert empty = '0'
                report "FIFO BECAME EMPTY DURING STALL"
                severity failure;

        end loop;

        report "FWFT AND BACKPRESSURE: PASS";

        for n in 1 to 8 loop
            read_record(n);
        end loop;

        wait for 300 ns;

        assert empty = '1'
            report "INITIAL FIFO DRAIN FAILURE"
            severity failure;

        report "ALL EIGHT 128-BIT RECORDS: PASS";

        -- Fill FIFO without downstream readout.
        -- FWFT can have extra effective storage.

        wait until falling_edge(wr_clk);

        written := 0;

        while full = '0' and written < 1030 loop

            din <= record_word(10000 + written);
            wr_en <= '1';

            wait until rising_edge(wr_clk);

            written := written + 1;

            wait until falling_edge(wr_clk);

        end loop;

        wr_en <= '0';

        assert full = '1'
            report "FIFO FULL FLAG NOT REACHED"
            severity failure;

        assert written >= 1024
            report "FIFO CAPACITY BELOW NOMINAL DEPTH"
            severity failure;

        report "FULL FIFO ACCEPTED RECORDS = " &
            integer'image(written);

        wait for 300 ns;

        assert full = '1'
            report "FULL FLAG LOST WITHOUT READ"
            severity failure;

        report "FULL WR_COUNT HEX = " & to_hstring(wr_count);
        report "FULL RD_COUNT HEX = " & to_hstring(rd_count);

        assert not is_x(wr_count) and not is_x(rd_count)
            report "UNKNOWN FIFO FULL COUNT"
            severity failure;

        report "FULL WR_COUNT = " &
            integer'image(to_integer(unsigned(wr_count)));

        report "FULL RD_COUNT = " &
            integer'image(to_integer(unsigned(rd_count)));

        assert unsigned(rd_count) > 1023
            report "READ COUNT CANNOT REPRESENT FULL FIFO"
            severity failure;

        assert unsigned(wr_count) > 1023
            report "WRITE COUNT CANNOT REPRESENT FULL FIFO"
            severity failure;

        report "11-BIT DATA COUNTS: PASS";
        report "FULL FIFO CAPACITY: PASS";

        -- Read all stored records in order.

        for n in 0 to written-1 loop
            read_record(10000 + n);
        end loop;

        wait for 300 ns;

        assert empty = '1' and full = '0'
            report "FULL FIFO DRAIN FAILURE"
            severity failure;

        report "DRAIN WR_COUNT HEX = " & to_hstring(wr_count);
        report "DRAIN RD_COUNT HEX = " & to_hstring(rd_count);

        assert not is_x(wr_count) and not is_x(rd_count)
            report "UNKNOWN FIFO DRAIN COUNT"
            severity failure;

        report "DRAIN WR_COUNT = " &
            integer'image(to_integer(unsigned(wr_count)));

        report "DRAIN RD_COUNT = " &
            integer'image(to_integer(unsigned(rd_count)));

        assert unsigned(rd_count) = 0
            report "FINAL READ COUNT FAILURE"
            severity failure;

        -- Allow the documented FWFT write-count offset.
        -- Empty flag and exact record delivery are checked
        -- independently.

        assert unsigned(wr_count) <= 2
            report "FINAL WRITE COUNT OUTSIDE FWFT RANGE"
            severity failure;

        report "FWFT EMPTY COUNT SEMANTICS: PASS";

        report "FULL FIFO RECORD INTEGRITY: PASS";
        report "FULL FIFO EXACTLY ONCE DELIVERY: PASS";

        -- Reset while records are pending.

        write_record(20001);
        write_record(20002);

        wait for 300 ns;

        assert empty = '0'
            report "RESET TEST PRECONDITION FAILURE"
            severity failure;

        reset_fifo;

        assert empty = '1'
            report "PENDING RECORDS NOT FLUSHED"
            severity failure;

        write_record(30001);

        wait for 300 ns;

        read_record(30001);

        wait for 300 ns;

        assert empty = '1'
            report "POST RESET RECOVERY FAILURE"
            severity failure;

        report "RESET FLUSH AND RECOVERY: PASS";

        test_pass <= '1';

        report "HPU_MAIN_RX_FIFO_128_TEST_PASS";

        wait;

    end process;

    watchdog : process
    begin

        wait for 90 us;

        assert test_pass = '1'
            report "FIFO SIMULATION WATCHDOG TIMEOUT"
            severity failure;

        wait;

    end process;

end architecture;