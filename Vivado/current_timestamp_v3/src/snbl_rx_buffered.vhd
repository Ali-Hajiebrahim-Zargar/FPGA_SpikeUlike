library ieee;
use ieee.std_logic_1164.all;

-- First integration layer; logical rails only, not a physical pin controller.
-- FIFO + decoder pending register hold up to G_FIFO_DEPTH + 1 completed events.
entity snbl_rx_buffered is
    generic (G_FIFO_DEPTH : positive := 4096);
    port (
        CLK_I, RST_I : in std_logic;
        TIME_I : in std_logic_vector(63 downto 0);
        RAIL_I : in std_logic_vector(3 downto 0);
        ENABLE_O : out std_logic;
        EVENT_DATA_O : out std_logic_vector(135 downto 0);
        EVENT_VALID_O : out std_logic;
        EVENT_READY_I : in std_logic;
        FIFO_LEVEL_O : out std_logic_vector(15 downto 0);
        FIFO_FULL_O : out std_logic;
        FAULT_O : out std_logic;
        FAULT_CODE_O : out std_logic_vector(1 downto 0)
    );
end entity;
architecture rtl of snbl_rx_buffered is
    signal valid, ready, polarity : std_logic;
    signal addr : std_logic_vector(6 downto 0);
    signal ts, te : std_logic_vector(63 downto 0);
    signal packed : std_logic_vector(135 downto 0);
begin
    packed <= ts & te & polarity & addr;
    decoder : entity work.snbl_rx_decoder
        port map (CLK_I=>CLK_I, RST_I=>RST_I, TIME_I=>TIME_I,
                  RAIL_I=>RAIL_I, ENABLE_O=>ENABLE_O,
                  EVENT_VALID_O=>valid, EVENT_READY_I=>ready,
                  EVENT_ADDRESS_O=>addr, EVENT_POLARITY_O=>polarity,
                  EVENT_START_O=>ts, EVENT_END_O=>te,
                  FAULT_O=>FAULT_O, FAULT_CODE_O=>FAULT_CODE_O);
    fifo : entity work.snbl_event_fifo
        generic map (G_DEPTH=>G_FIFO_DEPTH)
        port map (CLK_I=>CLK_I, RST_I=>RST_I, S_DATA_I=>packed,
                  S_VALID_I=>valid, S_READY_O=>ready,
                  M_DATA_O=>EVENT_DATA_O, M_VALID_O=>EVENT_VALID_O,
                  M_READY_I=>EVENT_READY_I, LEVEL_O=>FIFO_LEVEL_O,
                  FULL_O=>FIFO_FULL_O);
end architecture;
