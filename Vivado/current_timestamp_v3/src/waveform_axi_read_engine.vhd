library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

use work.waveform_ddr_pkg.all;

entity waveform_axi_read_engine is

    port (

        CLK_I : in std_logic;
        RST_I : in std_logic;

        -- One burst request at a time.
        -- The caller supplies the current address
        -- and the total remaining sample count.

        REQ_ADDR_I : in std_logic_vector(31 downto 0);
        REQ_SAMPLES_I : in std_logic_vector(31 downto 0);

        REQ_VALID_I : in std_logic;
        REQ_READY_O : out std_logic;

        -- Read-only AXI4 master interface.

        M_AXI_ARID : out std_logic_vector(0 downto 0);
        M_AXI_ARADDR : out std_logic_vector(31 downto 0);
        M_AXI_ARLEN : out std_logic_vector(7 downto 0);
        M_AXI_ARSIZE : out std_logic_vector(2 downto 0);
        M_AXI_ARBURST : out std_logic_vector(1 downto 0);
        M_AXI_ARLOCK : out std_logic;
        M_AXI_ARCACHE : out std_logic_vector(3 downto 0);
        M_AXI_ARPROT : out std_logic_vector(2 downto 0);
        M_AXI_ARQOS : out std_logic_vector(3 downto 0);
        M_AXI_ARVALID : out std_logic;
        M_AXI_ARREADY : in std_logic;

        M_AXI_RID : in std_logic_vector(0 downto 0);
        M_AXI_RDATA : in std_logic_vector(127 downto 0);
        M_AXI_RRESP : in std_logic_vector(1 downto 0);
        M_AXI_RLAST : in std_logic;
        M_AXI_RVALID : in std_logic;
        M_AXI_RREADY : out std_logic;

        -- Validated burst output.

        DATA_O : out std_logic_vector(127 downto 0);

        VALID_SAMPLES_O :
            out std_logic_vector(3 downto 0);

        DATA_VALID_O : out std_logic;
        DATA_READY_I : in std_logic;

        -- Last beat of this burst, not necessarily
        -- the last beat of the complete waveform.

        DATA_LAST_O : out std_logic;

        -- Number of valid samples in this burst.

        BURST_SAMPLES_O :
            out std_logic_vector(7 downto 0);

        BUSY_O : out std_logic;

        -- One-cycle completion pulse on success
        -- or failure.

        DONE_O : out std_logic;

        -- Latched until the next accepted request.

        ERROR_O : out std_logic_vector(2 downto 0)
    );

end entity;

architecture rtl of waveform_axi_read_engine is

    type state_t is (
        ST_IDLE,
        ST_ADDRESS,
        ST_RECEIVE,
        ST_DRAIN_ERROR,
        ST_OUTPUT
    );

    type burst_memory_t is array(0 to 15)
        of std_logic_vector(127 downto 0);

    signal state_r : state_t := ST_IDLE;

    signal mem_r : burst_memory_t;

    signal address_r :
        std_logic_vector(31 downto 0) :=
        (others => '0');

    signal beats_r : natural range 1 to 16 := 1;

    signal samples_r : natural range 0 to 128 := 0;

    signal write_index_r : natural range 0 to 15 := 0;
    signal read_index_r : natural range 0 to 15 := 0;

    signal done_r : std_logic := '0';

    signal error_r :
        std_logic_vector(2 downto 0) := "000";

    constant ERR_NONE :
        std_logic_vector(2 downto 0) := "000";

    constant ERR_REQUEST :
        std_logic_vector(2 downto 0) := "001";

    constant ERR_RRESP :
        std_logic_vector(2 downto 0) := "010";

    constant ERR_RLAST :
        std_logic_vector(2 downto 0) := "011";

    constant ERR_RID :
        std_logic_vector(2 downto 0) := "100";

