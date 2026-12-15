library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

use work.waveform_ddr_pkg.all;

entity waveform_ddr_controller is

    generic (
        G_FIFO_DEPTH : positive := 256
    );

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        -- Descriptor table maintained externally.
        -- Channel zero occupies the lowest slice.
        -- Enabled descriptors must remain immutable
        -- while the controller owns the channel.

        DESC_ENABLE_I :
            in std_logic_vector(31 downto 0);

        DESC_ADDR_I :
            in std_logic_vector(1023 downto 0);

        DESC_REMAIN_I :
            in std_logic_vector(1023 downto 0);

        LEVELS_I :
            in std_logic_vector(511 downto 0);

        -- Request to the validated AXI read engine.

        REQ_ADDR_O :
            out std_logic_vector(31 downto 0);

        REQ_SAMPLES_O :
            out std_logic_vector(31 downto 0);

        REQ_VALID_O : out std_logic;
        REQ_READY_I : in std_logic;

        READER_DONE_I : in std_logic;

        READER_ERROR_I :
            in std_logic_vector(2 downto 0);

        -- Sample unpacker output.

        SAMPLE_DATA_I :
            in std_logic_vector(15 downto 0);

        SAMPLE_VALID_I : in std_logic;
        SAMPLE_READY_O : out std_logic;

        SAMPLE_LAST_I : in std_logic;

        -- Shared prefetch FIFO write interface.

        PUSH_CHANNEL_O :
            out std_logic_vector(4 downto 0);

        PUSH_DATA_O :
            out std_logic_vector(15 downto 0);

        PUSH_VALID_O : out std_logic;
        PUSH_READY_I : in std_logic;

        -- Exclusive ownership of selected channel.

        OWNER_VALID_O : out std_logic;

        OWNER_CHANNEL_O :
            out std_logic_vector(4 downto 0);

        -- Completion handshake to descriptor manager.
        --
        -- Update address and remaining sample count
        -- only on successful completion acceptance.

        COMP_VALID_O : out std_logic;
        COMP_READY_I : in std_logic;

        COMP_CHANNEL_O :
            out std_logic_vector(4 downto 0);

        COMP_SAMPLES_O :
            out std_logic_vector(7 downto 0);

        COMP_ERROR_O :
            out std_logic_vector(2 downto 0)
    );

end entity;


architecture rtl of waveform_ddr_controller is

    type state_t is (
        ST_SCAN,
        ST_ISSUE,
        ST_TRANSFER,
        ST_REPORT
    );

    signal state_r : state_t := ST_SCAN;

    signal cursor_r :
        natural range 0 to 31 := 0;

    signal owner_r :
        natural range 0 to 31 := 0;

    signal addr_r : wf_u32 :=
        (others => '0');

    signal remain_r : wf_u32 :=
        (others => '0');

    signal planned_r :
        natural range 0 to 128 := 0;

    signal delivered_r :
        natural range 0 to 128 := 0;

    signal reader_done_r : std_logic := '0';

    signal error_r :
        std_logic_vector(2 downto 0) := "000";

    signal completion_samples_r :
        natural range 0 to 128 := 0;

    signal push_valid : std_logic;

    function next_channel(
        ch : natural
    ) return natural is
    begin

        if ch = 31 then
            return 0;
        else
            return ch+1;
        end if;

    end function;

