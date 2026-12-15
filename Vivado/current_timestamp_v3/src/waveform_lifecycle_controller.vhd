library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity waveform_lifecycle_controller is

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        -- Independent ready/valid stop requests.
        -- One accepted request per channel per transaction.

        STOP_REQUEST_I : in std_logic_vector(31 downto 0);
        STOP_READY_O   : out std_logic_vector(31 downto 0);

        -- DDR descriptor and outstanding ownership status.

        DDR_DESC_ENABLE_I :
            in std_logic_vector(31 downto 0);

        DDR_STOP_PENDING_I :
            in std_logic_vector(31 downto 0);

        DDR_OWNER_VALID_I : in std_logic;

        DDR_OWNER_CHANNEL_I :
            in std_logic_vector(4 downto 0);

        DDR_STOP_MASK_O :
            out std_logic_vector(31 downto 0);

        -- DAC quiescence contract:
        -- Stop new pops, resolve outstanding responses,
        -- finish any committed physical output operation,
        -- and acknowledge quiescence.
        -- Hold acknowledgement until STOP_DONE.

        DAC_QUIESCE_REQ_O :
            out std_logic_vector(31 downto 0);

        DAC_QUIESCENT_I :
            in std_logic_vector(31 downto 0);

        -- Four independent FIFO clear interfaces.

        CLEAR_CHANNELS_O :
            out std_logic_vector(11 downto 0);

        CLEAR_VALID_O :
            out std_logic_vector(3 downto 0);

        CLEAR_READY_I :
            in std_logic_vector(3 downto 0);

        -- Lifecycle status.

        STOP_BUSY_O :
            out std_logic_vector(31 downto 0);

        STOP_DONE_O :
            out std_logic_vector(31 downto 0);

        -- This is only the lifecycle permission.
        -- DDR/FIFO guards and allocator permissions
        -- remain mandatory.

        REUSE_ALLOW_O :
            out std_logic_vector(31 downto 0)

    );

end entity;

architecture rtl of waveform_lifecycle_controller is

    type channel_array_t is array(0 to 3)
        of natural range 0 to 7;

    signal pending_r : std_logic_vector(31 downto 0)
        := (others => '0');

    signal done_r : std_logic_vector(31 downto 0)
        := (others => '0');

    signal clear_valid_r : std_logic_vector(3 downto 0)
        := (others => '0');

    signal clear_channel_r : channel_array_t
        := (others => 0);

    signal cursor_r : channel_array_t
        := (others => 0);

    signal stop_ready_s : std_logic_vector(31 downto 0);
    signal accepted_s : std_logic_vector(31 downto 0);
    signal stopping_s : std_logic_vector(31 downto 0);

    signal eligible_s : std_logic_vector(31 downto 0);

begin

    stop_ready_s <= not pending_r
        when RST_I = '0'
        else (others => '0');

    accepted_s <= STOP_REQUEST_I and stop_ready_s;

    -- Include newly accepted requests combinationally.
    -- This prevents a new DDR admission or DAC pop
    -- on the same edge as stop acceptance.

    stopping_s <= pending_r or accepted_s
        when RST_I = '0'
        else (others => '0');

    STOP_READY_O <= stop_ready_s;

    DDR_STOP_MASK_O <= stopping_s;
    DAC_QUIESCE_REQ_O <= stopping_s;

    STOP_BUSY_O <= pending_r;
    STOP_DONE_O <= done_r;

    REUSE_ALLOW_O <= DAC_QUIESCENT_I and not stopping_s
        when RST_I = '0'
        else (others => '0');

    channel_eligibility : for ch in 0 to 31 generate

        eligible_s(ch) <= '1'
            when pending_r(ch) = '1' and
                 DDR_DESC_ENABLE_I(ch) = '0' and
                 DDR_STOP_PENDING_I(ch) = '0' and
                 DAC_QUIESCENT_I(ch) = '1' and
                 not (
                     DDR_OWNER_VALID_I = '1' and
                     DDR_OWNER_CHANNEL_I =
                         std_logic_vector(to_unsigned(ch,5))
                 )
            else '0';

    end generate;

    CLEAR_VALID_O <= clear_valid_r
        when RST_I = '0'
        else (others => '0');

    bank_outputs : for b in 0 to 3 generate

        CLEAR_CHANNELS_O(3*b+2 downto 3*b) <=
            std_logic_vector(
                to_unsigned(clear_channel_r(b),3)
            );

    end generate;

    lifecycle : process(CLK_I)

        variable pending_v : std_logic_vector(31 downto 0);
        variable done_v : std_logic_vector(31 downto 0);

        variable local_ch : natural range 0 to 7;
        variable global_ch : natural range 0 to 31;

        variable selected : boolean;

    begin

        if rising_edge(CLK_I) then

            if RST_I = '1' then

                pending_r <= (others => '0');
                done_r <= (others => '0');

                clear_valid_r <= (others => '0');
                clear_channel_r <= (others => 0);
                cursor_r <= (others => 0);

            else

                pending_v := pending_r or accepted_s;
                done_v := (others => '0');

                for bank in 0 to 3 loop

                    if clear_valid_r(bank) = '1' then

                        -- Keep valid and channel stable until
                        -- the actual FIFO clear handshake.

                        if CLEAR_READY_I(bank) = '1' then

                            global_ch :=
                                8*bank + clear_channel_r(bank);

                            pending_v(global_ch) := '0';
                            done_v(global_ch) := '1';

                            clear_valid_r(bank) <= '0';

                            cursor_r(bank) <=
                                (clear_channel_r(bank)+1) mod 8;

                        end if;

                    else

                        -- Independent round-robin selection
                        -- among eligible channels in each bank.

                        selected := false;

                        for offset in 0 to 7 loop

                            local_ch :=
                                (cursor_r(bank)+offset) mod 8;

                            global_ch := 8*bank + local_ch;

                            if not selected and
                               eligible_s(global_ch) = '1' then

                                clear_channel_r(bank) <= local_ch;
                                clear_valid_r(bank) <= '1';

                                selected := true;

                            end if;

                        end loop;

                    end if;

                end loop;

                pending_r <= pending_v;
                done_r <= done_v;

            end if;

        end if;

    end process;

end architecture;
