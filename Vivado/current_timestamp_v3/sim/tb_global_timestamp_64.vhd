library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity tb_global_timestamp_64 is
end entity;

architecture sim of tb_global_timestamp_64 is

    signal clk : std_logic := '0';
    signal rst : std_logic := '1';

    signal time64 : std_logic_vector(63 downto 0);
    signal time4  : std_logic_vector(3 downto 0);

begin

    clk <= not clk after 5 ns;

    dut64 : entity work.global_timestamp_64
        generic map (
            G_WIDTH => 64
        )
        port map (
            CLK_I  => clk,
            RST_I  => rst,
            TIME_O => time64
        );

    dut4 : entity work.global_timestamp_64
        generic map (
            G_WIDTH => 4
        )
        port map (
            CLK_I  => clk,
            RST_I  => rst,
            TIME_O => time4
        );

    stimulus : process
    begin

        for i in 1 to 3 loop
            wait until rising_edge(clk);
            wait for 1 ns;

            assert unsigned(time64) = 0
                report "64-bit reset failure"
                severity failure;

            assert unsigned(time4) = 0
                report "4-bit reset failure"
                severity failure;
        end loop;

        report "RESET TEST: PASS";

        rst <= '0';

        for i in 1 to 40 loop
            wait until rising_edge(clk);
            wait for 1 ns;

            assert unsigned(time64) = to_unsigned(i, 64)
                report "64-bit increment failure"
                severity failure;

            assert unsigned(time4) = to_unsigned(i mod 16, 4)
                report "4-bit wrap failure"
                severity failure;
        end loop;

        report "64-BIT INCREMENT TEST: PASS";
        report "COUNTER OVERFLOW TEST: PASS";

        rst <= '1';

        wait until rising_edge(clk);
        wait for 1 ns;

        assert unsigned(time64) = 0
            report "Restart reset failure"
            severity failure;

        assert unsigned(time4) = 0
            report "Restart wrap-counter reset failure"
            severity failure;

        rst <= '0';

        wait until rising_edge(clk);
        wait for 1 ns;

        assert unsigned(time64) = 1
            report "Restart increment failure"
            severity failure;

        assert unsigned(time4) = 1
            report "Restart 4-bit increment failure"
            severity failure;

        report "RESTART TEST: PASS";

        report "GLOBAL_TIMESTAMP_TEST_PASS";

        std.env.stop;
        wait;

    end process;

end architecture sim;