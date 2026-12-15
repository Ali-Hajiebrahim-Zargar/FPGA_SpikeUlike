library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity waveform_playback_progress is

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        -- Descriptor configuration.
        -- Memory-range validation is external.

        LOAD_TOTAL_I : in std_logic_vector(31 downto 0);
        LOAD_VALID_I : in std_logic;
        LOAD_READY_O : out std_logic;
        LOAD_DONE_O : out std_logic;
        LOAD_ERROR_O : out std_logic;

        -- Permission from the external lifecycle
        -- and memory allocation logic.

        REUSE_SAFE_I : in std_logic;

        START_VALID_I : in std_logic;
        START_READY_O : out std_logic;

        STOP_REQUEST_I : in std_logic;

        -- A pulse for each actual accepted data sample.
        -- Zero-write stop frames are excluded.

        SAMPLE_ACCEPT_I : in std_logic;

        -- A pulse for each committed data sample
        -- applied by the DAC LDAC operation.

        SAMPLE_APPLIED_I : in std_logic;

        -- External acknowledgement of completed
        -- scheduler/DDR/FIFO lifecycle cleanup.

        DRAIN_SAFE_I : in std_logic;

        SAMPLE_ADMIT_O : out std_logic;

        TOTAL_O : out std_logic_vector(31 downto 0);
        ACCEPTED_O : out std_logic_vector(31 downto 0);
        APPLIED_O : out std_logic_vector(31 downto 0);
        REMAINING_O : out std_logic_vector(31 downto 0);

        INFLIGHT_O : out std_logic;

        ARMED_O : out std_logic;
        RUNNING_O : out std_logic;
        STOPPING_O : out std_logic;
        STOPPED_O : out std_logic;

        FINISHED_O : out std_logic;
        FINISHED_PULSE_O : out std_logic;

        PROTOCOL_ERROR_O : out std_logic;
        LOOP_ENABLE_I : in std_logic := '0'
    );

end entity;

architecture rtl of waveform_playback_progress is

    type state_t is (
        ST_EMPTY,
        ST_ARMED,
        ST_RUNNING,
        ST_STOPPING,
        ST_FINISHED,
        ST_STOPPED,
        ST_FAULT
    );

    signal state_r : state_t := ST_EMPTY;

    signal total_r : unsigned(31 downto 0)
        := (others => '0');

    signal accepted_r : unsigned(31 downto 0)
        := (others => '0');

    signal applied_r : unsigned(31 downto 0)
        := (others => '0');

    signal load_done_r : std_logic := '0';
    signal load_error_r : std_logic := '0';
    signal finished_pulse_r : std_logic := '0';

    signal load_ready_s : std_logic;
    signal start_ready_s : std_logic;
    signal sample_admit_s : std_logic;
    signal inflight_s : std_logic;

