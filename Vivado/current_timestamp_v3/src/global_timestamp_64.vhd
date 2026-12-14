library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity global_timestamp_64 is
    generic (
        G_WIDTH : positive := 64
    );
    port (
        CLK_I  : in  std_logic;
        RST_I  : in  std_logic;
        TIME_O : out std_logic_vector(G_WIDTH-1 downto 0)
    );
end entity global_timestamp_64;

architecture rtl of global_timestamp_64 is

    signal timestamp_r : unsigned(G_WIDTH-1 downto 0)
        := (others => '0');

begin

    TIME_O <= std_logic_vector(timestamp_r);

    process(CLK_I)
    begin
        if rising_edge(CLK_I) then
            if RST_I = '1' then
                timestamp_r <= (others => '0');
            else
                timestamp_r <= timestamp_r + 1;
            end if;
        end if;
    end process;

end architecture rtl;