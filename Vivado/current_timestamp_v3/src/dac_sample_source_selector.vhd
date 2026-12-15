library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity dac_sample_source_selector is

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        -- Independent source configuration per channel.
        -- 0 = legacy BRAM; 1 = PS DDR staged sample.
        --
        -- MODE_SAFE must include scheduler inactivity
        -- and the appropriate DDR lifecycle permission.

        MODE_VALID_I : in std_logic_vector(7 downto 0);
        MODE_DDR_I   : in std_logic_vector(7 downto 0);
        MODE_SAFE_I  : in std_logic_vector(7 downto 0);

        MODE_READY_O : out std_logic_vector(7 downto 0);
        MODE_DONE_O  : out std_logic_vector(7 downto 0);

        SOURCE_DDR_O : out std_logic_vector(7 downto 0);

        QUIESCE_REQ_I : in std_logic_vector(7 downto 0);

        -- Shared scheduler sample request.
        -- Address is used only in BRAM mode.

        REQ_CHANNEL_I : in std_logic_vector(2 downto 0);
        REQ_ADDR_I    : in std_logic_vector(6 downto 0);

        REQ_VALID_I : in std_logic;
        REQ_READY_O : out std_logic;

        -- Original synchronous waveform memory.

        MEM_RD_EN_O      : out std_logic;
        MEM_RD_CHANNEL_O : out std_logic_vector(2 downto 0);
        MEM_RD_ADDR_O    : out std_logic_vector(6 downto 0);

        MEM_RD_DATA_I  : in std_logic_vector(15 downto 0);
        MEM_RD_VALID_I : in std_logic;

        -- DDR sample interface.
        -- The scheduler controls prefetch demand.
        -- Source selection prevents BRAM channels
        -- from consuming DDR samples.

        FETCH_WANT_I : in std_logic_vector(7 downto 0);

        DDR_FETCH_WANT_O :
            out std_logic_vector(7 downto 0);

        DDR_SAMPLE_DATA_I :
            in std_logic_vector(127 downto 0);

        DDR_SAMPLE_VALID_I :
            in std_logic_vector(7 downto 0);

        DDR_SAMPLE_TAKE_O :
            out std_logic_vector(7 downto 0);

        -- One registered response at a time.
        -- Once accepted, a request must be retired.
        -- Stop does not invalidate a committed response.

        RSP_CHANNEL_O : out std_logic_vector(2 downto 0);
        RSP_DATA_O    : out std_logic_vector(15 downto 0);
        RSP_VALID_O   : out std_logic;
        RSP_READY_I   : in std_logic;

        CHANNEL_BUSY_O : out std_logic_vector(7 downto 0)

    );

end entity;

architecture rtl of dac_sample_source_selector is

    type state_t is (
        ST_IDLE,
        ST_WAIT_BRAM,
        ST_RESPONSE
    );

    signal state_r : state_t := ST_IDLE;

    signal source_r : std_logic_vector(7 downto 0)
        := (others => '0');

    signal mode_done_r : std_logic_vector(7 downto 0)
        := (others => '0');

    signal owner_r : natural range 0 to 7 := 0;

    signal response_r : std_logic_vector(15 downto 0)
        := (others => '0');

    signal req_ch : natural range 0 to 7;

    signal mode_ready_s : std_logic_vector(7 downto 0);
    signal mode_fire_s  : std_logic_vector(7 downto 0);

    signal busy_s : std_logic_vector(7 downto 0);

    signal req_ready_s : std_logic;
    signal req_fire_s  : std_logic;

begin

    req_ch <= to_integer(unsigned(REQ_CHANNEL_I));

    SOURCE_DDR_O <= source_r;
    MODE_DONE_O <= mode_done_r;

    channel_controls : for ch in 0 to 7 generate

    begin

        busy_s(ch) <= '1'
            when state_r /= ST_IDLE and owner_r = ch
            else '0';

        -- Source changes are allowed only after
        -- external lifecycle safety and local inactivity.

        mode_ready_s(ch) <= '1'
            when RST_I = '0' and
                 MODE_SAFE_I(ch) = '1' and
                 busy_s(ch) = '0' and
                 QUIESCE_REQ_I(ch) = '0' and
                 FETCH_WANT_I(ch) = '0'
            else '0';

        -- Route prefetch demand only to DDR channels.

        DDR_FETCH_WANT_O(ch) <=
            FETCH_WANT_I(ch) and
            source_r(ch) and
            not QUIESCE_REQ_I(ch) and
            not mode_fire_s(ch)
            when RST_I = '0'
            else '0';

        -- A DDR sample is consumed on the actual
        -- scheduler request handshake, exactly once.

        DDR_SAMPLE_TAKE_O(ch) <= '1'
            when req_fire_s = '1' and
                 req_ch = ch and
                 source_r(ch) = '1'
            else '0';

    end generate;

    CHANNEL_BUSY_O <= busy_s;

    MODE_READY_O <= mode_ready_s;
    mode_fire_s <= MODE_VALID_I and mode_ready_s;

    -- A mode change takes priority over a read
    -- request targeting the same channel.
    --
    -- No BRAM fallback is allowed in DDR mode.

    req_ready_s <= '1'
        when RST_I = '0' and
             state_r = ST_IDLE and
             QUIESCE_REQ_I(req_ch) = '0' and
             mode_fire_s(req_ch) = '0' and
             (
                 source_r(req_ch) = '0' or
                 DDR_SAMPLE_VALID_I(req_ch) = '1'
             )
        else '0';

    REQ_READY_O <= req_ready_s;
    req_fire_s <= REQ_VALID_I and req_ready_s;

    MEM_RD_CHANNEL_O <= REQ_CHANNEL_I;
    MEM_RD_ADDR_O <= REQ_ADDR_I;

    MEM_RD_EN_O <= '1'
        when req_fire_s = '1' and
             source_r(req_ch) = '0'
        else '0';

    RSP_CHANNEL_O <=
        std_logic_vector(to_unsigned(owner_r,3));

    RSP_DATA_O <= response_r;

    RSP_VALID_O <= '1'
        when RST_I = '0' and state_r = ST_RESPONSE
        else '0';

    control : process(CLK_I)
    begin

        if rising_edge(CLK_I) then

            if RST_I = '1' then

                state_r <= ST_IDLE;

                source_r <= (others => '0');
                mode_done_r <= (others => '0');

                owner_r <= 0;
                response_r <= (others => '0');

            else

                mode_done_r <= mode_fire_s;

                for ch in 0 to 7 loop

                    if mode_fire_s(ch) = '1' then
                        source_r(ch) <= MODE_DDR_I(ch);
                    end if;

                end loop;

                case state_r is

                    when ST_IDLE =>

                        if req_fire_s = '1' then

                            owner_r <= req_ch;

                            if source_r(req_ch) = '1' then

                                response_r <=
                                    DDR_SAMPLE_DATA_I(
                                        16*req_ch+15 downto
                                        16*req_ch
                                    );

                                state_r <= ST_RESPONSE;

                            else

                                state_r <= ST_WAIT_BRAM;

                            end if;

                        end if;

                    when ST_WAIT_BRAM =>

                        if MEM_RD_VALID_I = '1' then

                            response_r <= MEM_RD_DATA_I;
                            state_r <= ST_RESPONSE;

                        end if;

                    when ST_RESPONSE =>

                        -- Retire a committed response even
                        -- if quiescence has been requested.

                        if RSP_READY_I = '1' then
                            state_r <= ST_IDLE;
                        end if;

                end case;

            end if;

        end if;

    end process;

end architecture;
