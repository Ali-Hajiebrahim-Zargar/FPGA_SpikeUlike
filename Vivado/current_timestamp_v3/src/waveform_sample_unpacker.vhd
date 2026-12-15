library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity waveform_sample_unpacker is

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        -- Validated output from AXI read engine.

        S_DATA_I :
            in std_logic_vector(127 downto 0);

        S_VALID_SAMPLES_I :
            in std_logic_vector(3 downto 0);

        S_VALID_I : in std_logic;
        S_READY_O : out std_logic;

        -- Last beat of the current AXI burst.

        S_LAST_I : in std_logic;

        -- Sequential 16-bit sample output.

        M_DATA_O :
            out std_logic_vector(15 downto 0);

        M_VALID_O : out std_logic;
        M_READY_I : in std_logic;

        -- Asserted only for the final valid sample
        -- of an input beat marked LAST.
        -- This is a burst boundary, not necessarily
        -- the end of the waveform.

        M_LAST_O : out std_logic;

        -- Pulse for each accepted invalid input beat.
        -- Invalid counts are discarded.

        ERROR_O : out std_logic

    );

end entity;


architecture rtl of waveform_sample_unpacker is

    signal shift_r :
        std_logic_vector(127 downto 0) :=
        (others => '0');

    signal remaining_r :
        natural range 0 to 8 := 0;

    signal last_r : std_logic := '0';

    signal error_r : std_logic := '0';

    signal input_ready : std_logic;

begin

    -- Accept a replacement beat on the same edge
    -- that consumes the last sample of this beat.

    input_ready <= '1'
        when RST_I = '0' and
        (
            remaining_r = 0 or
            (
                remaining_r = 1 and
                M_READY_I = '1'
            )
        )
        else '0';

    S_READY_O <= input_ready;

    M_VALID_O <= '1'
        when remaining_r > 0 and RST_I = '0'
        else '0';

    M_DATA_O <= shift_r(15 downto 0);

    M_LAST_O <= '1'
        when remaining_r = 1 and
             last_r = '1' and
             RST_I = '0'
        else '0';

    ERROR_O <= error_r;

    control : process(CLK_I)

        variable new_count : natural range 0 to 15;

    begin

        if rising_edge(CLK_I) then

            error_r <= '0';

            if RST_I = '1' then

                shift_r <= (others => '0');
                remaining_r <= 0;
                last_r <= '0';

            else

                -- Consume the current sample.

                if remaining_r > 0 and
                   M_READY_I = '1' then

                    shift_r <=
                        x"0000" &
                        shift_r(127 downto 16);

                    remaining_r <= remaining_r-1;

                    if remaining_r = 1 then
                        last_r <= '0';
                    end if;

                end if;

                -- Input acceptance has priority over
                -- shifting when both handshakes occur.

                if S_VALID_I = '1' and
                   input_ready = '1' then

                    new_count :=
                        to_integer(
                            unsigned(S_VALID_SAMPLES_I)
                        );

                    if new_count >= 1 and
                       new_count <= 8 then

                        shift_r <= S_DATA_I;
                        remaining_r <= new_count;
                        last_r <= S_LAST_I;

                    else

                        shift_r <= (others => '0');
                        remaining_r <= 0;
                        last_r <= '0';
                        error_r <= '1';

                    end if;

                end if;

            end if;

        end if;

    end process;

end architecture;