begin

    REQ_READY_O <= '1'
        when state_r = ST_IDLE and RST_I = '0'
        else '0';

    BUSY_O <= '0' when state_r = ST_IDLE
        else '1';

    DONE_O <= done_r;
    ERROR_O <= error_r;

    M_AXI_ARID <= "0";

    M_AXI_ARADDR <= address_r;

    M_AXI_ARLEN <= std_logic_vector(
        to_unsigned(beats_r-1,8)
    );

    M_AXI_ARSIZE <= WF_AXI_ARSIZE;
    M_AXI_ARBURST <= WF_AXI_ARBURST;

    M_AXI_ARLOCK <= '0';

    -- Initial non-coherent normal-memory access.
    -- Firmware must explicitly flush waveform data.

    M_AXI_ARCACHE <= "0010";
    M_AXI_ARPROT <= "000";
    M_AXI_ARQOS <= "0000";

    M_AXI_ARVALID <= '1'
        when state_r = ST_ADDRESS and RST_I = '0'
        else '0';

    M_AXI_RREADY <= '1'
        when RST_I = '0' and
            (state_r = ST_RECEIVE or
             state_r = ST_DRAIN_ERROR)
        else '0';

    DATA_VALID_O <= '1'
        when state_r = ST_OUTPUT and RST_I = '0'
        else '0';

    DATA_LAST_O <= '1'
        when state_r = ST_OUTPUT and
             read_index_r = beats_r-1 and
             RST_I = '0'
        else '0';

    DATA_O <= mem_r(read_index_r)
        when state_r = ST_OUTPUT
        else (others => '0');

    BURST_SAMPLES_O <= std_logic_vector(
        to_unsigned(samples_r,8)
    );

    sample_count : process(all)

        variable remaining : integer;

    begin

        VALID_SAMPLES_O <= "0000";

        if state_r = ST_OUTPUT then

            remaining := samples_r - read_index_r*8;

            if remaining >= 8 then
                VALID_SAMPLES_O <= "1000";

            elsif remaining > 0 then

                VALID_SAMPLES_O <= std_logic_vector(
                    to_unsigned(remaining,4)
                );

            end if;

        end if;

    end process;

    control : process(CLK_I)

        variable planned_beats : natural;
        variable planned_samples : natural;

        variable current_error :
            std_logic_vector(2 downto 0);

        variable expected_last : std_logic;

    begin

        if rising_edge(CLK_I) then

            done_r <= '0';

            if RST_I = '1' then

                state_r <= ST_IDLE;

                address_r <= (others => '0');

                beats_r <= 1;
                samples_r <= 0;

                write_index_r <= 0;
                read_index_r <= 0;

                error_r <= ERR_NONE;

            else

                case state_r is

                    when ST_IDLE =>

                        if REQ_VALID_I = '1' then

                            error_r <= ERR_NONE;
                            samples_r <= 0;

                            planned_beats :=
                                wf_burst_beats(
                                    unsigned(REQ_ADDR_I),
                                    unsigned(REQ_SAMPLES_I)
                                );

                            planned_samples :=
                                wf_burst_samples(
                                    unsigned(REQ_ADDR_I),
                                    unsigned(REQ_SAMPLES_I)
                                );

                            if planned_beats = 0 or
                               planned_samples = 0 then

                                error_r <= ERR_REQUEST;
                                done_r <= '1';

                            else

                                address_r <= REQ_ADDR_I;

                                beats_r <= planned_beats;
                                samples_r <= planned_samples;

                                write_index_r <= 0;
                                read_index_r <= 0;

                                state_r <= ST_ADDRESS;

                            end if;

                        end if;

                    when ST_ADDRESS =>

                        if M_AXI_ARREADY = '1' then

                            state_r <= ST_RECEIVE;

                        end if;

                    when ST_RECEIVE =>

                        if M_AXI_RVALID = '1' then

                            current_error := ERR_NONE;

                            expected_last := '0';

                            if write_index_r = beats_r-1 then
                                expected_last := '1';
                            end if;

                            if M_AXI_RRESP /= "00" then

                                current_error := ERR_RRESP;

                            elsif M_AXI_RID /= "0" then

                                current_error := ERR_RID;

                            elsif M_AXI_RLAST /=
                                  expected_last then

                                current_error := ERR_RLAST;

                            end if;

                            if current_error /= ERR_NONE then

                                error_r <= current_error;

                                if M_AXI_RLAST = '1' then

                                    done_r <= '1';
                                    state_r <= ST_IDLE;

                                else

                                    state_r <= ST_DRAIN_ERROR;

                                end if;

                            else

                                mem_r(write_index_r) <=
                                    M_AXI_RDATA;

                                if expected_last = '1' then

                                    read_index_r <= 0;
                                    state_r <= ST_OUTPUT;

                                else

                                    write_index_r <=
                                        write_index_r+1;

                                end if;

                            end if;

                        end if;

                    when ST_DRAIN_ERROR =>

                        -- Consume all outstanding response
                        -- beats before accepting another AR.
                        -- Failed burst data is never emitted.

                        if M_AXI_RVALID = '1' and
                           M_AXI_RLAST = '1' then

                            done_r <= '1';
                            state_r <= ST_IDLE;

                        end if;

                    when ST_OUTPUT =>

                        if DATA_READY_I = '1' then

                            if read_index_r = beats_r-1 then

                                done_r <= '1';
                                state_r <= ST_IDLE;

                            else

                                read_index_r <=
                                    read_index_r+1;

                            end if;

                        end if;

                end case;

            end if;

        end if;

    end process;

end architecture;