library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity waveform_prefetch_bank is

    generic (
        G_DEPTH : positive := 256
    );

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        -- Incoming samples from the shared reader.

        PUSH_CHANNEL_I :
            in std_logic_vector(2 downto 0);

        PUSH_DATA_I :
            in std_logic_vector(15 downto 0);

        PUSH_VALID_I : in std_logic;
        PUSH_READY_O : out std_logic;

        -- Read request from the DAC scheduler.

        POP_CHANNEL_I :
            in std_logic_vector(2 downto 0);

        POP_VALID_I : in std_logic;
        POP_READY_O : out std_logic;

        -- Registered read response.

        OUT_CHANNEL_O :
            out std_logic_vector(2 downto 0);

        OUT_DATA_O :
            out std_logic_vector(15 downto 0);

        OUT_VALID_O : out std_logic;
        OUT_READY_I : in std_logic;

        -- Independent logical FIFO clear.

        CLEAR_CHANNEL_I :
            in std_logic_vector(2 downto 0);

        CLEAR_VALID_I : in std_logic;
        CLEAR_READY_O : out std_logic;

        -- Sixteen occupancy bits per channel.
        -- Channel zero occupies bits 15:0.

        LEVELS_O :
            out std_logic_vector(127 downto 0);

        EMPTY_O :
            out std_logic_vector(7 downto 0);

        FULL_O :
            out std_logic_vector(7 downto 0)

    );

end entity;


architecture rtl of waveform_prefetch_bank is

    constant C_CHANNELS : positive := 8;

    type memory_t is array(
        0 to C_CHANNELS*G_DEPTH-1
    ) of std_logic_vector(15 downto 0);

    signal mem_r : memory_t;

    attribute ram_style : string;

    attribute ram_style of mem_r :
        signal is "block";

    type pointer_array_t is array(0 to 7)
        of natural range 0 to G_DEPTH-1;

    type level_array_t is array(0 to 7)
        of natural range 0 to G_DEPTH;

    signal wr_ptr_r : pointer_array_t :=
        (others => 0);

    signal rd_ptr_r : pointer_array_t :=
        (others => 0);

    signal level_r : level_array_t :=
        (others => 0);

    signal push_ch : natural range 0 to 7;
    signal pop_ch : natural range 0 to 7;
    signal clear_ch : natural range 0 to 7;

    signal push_ready : std_logic;
    signal pop_ready : std_logic;
    signal clear_ready : std_logic;

    signal push_fire : std_logic;
    signal pop_fire : std_logic;
    signal clear_fire : std_logic;

    signal out_data_r :
        std_logic_vector(15 downto 0);

    signal out_channel_r :
        std_logic_vector(2 downto 0) :=
        (others => '0');

    signal out_valid_r : std_logic := '0';

    function next_pointer(
        p : natural
    ) return natural is
    begin

        if p = G_DEPTH-1 then
            return 0;
        else
            return p+1;
        end if;

    end function;

begin

    assert G_DEPTH <= 65535
        report "FIFO depth exceeds occupancy width"
        severity failure;

    push_ch <= to_integer(unsigned(PUSH_CHANNEL_I));

    pop_ch <= to_integer(unsigned(POP_CHANNEL_I));

    clear_ch <= to_integer(unsigned(CLEAR_CHANNEL_I));

    -- A pending clear blocks new accesses to its
    -- selected channel, but not other channels.

    push_ready <= '1'
        when RST_I = '0' and
             level_r(push_ch) < G_DEPTH and
             not (
                 CLEAR_VALID_I = '1' and
                 clear_ch = push_ch
             )
        else '0';

    pop_ready <= '1'
        when RST_I = '0' and
             level_r(pop_ch) > 0 and
             (
                 out_valid_r = '0' or
                 OUT_READY_I = '1'
             ) and
             not (
                 CLEAR_VALID_I = '1' and
                 clear_ch = pop_ch
             )
        else '0';

    -- Do not invalidate an outstanding response.
    -- The caller must consume it before clearing
    -- the corresponding channel.

    clear_ready <= '1'
        when RST_I = '0' and
             not (
                 out_valid_r = '1' and
                 out_channel_r = CLEAR_CHANNEL_I
             )
        else '0';

    PUSH_READY_O <= push_ready;
    POP_READY_O <= pop_ready;
    CLEAR_READY_O <= clear_ready;

    push_fire <= PUSH_VALID_I and push_ready;

    pop_fire <= POP_VALID_I and pop_ready;

    clear_fire <= CLEAR_VALID_I and clear_ready;

    OUT_DATA_O <= out_data_r;
    OUT_CHANNEL_O <= out_channel_r;

    OUT_VALID_O <= out_valid_r
        when RST_I = '0'
        else '0';

    status_outputs : for ch in 0 to 7 generate

        LEVELS_O(16*ch+15 downto 16*ch) <=
            std_logic_vector(
                to_unsigned(level_r(ch),16)
            );

        EMPTY_O(ch) <= '1'
            when level_r(ch) = 0 else '0';

        FULL_O(ch) <= '1'
            when level_r(ch) = G_DEPTH else '0';

    end generate;

    -- Synchronous read and write.
    -- No bulk memory reset: clearing a channel
    -- resets its pointers and occupancy only.

    memory_access : process(CLK_I)
    begin

        if rising_edge(CLK_I) then

            if push_fire = '1' then

                mem_r(
                    push_ch*G_DEPTH+
                    wr_ptr_r(push_ch)
                ) <= PUSH_DATA_I;

            end if;

            if pop_fire = '1' then

                out_data_r <= mem_r(
                    pop_ch*G_DEPTH+
                    rd_ptr_r(pop_ch)
                );

            end if;

        end if;

    end process;

    control : process(CLK_I)

        variable write_here : boolean;
        variable read_here : boolean;

    begin

        if rising_edge(CLK_I) then

            if RST_I = '1' then

                wr_ptr_r <= (others => 0);
                rd_ptr_r <= (others => 0);
                level_r <= (others => 0);

                out_valid_r <= '0';
                out_channel_r <= (others => '0');

            else

                if OUT_READY_I = '1' then
                    out_valid_r <= '0';
                end if;

                -- A new pop can replace a response
                -- consumed on this same clock edge.

                if pop_fire = '1' then

                    out_channel_r <= POP_CHANNEL_I;
                    out_valid_r <= '1';

                end if;

                for ch in 0 to 7 loop

                    if clear_fire = '1' and
                       clear_ch = ch then

                        wr_ptr_r(ch) <= 0;
                        rd_ptr_r(ch) <= 0;
                        level_r(ch) <= 0;

                    else

                        write_here :=
                            push_fire = '1' and
                            push_ch = ch;

                        read_here :=
                            pop_fire = '1' and
                            pop_ch = ch;

                        if write_here then

                            wr_ptr_r(ch) <=
                                next_pointer(
                                    wr_ptr_r(ch)
                                );

                        end if;

                        if read_here then

                            rd_ptr_r(ch) <=
                                next_pointer(
                                    rd_ptr_r(ch)
                                );

                        end if;

                        if write_here and
                           not read_here then

                            level_r(ch) <=
                                level_r(ch)+1;

                        elsif read_here and
                              not write_here then

                            level_r(ch) <=
                                level_r(ch)-1;

                        end if;

                    end if;

                end loop;

            end if;

        end if;

    end process;

end architecture;