library ieee;
use ieee.std_logic_1164.all;

-- Atomic single-shot DDR START admission.
--
-- A command is accepted only on CMD_VALID/CMD_READY.
-- All requested channels must be eligible.
-- A successful command generates the same channel mask
-- for the progress controller and the DAC scheduler.
--
-- Rejected commands have no playback side effects.
-- The response remains stable under backpressure.
--
-- All ports are synchronous to CLK_I.

entity waveform_atomic_start_controller is

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        CMD_VALID_I : in std_logic;
        CMD_READY_O : out std_logic;

        CMD_MASK_I : in std_logic_vector(31 downto 0);

        SOURCE_DDR_I : in std_logic_vector(31 downto 0);
        DESCRIPTOR_VALID_I : in std_logic_vector(31 downto 0);
        SCHED_ARMED_I : in std_logic_vector(31 downto 0);
        PROGRESS_READY_I : in std_logic_vector(31 downto 0);

        BANK_ENABLE_I : in std_logic_vector(3 downto 0);

        STOP_BLOCK_I : in std_logic_vector(31 downto 0);
        FAULT_I : in std_logic_vector(31 downto 0);

        ELIGIBLE_O : out std_logic_vector(31 downto 0);

        PROGRESS_START_O : out std_logic_vector(31 downto 0);

        SCHED_START_MASK_O : out std_logic_vector(31 downto 0);
        SCHED_START_VALID_O : out std_logic_vector(3 downto 0);

        RSP_VALID_O : out std_logic;
        RSP_READY_I : in std_logic;

        RSP_STATUS_O : out std_logic_vector(1 downto 0);

        RSP_MASK_O : out std_logic_vector(31 downto 0);
        RSP_REJECTED_O : out std_logic_vector(31 downto 0)

    );

end entity;

architecture rtl of waveform_atomic_start_controller is

    constant C_ZERO : std_logic_vector(31 downto 0)
        := (others => '0');

    constant C_OK : std_logic_vector(1 downto 0)
        := "00";

    constant C_EMPTY : std_logic_vector(1 downto 0)
        := "01";

    constant C_INELIGIBLE : std_logic_vector(1 downto 0)
        := "10";

    signal bank_allowed_s : std_logic_vector(31 downto 0);

    signal eligible_s : std_logic_vector(31 downto 0);

    signal rejected_s : std_logic_vector(31 downto 0);

    signal fire_mask_s : std_logic_vector(31 downto 0);

    signal ready_s : std_logic;
    signal command_fire_s : std_logic;

    signal rsp_valid_r : std_logic := '0';

    signal rsp_status_r : std_logic_vector(1 downto 0)
        := C_OK;

    signal rsp_mask_r : std_logic_vector(31 downto 0)
        := C_ZERO;

    signal rsp_rejected_r : std_logic_vector(31 downto 0)
        := C_ZERO;

begin

    bank_mapping : for b in 0 to 3 generate
    begin

        bank_allowed_s(8*b+7 downto 8*b) <=
            (others => BANK_ENABLE_I(b));

        SCHED_START_VALID_O(b) <= '1'
            when fire_mask_s(8*b+7 downto 8*b) /= x"00"
            else '0';

    end generate;

    eligible_s <=
        SOURCE_DDR_I and
        DESCRIPTOR_VALID_I and
        SCHED_ARMED_I and
        PROGRESS_READY_I and
        bank_allowed_s and
        not STOP_BLOCK_I and
        not FAULT_I
        when RST_I = '0'
        else C_ZERO;

    rejected_s <= CMD_MASK_I and not eligible_s;

    -- One outstanding command response.
    -- No new command while the response is pending.

    ready_s <= '1'
        when RST_I = '0' and rsp_valid_r = '0'
        else '0';

    command_fire_s <= CMD_VALID_I and ready_s;

    -- Atomic all-or-nothing dispatch.
    -- Both destinations sample on the same rising edge.

    fire_mask_s <= CMD_MASK_I
        when command_fire_s = '1' and
             CMD_MASK_I /= C_ZERO and
             rejected_s = C_ZERO
        else C_ZERO;

    CMD_READY_O <= ready_s;

    ELIGIBLE_O <= eligible_s;

    PROGRESS_START_O <= fire_mask_s;

    SCHED_START_MASK_O <= fire_mask_s;

    RSP_VALID_O <= rsp_valid_r and not RST_I;

    RSP_STATUS_O <= rsp_status_r;

    RSP_MASK_O <= rsp_mask_r;

    RSP_REJECTED_O <= rsp_rejected_r;

    process(CLK_I)
    begin

        if rising_edge(CLK_I) then

            if RST_I = '1' then

                rsp_valid_r <= '0';
                rsp_status_r <= C_OK;
                rsp_mask_r <= C_ZERO;
                rsp_rejected_r <= C_ZERO;

            else

                if rsp_valid_r = '1' then

                    if RSP_READY_I = '1' then
                        rsp_valid_r <= '0';
                    end if;

                elsif command_fire_s = '1' then

                    rsp_valid_r <= '1';
                    rsp_mask_r <= CMD_MASK_I;
                    rsp_rejected_r <= rejected_s;

                    if CMD_MASK_I = C_ZERO then

                        rsp_status_r <= C_EMPTY;

                    elsif rejected_s /= C_ZERO then

                        rsp_status_r <= C_INELIGIBLE;

                    else

                        rsp_status_r <= C_OK;

                    end if;

                end if;

            end if;

        end if;

    end process;

end architecture;