begin

    assert G_FIFO_DEPTH >= WF_MAX_BURST_SAMPLES
        and G_FIFO_DEPTH <= 65535

        report "Unsupported FIFO depth"
        severity failure;

    REQ_ADDR_O <= std_logic_vector(addr_r);

    REQ_SAMPLES_O <= std_logic_vector(remain_r);

    REQ_VALID_O <= '1'
        when state_r = ST_ISSUE and RST_I = '0'
        else '0';

    OWNER_VALID_O <= '1'
        when state_r /= ST_SCAN and RST_I = '0'
        else '0';

    OWNER_CHANNEL_O <= std_logic_vector(
        to_unsigned(owner_r,5)
    );

    PUSH_CHANNEL_O <= std_logic_vector(
        to_unsigned(owner_r,5)
    );

    PUSH_DATA_O <= SAMPLE_DATA_I;

    push_valid <= SAMPLE_VALID_I
        when state_r = ST_TRANSFER and
             delivered_r < planned_r and
             RST_I = '0'
        else '0';

    PUSH_VALID_O <= push_valid;

    SAMPLE_READY_O <= PUSH_READY_I
        when state_r = ST_TRANSFER and
             delivered_r < planned_r and
             RST_I = '0'
        else '0';

    COMP_VALID_O <= '1'
        when state_r = ST_REPORT and RST_I = '0'
        else '0';

    COMP_CHANNEL_O <= std_logic_vector(
        to_unsigned(owner_r,5)
    );

    COMP_SAMPLES_O <= std_logic_vector(
        to_unsigned(completion_samples_r,8)
    );

    COMP_ERROR_O <= error_r;

    control : process(CLK_I)

        variable address_v : wf_u32;
        variable remaining_v : wf_u32;

        variable occupancy_v : natural;
        variable planned_v : natural;

        variable delivered_v :
            natural range 0 to 128;

        variable done_v : std_logic;

        variable error_v :
            std_logic_vector(2 downto 0);

    begin

        if rising_edge(CLK_I) then

            if RST_I = '1' then

                state_r <= ST_SCAN;

                cursor_r <= 0;
                owner_r <= 0;

                addr_r <= (others => '0');
                remain_r <= (others => '0');

                planned_r <= 0;
                delivered_r <= 0;

                reader_done_r <= '0';

                error_r <= "000";
                completion_samples_r <= 0;

            else

                case state_r is

                    when ST_SCAN =>

                        -- Inspect one channel each cycle.
                        -- Skip disabled or full channels.

                        cursor_r <=
                            next_channel(cursor_r);

                        if DESC_ENABLE_I(cursor_r) = '1' then

                            address_v := unsigned(
                                DESC_ADDR_I(
                                    32*cursor_r+31
                                    downto 32*cursor_r
                                )
                            );

                            remaining_v := unsigned(
                                DESC_REMAIN_I(
                                    32*cursor_r+31
                                    downto 32*cursor_r
                                )
                            );

                            occupancy_v := to_integer(
                                unsigned(
                                    LEVELS_I(
                                        16*cursor_r+15
                                        downto 16*cursor_r
                                    )
                                )
                            );

                            planned_v :=
                                wf_burst_samples(
                                    address_v,
                                    remaining_v
                                );

                            if planned_v = 0 then

                                -- Invalid active descriptor.
                                -- No AXI request is issued.

                                owner_r <= cursor_r;

                                completion_samples_r <= 0;

                                error_r <= "001";

                                state_r <= ST_REPORT;

                            elsif occupancy_v <=
                                  G_FIFO_DEPTH then

                                if occupancy_v+planned_v <=
                                   G_FIFO_DEPTH then

                                    owner_r <= cursor_r;

                                    addr_r <= address_v;
                                    remain_r <= remaining_v;

                                    planned_r <= planned_v;
                                    delivered_r <= 0;

                                    reader_done_r <= '0';

                                    error_r <= "000";

                                    completion_samples_r <= 0;

                                    state_r <= ST_ISSUE;

                                end if;

                            end if;

                        end if;

                    when ST_ISSUE =>

                        -- All request fields and owner
                        -- remain stable until acceptance.

                        if REQ_READY_I = '1' then

                            state_r <= ST_TRANSFER;

                        end if;

                    when ST_TRANSFER =>

                        delivered_v := delivered_r;

                        done_v := reader_done_r;

                        error_v := error_r;

                        if push_valid = '1' and
                           PUSH_READY_I = '1' then

                            delivered_v :=
                                delivered_v+1;

                            -- Verify unpacker burst boundary.

                            if delivered_v = planned_r then

                                if SAMPLE_LAST_I /= '1' then
                                    error_v := "101";
                                end if;

                            else

                                if SAMPLE_LAST_I /= '0' then
                                    error_v := "101";
                                end if;

                            end if;

                        end if;

                        if READER_DONE_I = '1' then

                            done_v := '1';

                            if READER_ERROR_I /= "000" then

                                error_v := READER_ERROR_I;

                            end if;

                        end if;

                        delivered_r <= delivered_v;

                        reader_done_r <= done_v;

                        error_r <= error_v;

                        -- AXI errors produce no validated
                        -- output beats in the read engine.

                        if READER_DONE_I = '1' and
                           READER_ERROR_I /= "000" then

                            completion_samples_r <= 0;

                            state_r <= ST_REPORT;

                        elsif done_v = '1' and
                              delivered_v = planned_r then

                            if error_v = "000" then

                                completion_samples_r <=
                                    planned_r;

                            else

                                completion_samples_r <= 0;

                            end if;

                            state_r <= ST_REPORT;

                        end if;

                    when ST_REPORT =>

                        -- Preserve completion and channel
                        -- ownership until manager accepts.

                        if COMP_READY_I = '1' then

                            state_r <= ST_SCAN;

                        end if;

                end case;

            end if;

        end if;

    end process;

end architecture;