begin

    inflight_s <= '1'
        when accepted_r /= applied_r
        else '0';

    -- A new descriptor may only replace an old one
    -- after external reuse permission.

    load_ready_s <= '1'
        when RST_I = '0' and
             STOP_REQUEST_I = '0' and
             REUSE_SAFE_I = '1' and
             inflight_s = '0' and
             (
                 state_r = ST_EMPTY or
                 state_r = ST_STOPPED or
                 state_r = ST_FINISHED
             )
        else '0';

    start_ready_s <= '1'
        when RST_I = '0' and
             state_r = ST_ARMED and
             STOP_REQUEST_I = '0'
        else '0';

    -- At most one accepted but not yet applied
    -- sample per channel.
    --
    -- No additional sample may be accepted
    -- after the final sample has been reserved.

    sample_admit_s <= '1'
        when RST_I = '0' and
             state_r = ST_RUNNING and
             STOP_REQUEST_I = '0' and
             inflight_s = '0' and
             accepted_r < total_r
        else '0';

    LOAD_READY_O <= load_ready_s;
    START_READY_O <= start_ready_s;
    SAMPLE_ADMIT_O <= sample_admit_s;

    LOAD_DONE_O <= load_done_r;
    LOAD_ERROR_O <= load_error_r;

    TOTAL_O <= std_logic_vector(total_r);
    ACCEPTED_O <= std_logic_vector(accepted_r);
    APPLIED_O <= std_logic_vector(applied_r);

    -- Remaining samples not yet applied.
    -- Includes any committed in-flight sample.

    REMAINING_O <=
        std_logic_vector(total_r-applied_r);

    INFLIGHT_O <= inflight_s;

    ARMED_O <= '1'
        when state_r = ST_ARMED else '0';

    RUNNING_O <= '1'
        when state_r = ST_RUNNING else '0';

    STOPPING_O <= '1'
        when state_r = ST_STOPPING else '0';

    STOPPED_O <= '1'
        when state_r = ST_STOPPED else '0';

    FINISHED_O <= '1'
        when state_r = ST_FINISHED else '0';

    FINISHED_PULSE_O <= finished_pulse_r;

    PROTOCOL_ERROR_O <= '1'
        when state_r = ST_FAULT else '0';

    progress : process(CLK_I)

        variable bad_accept_v : boolean;
        variable bad_apply_v : boolean;

    begin

        if rising_edge(CLK_I) then

            if RST_I = '1' then

                state_r <= ST_EMPTY;

                total_r <= (others => '0');
                accepted_r <= (others => '0');
                applied_r <= (others => '0');

                load_done_r <= '0';
                load_error_r <= '0';
                finished_pulse_r <= '0';

            else

                load_done_r <= '0';
                load_error_r <= '0';
                finished_pulse_r <= '0';

                bad_accept_v :=
                    SAMPLE_ACCEPT_I = '1' and
                    sample_admit_s = '0';

                bad_apply_v :=
                    SAMPLE_APPLIED_I = '1' and
                    (
                        inflight_s = '0' or
                        (
                            state_r /= ST_RUNNING and
                            state_r /= ST_STOPPING
                        )
                    );

                -- Protocol faults are fail-stop.
                -- Do not silently duplicate, wrap,
                -- or fabricate a sample event.

                if state_r = ST_FAULT then

                    null;

                elsif bad_accept_v or bad_apply_v then

                    state_r <= ST_FAULT;

                elsif LOAD_VALID_I = '1' and
                      load_ready_s = '1' then

                    if unsigned(LOAD_TOTAL_I) = 0 then

                        load_error_r <= '1';

                    else

                        total_r <= unsigned(LOAD_TOTAL_I);

                        accepted_r <= (others => '0');
                        applied_r <= (others => '0');

                        state_r <= ST_ARMED;
                        load_done_r <= '1';

                    end if;

                else

                    if SAMPLE_ACCEPT_I = '1' then

                        accepted_r <= accepted_r+1;

                    end if;

                    if SAMPLE_APPLIED_I = '1' then

                        applied_r <= applied_r+1;

                    end if;

                    case state_r is

                        when ST_EMPTY =>

                            null;

                        when ST_ARMED =>

                            if STOP_REQUEST_I = '1' then

                                state_r <= ST_STOPPING;

                            elsif START_VALID_I = '1' and
                                  start_ready_s = '1' then

                                state_r <= ST_RUNNING;

                            end if;

                        when ST_RUNNING =>

                            -- Explicit stop takes priority
                            -- over natural completion.

                            if STOP_REQUEST_I = '1' then

                                state_r <= ST_STOPPING;

                            elsif SAMPLE_APPLIED_I = '1' and
                                  applied_r+1 = total_r then

                                if LOOP_ENABLE_I = '1' then
                                    accepted_r <= (others => '0');
                                    applied_r <= (others => '0');
                                else
                                    state_r <= ST_FINISHED;
                                    finished_pulse_r <= '1';
                                end if;

                            end if;

                        when ST_STOPPING =>

                            -- Drain any previously accepted
                            -- sample before reporting stopped.
                            --
                            -- This state alone does not grant
                            -- DDR memory reuse permission.

                            if DRAIN_SAFE_I = '1' and
                               inflight_s = '0' then

                                state_r <= ST_STOPPED;

                            end if;

                        when ST_FINISHED =>

                            if STOP_REQUEST_I = '1' then

                                state_r <= ST_STOPPING;

                            end if;

                        when ST_STOPPED =>

                            null;

                        when ST_FAULT =>

                            null;

                    end case;

                end if;

            end if;

        end if;

    end process;

end architecture;
