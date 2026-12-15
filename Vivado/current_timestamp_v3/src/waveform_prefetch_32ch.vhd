library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity waveform_prefetch_32ch is

    generic (
        G_DEPTH : positive := 256
    );

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        -- Shared write interface.
        -- Global channel number: 0 through 31.

        PUSH_CHANNEL_I :
            in std_logic_vector(4 downto 0);

        PUSH_DATA_I :
            in std_logic_vector(15 downto 0);

        PUSH_VALID_I : in std_logic;
        PUSH_READY_O : out std_logic;

        -- Four independent read interfaces.
        -- Three local channel bits per bank.

        POP_CHANNELS_I :
            in std_logic_vector(11 downto 0);

        POP_VALID_I :
            in std_logic_vector(3 downto 0);

        POP_READY_O :
            out std_logic_vector(3 downto 0);

        -- Four independent registered responses.

        OUT_CHANNELS_O :
            out std_logic_vector(11 downto 0);

        OUT_DATA_O :
            out std_logic_vector(63 downto 0);

        OUT_VALID_O :
            out std_logic_vector(3 downto 0);

        OUT_READY_I :
            in std_logic_vector(3 downto 0);

        -- Four independent clear interfaces.

        CLEAR_CHANNELS_I :
            in std_logic_vector(11 downto 0);

        CLEAR_VALID_I :
            in std_logic_vector(3 downto 0);

        CLEAR_READY_O :
            out std_logic_vector(3 downto 0);

        -- Global channel zero occupies bits 15:0.

        LEVELS_O :
            out std_logic_vector(511 downto 0);

        EMPTY_O :
            out std_logic_vector(31 downto 0);

        FULL_O :
            out std_logic_vector(31 downto 0)

    );

end entity;


architecture rtl of waveform_prefetch_32ch is

    signal selected_bank :
        natural range 0 to 3;

    signal bank_push_valid :
        std_logic_vector(3 downto 0);

    signal bank_push_ready :
        std_logic_vector(3 downto 0);

begin

    selected_bank <= to_integer(
        unsigned(PUSH_CHANNEL_I(4 downto 3))
    );

    PUSH_READY_O <=
        bank_push_ready(selected_bank);

    banks : for b in 0 to 3 generate

        bank_push_valid(b) <= PUSH_VALID_I
            when selected_bank = b
            else '0';

        fifo_bank : entity work.waveform_prefetch_bank

            generic map (
                G_DEPTH => G_DEPTH
            )

            port map (

                CLK_I => CLK_I,
                RST_I => RST_I,

                PUSH_CHANNEL_I =>
                    PUSH_CHANNEL_I(2 downto 0),

                PUSH_DATA_I => PUSH_DATA_I,

                PUSH_VALID_I =>
                    bank_push_valid(b),

                PUSH_READY_O =>
                    bank_push_ready(b),

                POP_CHANNEL_I =>
                    POP_CHANNELS_I(3*b+2 downto 3*b),

                POP_VALID_I => POP_VALID_I(b),

                POP_READY_O => POP_READY_O(b),

                OUT_CHANNEL_O =>
                    OUT_CHANNELS_O(3*b+2 downto 3*b),

                OUT_DATA_O =>
                    OUT_DATA_O(16*b+15 downto 16*b),

                OUT_VALID_O => OUT_VALID_O(b),

                OUT_READY_I => OUT_READY_I(b),

                CLEAR_CHANNEL_I =>
                    CLEAR_CHANNELS_I(3*b+2 downto 3*b),

                CLEAR_VALID_I => CLEAR_VALID_I(b),

                CLEAR_READY_O => CLEAR_READY_O(b),

                LEVELS_O =>
                    LEVELS_O(128*b+127 downto 128*b),

                EMPTY_O =>
                    EMPTY_O(8*b+7 downto 8*b),

                FULL_O =>
                    FULL_O(8*b+7 downto 8*b)

            );

    end generate;

end architecture;