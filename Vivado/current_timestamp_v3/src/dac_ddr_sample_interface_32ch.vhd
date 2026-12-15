library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity dac_ddr_sample_interface_32ch is

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        FETCH_WANT_I : in std_logic_vector(31 downto 0);
        FIFO_EMPTY_I : in std_logic_vector(31 downto 0);

        POP_CHANNELS_O : out std_logic_vector(11 downto 0);
        POP_VALID_O    : out std_logic_vector(3 downto 0);
        POP_READY_I    : in std_logic_vector(3 downto 0);

        OUT_CHANNELS_I : in std_logic_vector(11 downto 0);
        OUT_DATA_I     : in std_logic_vector(63 downto 0);
        OUT_VALID_I    : in std_logic_vector(3 downto 0);
        OUT_READY_O    : out std_logic_vector(3 downto 0);

        SAMPLE_DATA_O  : out std_logic_vector(511 downto 0);
        SAMPLE_VALID_O : out std_logic_vector(31 downto 0);
        SAMPLE_TAKE_I  : in std_logic_vector(31 downto 0);

        QUIESCE_REQ_I : in std_logic_vector(31 downto 0);
        DAC_IDLE_I    : in std_logic_vector(31 downto 0);

        QUIESCENT_O : out std_logic_vector(31 downto 0);

        PROTOCOL_ERROR_O : out std_logic_vector(3 downto 0)

    );

end entity;

architecture rtl of dac_ddr_sample_interface_32ch is
begin

    banks : for b in 0 to 3 generate

    begin

        sample_bank : entity work.dac_ddr_sample_interface

            port map (

                CLK_I => CLK_I,
                RST_I => RST_I,

                FETCH_WANT_I =>
                    FETCH_WANT_I(8*b+7 downto 8*b),

                FIFO_EMPTY_I =>
                    FIFO_EMPTY_I(8*b+7 downto 8*b),

                POP_CHANNEL_O =>
                    POP_CHANNELS_O(3*b+2 downto 3*b),

                POP_VALID_O => POP_VALID_O(b),
                POP_READY_I => POP_READY_I(b),

                OUT_CHANNEL_I =>
                    OUT_CHANNELS_I(3*b+2 downto 3*b),

                OUT_DATA_I =>
                    OUT_DATA_I(16*b+15 downto 16*b),

                OUT_VALID_I => OUT_VALID_I(b),
                OUT_READY_O => OUT_READY_O(b),

                SAMPLE_DATA_O =>
                    SAMPLE_DATA_O(128*b+127 downto 128*b),

                SAMPLE_VALID_O =>
                    SAMPLE_VALID_O(8*b+7 downto 8*b),

                SAMPLE_TAKE_I =>
                    SAMPLE_TAKE_I(8*b+7 downto 8*b),

                QUIESCE_REQ_I =>
                    QUIESCE_REQ_I(8*b+7 downto 8*b),

                DAC_IDLE_I =>
                    DAC_IDLE_I(8*b+7 downto 8*b),

                QUIESCENT_O =>
                    QUIESCENT_O(8*b+7 downto 8*b),

                PROTOCOL_ERROR_O =>
                    PROTOCOL_ERROR_O(b)

            );

    end generate;

end architecture;
