library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

use work.waveform_ddr_pkg.all;

entity waveform_descriptor_manager is

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        -- Descriptor publication interface.
        -- Addresses must be 64-byte aligned.

        LOAD_CHANNEL_I :
            in std_logic_vector(4 downto 0);

        LOAD_ADDR_I :
            in std_logic_vector(31 downto 0);

        LOAD_SAMPLES_I :
            in std_logic_vector(31 downto 0);

        LOAD_VALID_I : in std_logic;
        LOAD_READY_O : out std_logic;

        -- One-cycle response to accepted LOAD.

        LOAD_DONE_O : out std_logic;

        LOAD_ERROR_O :
            out std_logic_vector(2 downto 0);

        -- A channel may be reused only when its
        -- playback and FIFO paths are quiescent.
        --
        -- Generated externally by future playback
        -- and buffer lifecycle management.

        REUSE_SAFE_I :
            in std_logic_vector(31 downto 0);

        -- Ownership from DDR read controller.

        OWNER_VALID_I : in std_logic;

        OWNER_CHANNEL_I :
            in std_logic_vector(4 downto 0);

        -- Completion from DDR read controller.

        COMP_VALID_I : in std_logic;
        COMP_READY_O : out std_logic;

        COMP_CHANNEL_I :
            in std_logic_vector(4 downto 0);

        COMP_SAMPLES_I :
            in std_logic_vector(7 downto 0);

        COMP_ERROR_I :
            in std_logic_vector(2 downto 0);

        -- Descriptor table for DDR read controller.
        -- Channel zero occupies lowest slice.

        DESC_ENABLE_O :
            out std_logic_vector(31 downto 0);

        DESC_ADDR_O :
            out std_logic_vector(1023 downto 0);

        DESC_REMAIN_O :
            out std_logic_vector(1023 downto 0);

        -- Original descriptor metadata.

        DESC_BASE_O :
            out std_logic_vector(1023 downto 0);

        DESC_TOTAL_O :
            out std_logic_vector(1023 downto 0);

        -- Fetch status, not DAC playback status.

        FETCH_FINISHED_O :
            out std_logic_vector(31 downto 0);

        CHANNEL_ERROR_O :
            out std_logic_vector(95 downto 0);

        -- Sticky unexpected completion indication.

        PROTOCOL_ERROR_O : out std_logic;

        -- Safe stop requests, one bit per global channel.
        STOP_MASK_I : in std_logic_vector(31 downto 0)
            := (others => '0');

        -- Admission for new bursts only.
        -- Existing ownership remains valid until completion.
        FETCH_ADMIT_O : out std_logic_vector(31 downto 0)
            := (others => '0');

        STOP_PENDING_O : out std_logic_vector(31 downto 0)
            := (others => '0');
        LOOP_ENABLE_I : in std_logic_vector(31 downto 0) := (others => '0')
    );

end entity;


architecture rtl of waveform_descriptor_manager is

    type word_array_t is array(0 to 31)
        of wf_u32;

    type error_array_t is array(0 to 31)
        of std_logic_vector(2 downto 0);

    signal base_r : word_array_t :=
        (others => (others => '0'));

    signal total_r : word_array_t :=
        (others => (others => '0'));

    signal addr_r : word_array_t :=
        (others => (others => '0'));

    signal remain_r : word_array_t :=
        (others => (others => '0'));

    signal enabled_r :
        std_logic_vector(31 downto 0) :=
        (others => '0');

    signal finished_r :
        std_logic_vector(31 downto 0) :=
        (others => '0');

    signal channel_error_r : error_array_t :=
        (others => "000");

    signal protocol_error_r :
        std_logic := '0';

    signal load_done_r : std_logic := '0';

    signal load_error_r :
        std_logic_vector(2 downto 0) := "000";

    signal load_ch : natural range 0 to 31;

    signal stop_pending_r :
        std_logic_vector(31 downto 0) :=
        (others => '0');

    signal load_ready : std_logic;

