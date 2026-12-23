library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

-- Logical SNBL endpoint only. Pad polarity, pin mux, reset coordination,
-- FIFO, address mapping and telemetry belong to subsequent integration.
-- Rails: 0/1 = address bits (LSB first), 2/3 = Ebb/Flood terminator.
-- Active-low enable: high ready, low acknowledge; sender holds rail to ACK.
-- Timestamp is sampled on synchronous token acceptance, not ASIC generation.
entity snbl_rx_decoder is
    generic (G_ADDRESS_WIDTH : positive := 7);
    port (
        CLK_I, RST_I : in std_logic;
        TIME_I : in std_logic_vector(63 downto 0);
        RAIL_I : in std_logic_vector(3 downto 0);
        ENABLE_O : out std_logic;
        EVENT_VALID_O : out std_logic;
        EVENT_READY_I : in std_logic;
        EVENT_ADDRESS_O : out std_logic_vector(G_ADDRESS_WIDTH-1 downto 0);
        EVENT_POLARITY_O : out std_logic;
        EVENT_START_O, EVENT_END_O : out std_logic_vector(63 downto 0);
        FAULT_O : out std_logic;
        FAULT_CODE_O : out std_logic_vector(1 downto 0)
    );
end entity;

architecture rtl of snbl_rx_decoder is
    type state_t is (WAIT_ZERO, WAIT_TOKEN, FAULT_HOLD);
    signal state : state_t := WAIT_ZERO;
    signal rail_meta, rail_sync, rail_prev : std_logic_vector(3 downto 0)
        := (others => '0');
    attribute ASYNC_REG : string;
    attribute ASYNC_REG of rail_meta : signal is "TRUE";
    attribute ASYNC_REG of rail_sync : signal is "TRUE";
    signal warmup : natural range 0 to 3 := 0;
    signal ack_ready, valid_r, polarity_r : std_logic := '0';
    signal fault_code : std_logic_vector(1 downto 0) := "00";
    signal bit_count : natural range 0 to G_ADDRESS_WIDTH-1 := 0;
    signal lower_bits, address_r : unsigned(G_ADDRESS_WIDTH-1 downto 0)
        := (others => '0');
    signal first_time, start_r, end_r : std_logic_vector(63 downto 0)
        := (others => '0');
begin
    ENABLE_O <= ack_ready;
    EVENT_VALID_O <= valid_r;
    EVENT_ADDRESS_O <= std_logic_vector(address_r);
    EVENT_POLARITY_O <= polarity_r;
    EVENT_START_O <= start_r;
    EVENT_END_O <= end_r;
    FAULT_O <= '1' when state = FAULT_HOLD else '0';
    FAULT_CODE_O <= fault_code;

    process(CLK_I)
    begin
        if rising_edge(CLK_I) then
            if RST_I = '1' then
                rail_meta <= (others => '0');
                rail_sync <= (others => '0');
                rail_prev <= (others => '0');
            else
                rail_meta <= RAIL_I;
                rail_sync <= rail_meta;
                rail_prev <= rail_sync;
            end if;
        end if;
    end process;

    process(CLK_I)
        variable complete_address : unsigned(G_ADDRESS_WIDTH-1 downto 0);
    begin
        if rising_edge(CLK_I) then
            if RST_I = '1' then
                state <= WAIT_ZERO;
                warmup <= 0;
                ack_ready <= '0';
                valid_r <= '0';
                polarity_r <= '0';
                fault_code <= "00";
                bit_count <= 0;
                lower_bits <= (others => '0');
                address_r <= (others => '0');
                first_time <= (others => '0');
                start_r <= (others => '0');
                end_r <= (others => '0');
            else
                if warmup < 3 then
                    warmup <= warmup + 1;
                end if;
                if valid_r = '1' and EVENT_READY_I = '1' then
                    valid_r <= '0';
                end if;
                case state is
                    when WAIT_ZERO =>
                        -- Backpressure is applied only at a token boundary.
                        -- Require settled spacer after reset and after ACK.
                        if warmup = 3 and rail_sync = "0000" and
                           rail_prev = "0000" and
                           (valid_r = '0' or EVENT_READY_I = '1') then
                            ack_ready <= '1';
                            state <= WAIT_TOKEN;
                        end if;
                    when WAIT_TOKEN =>
                        -- Two equal synchronized samples before acceptance.
                        -- This relies on the sender obeying four-phase hold.
                        if rail_sync = rail_prev and rail_sync /= "0000" then
                            case rail_sync is
                                when "0001" | "0010" =>
                                    if bit_count = G_ADDRESS_WIDTH-1 then
                                        fault_code <= "10";
                                        state <= FAULT_HOLD;
                                    else
                                        if bit_count = 0 then
                                            first_time <= TIME_I;
                                        end if;
                                        lower_bits(bit_count) <= rail_sync(1);
                                        bit_count <= bit_count + 1;
                                        ack_ready <= '0';
                                        state <= WAIT_ZERO;
                                    end if;
                                when "0100" | "1000" =>
                                    complete_address := lower_bits;
                                    complete_address(bit_count) := '1';
                                    address_r <= complete_address;
                                    polarity_r <= rail_sync(3);
                                    if bit_count = 0 then
                                        start_r <= TIME_I;
                                    else
                                        start_r <= first_time;
                                    end if;
                                    end_r <= TIME_I;
                                    valid_r <= '1';
                                    bit_count <= 0;
                                    lower_bits <= (others => '0');
                                    ack_ready <= '0';
                                    state <= WAIT_ZERO;
                                when others =>
                                    fault_code <= "01";
                                    state <= FAULT_HOLD;
                            end case;
                        end if;
                    when FAULT_HOLD =>
                        -- Never acknowledge the invalid token. Require
                        -- coordinated sender/receiver reset before recovery.
                        null;
                end case;
            end if;
        end if;
    end process;
end architecture;
