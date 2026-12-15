library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity dac_ddr_sample_interface is

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        -- One level-sensitive refill request per channel.
        -- The scheduler must retire requests during stop.

        FETCH_WANT_I : in std_logic_vector(7 downto 0);
        FIFO_EMPTY_I : in std_logic_vector(7 downto 0);

        -- Shared bank pop request.
        -- Unaccepted requests may be cancelled only
        -- by the coordinated quiesce mechanism.

        POP_CHANNEL_O : out std_logic_vector(2 downto 0);
        POP_VALID_O   : out std_logic;
        POP_READY_I   : in std_logic;

        -- Registered FIFO response.

        OUT_CHANNEL_I : in std_logic_vector(2 downto 0);
        OUT_DATA_I    : in std_logic_vector(15 downto 0);
        OUT_VALID_I   : in std_logic;
        OUT_READY_O   : out std_logic;

        -- One staging register per DAC channel.

        SAMPLE_DATA_O  : out std_logic_vector(127 downto 0);
        SAMPLE_VALID_O : out std_logic_vector(7 downto 0);
        SAMPLE_TAKE_I  : in std_logic_vector(7 downto 0);

        -- Quiescence must be held until stop completion.
        -- DAC_IDLE_I includes all scheduler/SPI/LDAC
        -- operations belonging to the respective channel.

        QUIESCE_REQ_I : in std_logic_vector(7 downto 0);
        DAC_IDLE_I    : in std_logic_vector(7 downto 0);

        QUIESCENT_O : out std_logic_vector(7 downto 0);

        -- Sticky fail-stop protocol error.

        PROTOCOL_ERROR_O : out std_logic

    );

end entity;

architecture rtl of dac_ddr_sample_interface is

    type state_t is (
        ST_IDLE,
        ST_ISSUE,
        ST_WAIT_RESPONSE
    );

    signal state_r : state_t := ST_IDLE;

    signal cursor_r : natural range 0 to 7 := 0;
    signal owner_r  : natural range 0 to 7 := 0;

    signal data_r : std_logic_vector(127 downto 0)
        := (others => '0');

    signal valid_r : std_logic_vector(7 downto 0)
        := (others => '0');

    signal error_r : std_logic := '0';

    signal sample_valid_s : std_logic_vector(7 downto 0);
    signal pop_valid_s : std_logic;
    signal out_ready_s : std_logic;

begin

    SAMPLE_DATA_O <= data_r;

    -- A stop request immediately blocks delivery of
    -- an uncommitted staged sample to the scheduler.

    sample_valid_s <= valid_r and not QUIESCE_REQ_I
        when RST_I = '0' and error_r = '0'
        else (others => '0');

    SAMPLE_VALID_O <= sample_valid_s;

    POP_CHANNEL_O <=
        std_logic_vector(to_unsigned(owner_r,3));

    pop_valid_s <= '1'
        when RST_I = '0' and
             error_r = '0' and
             state_r = ST_ISSUE and
             QUIESCE_REQ_I(owner_r) = '0'
        else '0';

    POP_VALID_O <= pop_valid_s;

    -- Always retire an already accepted FIFO request.
    -- If its channel is stopping, discard the response.

    out_ready_s <= '1'
        when RST_I = '0' and
             state_r = ST_WAIT_RESPONSE
        else '0';

    OUT_READY_O <= out_ready_s;

    PROTOCOL_ERROR_O <= error_r;

    channel_quiescence : for ch in 0 to 7 generate

    begin

        QUIESCENT_O(ch) <= '1'
            when RST_I = '0' and
                 error_r = '0' and
                 DAC_IDLE_I(ch) = '1' and
                 valid_r(ch) = '0' and
                 (
                     FETCH_WANT_I(ch) = '0' or
                     QUIESCE_REQ_I(ch) = '1'
                 ) and
                 not (
                     state_r /= ST_IDLE and owner_r = ch
                 )
            else '0';

    end generate;

    control : process(CLK_I)

        variable valid_v : std_logic_vector(7 downto 0);

        variable candidate : natural range 0 to 7;
        variable selected : boolean;

    begin

        if rising_edge(CLK_I) then

            if RST_I = '1' then

                state_r <= ST_IDLE;

                cursor_r <= 0;
                owner_r <= 0;

                data_r <= (others => '0');
                valid_r <= (others => '0');

                error_r <= '0';

            else

                valid_v := valid_r;

                -- Discard staged samples on stop.
                -- A normal take is legal only when valid.

                for ch in 0 to 7 loop

                    if QUIESCE_REQ_I(ch) = '1' then

                        valid_v(ch) := '0';

                    elsif SAMPLE_TAKE_I(ch) = '1' and
                          sample_valid_s(ch) = '1' then

                        valid_v(ch) := '0';

                    end if;

                end loop;

                if error_r = '0' then

                    case state_r is

                        when ST_IDLE =>

                            selected := false;

                            -- Skip empty FIFOs and occupied
                            -- staging registers.

                            for offset in 0 to 7 loop

                                candidate :=
                                    (cursor_r+offset) mod 8;

                                if not selected and
                                   FETCH_WANT_I(candidate) = '1' and
                                   FIFO_EMPTY_I(candidate) = '0' and
                                   QUIESCE_REQ_I(candidate) = '0' and
                                   valid_v(candidate) = '0' then

                                    owner_r <= candidate;
                                    state_r <= ST_ISSUE;

                                    selected := true;

                                end if;

                            end loop;

                        when ST_ISSUE =>

                            if QUIESCE_REQ_I(owner_r) = '1' then

                                -- No pop was accepted.
                                -- The lifecycle wrapper also
                                -- blocks this channel.

                                cursor_r <= (owner_r+1) mod 8;
                                state_r <= ST_IDLE;

                            elsif pop_valid_s = '1' and
                                  POP_READY_I = '1' then

                                state_r <= ST_WAIT_RESPONSE;

                            end if;

                        when ST_WAIT_RESPONSE =>

                            if OUT_VALID_I = '1' and
                               out_ready_s = '1' then

                                if OUT_CHANNEL_I /=
                                   std_logic_vector(
                                       to_unsigned(owner_r,3)
                                   ) then

                                    -- Unexpected channel tag.
                                    -- Do not publish this sample.

                                    error_r <= '1';
                                    valid_v := (others => '0');

                                elsif QUIESCE_REQ_I(owner_r) = '0' then

                                    data_r(
                                        16*owner_r+15 downto
                                        16*owner_r
                                    ) <= OUT_DATA_I;

                                    valid_v(owner_r) := '1';

                                end if;

                                cursor_r <= (owner_r+1) mod 8;
                                state_r <= ST_IDLE;

                            end if;

                    end case;

                end if;

                valid_r <= valid_v;

            end if;

        end if;

    end process;

end architecture;