begin

    load_ch <= to_integer(
        unsigned(LOAD_CHANNEL_I)
    );

    -- Block descriptor replacement while fetching,
    -- owned by the controller, or not safe to reuse.

    load_ready <= '1'
        when RST_I = '0' and
             enabled_r(load_ch) = '0' and
             STOP_MASK_I(load_ch) = '0' and
             stop_pending_r(load_ch) = '0' and
             REUSE_SAFE_I(load_ch) = '1' and
             not (
                 OWNER_VALID_I = '1' and
                 OWNER_CHANNEL_I = LOAD_CHANNEL_I
             )
        else '0';

    LOAD_READY_O <= load_ready;

    LOAD_DONE_O <= load_done_r;
    LOAD_ERROR_O <= load_error_r;

    COMP_READY_O <= not RST_I;

    DESC_ENABLE_O <= enabled_r;

    FETCH_ADMIT_O <=
        enabled_r and not (STOP_MASK_I or stop_pending_r)
        when RST_I = '0'
        else (others => '0');

    STOP_PENDING_O <= stop_pending_r;

    FETCH_FINISHED_O <= finished_r;

    PROTOCOL_ERROR_O <= protocol_error_r;

    descriptor_outputs : for ch in 0 to 31 generate

        DESC_BASE_O(
            32*ch+31 downto 32*ch
        ) <= std_logic_vector(base_r(ch));

        DESC_TOTAL_O(
            32*ch+31 downto 32*ch
        ) <= std_logic_vector(total_r(ch));

        DESC_ADDR_O(
            32*ch+31 downto 32*ch
        ) <= std_logic_vector(addr_r(ch));

        DESC_REMAIN_O(
            32*ch+31 downto 32*ch
        ) <= std_logic_vector(remain_r(ch));

        CHANNEL_ERROR_O(
            3*ch+2 downto 3*ch
        ) <= channel_error_r(ch);

    end generate;


    control : process(CLK_I)

        variable ch : natural range 0 to 31;

        variable actual_count : natural;
        variable expected_count : natural;

    begin

        if rising_edge(CLK_I) then

            load_done_r <= '0';

            if RST_I = '1' then

                base_r <=
                    (others => (others => '0'));

                total_r <=
                    (others => (others => '0'));

                addr_r <=
                    (others => (others => '0'));

                remain_r <=
                    (others => (others => '0'));

                enabled_r <= (others => '0');
                stop_pending_r <= (others => '0');

                finished_r <= (others => '0');

                channel_error_r <=
                    (others => "000");

                protocol_error_r <= '0';

                load_error_r <= "000";

            else

                -- Publish a new descriptor.

                if LOAD_VALID_I = '1' and
                   load_ready = '1' then

                    load_done_r <= '1';

                    if wf_descriptor_valid(
                        unsigned(LOAD_ADDR_I),
                        unsigned(LOAD_SAMPLES_I)
                    ) then

                        base_r(load_ch) <=
                            unsigned(LOAD_ADDR_I);

                        total_r(load_ch) <=
                            unsigned(LOAD_SAMPLES_I);

                        addr_r(load_ch) <=
                            unsigned(LOAD_ADDR_I);

                        remain_r(load_ch) <=
                            unsigned(LOAD_SAMPLES_I);

                        enabled_r(load_ch) <= '1';

                        finished_r(load_ch) <= '0';

                        channel_error_r(load_ch) <=
                            "000";

                        load_error_r <= "000";

                    else

                        -- Reject invalid publication
                        -- without changing old metadata.

                        load_error_r <= "001";

                    end if;

                end if;


                -- Consume completion from controller.

                if COMP_VALID_I = '1' then

                    ch := to_integer(
                        unsigned(COMP_CHANNEL_I)
                    );

                    if OWNER_VALID_I /= '1' or
                       OWNER_CHANNEL_I /=
                           COMP_CHANNEL_I or
                       enabled_r(ch) /= '1' then

                        -- Unsolicited or mismatched
                        -- completion. No cursor update.

                        protocol_error_r <= '1';

                    elsif COMP_ERROR_I /= "000" then

                        -- Fail-stop fetching for this
                        -- channel. Preserve the cursor.
                        -- Existing FIFO data must be
                        -- handled by lifecycle control.

                        enabled_r(ch) <= '0';

                        finished_r(ch) <= '0';

                        channel_error_r(ch) <=
                            COMP_ERROR_I;

                    else

                        actual_count := to_integer(
                            unsigned(COMP_SAMPLES_I)
                        );

                        expected_count :=
                            wf_burst_samples(
                                addr_r(ch),
                                remain_r(ch)
                            );

                        if expected_count = 0 or
                           actual_count /=
                               expected_count then

                            -- Internal completion
                            -- metadata mismatch.

                            enabled_r(ch) <= '0';

                            finished_r(ch) <= '0';

                            channel_error_r(ch) <=
                                "110";

                            protocol_error_r <= '1';

                        elsif remain_r(ch) =
                              to_unsigned(
                                  actual_count,32
                              ) then

                            -- Final burst.
                            -- Never advance into
                            -- alignment padding.

                            if LOOP_ENABLE_I(ch) = '1' then
                                addr_r(ch) <= base_r(ch);
                                remain_r(ch) <= total_r(ch);
                                finished_r(ch) <= '0';
                            else
                                remain_r(ch) <= (others => '0');
                                enabled_r(ch) <= '0';
                                finished_r(ch) <= '1';
                            end if;

                        else

                            -- All non-final bursts
                            -- contain complete beats.

                            addr_r(ch) <=
                                addr_r(ch) +
                                to_unsigned(
                                    actual_count*2,32
                                );

                            remain_r(ch) <=
                                remain_r(ch) -
                                to_unsigned(
                                    actual_count,32
                                );

                        end if;

                    end if;

                end if;

                -- Safe-stop processing.
                --
                -- FETCH_ADMIT blocks new arbitration immediately.
                -- If ownership is still active, retain descriptor
                -- validity and allow normal completion accounting.
                -- Release the descriptor only after ownership ends.

                for stop_ch in 0 to 31 loop

                    if STOP_MASK_I(stop_ch) = '1' or
                       stop_pending_r(stop_ch) = '1' then

                        if OWNER_VALID_I = '1' and
                           OWNER_CHANNEL_I =
                               std_logic_vector(
                                   to_unsigned(stop_ch,5)
                               ) then

                            stop_pending_r(stop_ch) <= '1';

                        else

                            enabled_r(stop_ch) <= '0';
                            finished_r(stop_ch) <= '0';
                            stop_pending_r(stop_ch) <= '0';

                        end if;

                    end if;

                end loop;

            end if;

        end if;

    end process;

end architecture;