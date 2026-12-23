library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

-- Single-clock elastic FIFO, total advertised capacity includes output register.
-- Packed event: [135:72] start, [71:8] end, [7] polarity, [6:0] address.
-- Synchronous RAM read, no same-address read/write required, no RAM reset.
entity snbl_event_fifo is
    generic (G_DEPTH : positive := 4096);
    port (
        CLK_I, RST_I : in std_logic;
        S_DATA_I : in std_logic_vector(135 downto 0);
        S_VALID_I : in std_logic;
        S_READY_O : out std_logic;
        M_DATA_O : out std_logic_vector(135 downto 0);
        M_VALID_O : out std_logic;
        M_READY_I : in std_logic;
        LEVEL_O : out std_logic_vector(15 downto 0);
        FULL_O : out std_logic
    );
end entity;

architecture rtl of snbl_event_fifo is
    type memory_t is array (0 to G_DEPTH-1) of std_logic_vector(135 downto 0);
    signal mem : memory_t;
    attribute RAM_STYLE : string;
    attribute RAM_STYLE of mem : signal is "block";
    signal wr, rd : natural range 0 to G_DEPTH-1 := 0;
    signal mem_count : natural range 0 to G_DEPTH := 0;
    signal level : natural range 0 to G_DEPTH;
    signal output_r : std_logic_vector(135 downto 0);
    signal output_valid : std_logic := '0';
    signal push, prefetch, consume, input_ready : std_logic;

    function advance(p : natural) return natural is
    begin
        if p = G_DEPTH-1 then return 0; else return p+1; end if;
    end function;
begin
    assert G_DEPTH <= 65535 report "SNBL FIFO depth exceeds level width" severity failure;
    level <= mem_count + 1 when output_valid = '1' else mem_count;
    input_ready <= '1' when RST_I = '0' and level < G_DEPTH else '0';
    S_READY_O <= input_ready;
    M_VALID_O <= output_valid when RST_I = '0' else '0';
    M_DATA_O <= output_r;
    LEVEL_O <= std_logic_vector(to_unsigned(level, 16));
    FULL_O <= '1' when level = G_DEPTH else '0';
    push <= input_ready and S_VALID_I;
    consume <= output_valid and M_READY_I and not RST_I;
    prefetch <= '1' when RST_I = '0' and mem_count > 0 and
                         (output_valid = '0' or consume = '1') else '0';

    -- Independent synchronous RAM write and registered read.
    process(CLK_I)
    begin
        if rising_edge(CLK_I) then
            if push = '1' then mem(wr) <= S_DATA_I; end if;
            if prefetch = '1' then output_r <= mem(rd); end if;
        end if;
    end process;
    process(CLK_I)
    begin
        if rising_edge(CLK_I) then
            if RST_I = '1' then
                wr <= 0;
                rd <= 0;
                mem_count <= 0;
                output_valid <= '0';
            else
                if push = '1' then wr <= advance(wr); end if;
                if prefetch = '1' then
                    rd <= advance(rd);
                    output_valid <= '1';
                elsif consume = '1' then
                    output_valid <= '0';
                end if;
                if push = '1' and prefetch = '0' then
                    mem_count <= mem_count + 1;
                elsif push = '0' and prefetch = '1' then
                    mem_count <= mem_count - 1;
                end if;
            end if;
        end if;
    end process;
end architecture;
