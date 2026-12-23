library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

-- Full-frame command gate. No command side effect until complete valid frame.
-- TC payload: opcode, transaction ID32 BE, opcode-specific arguments.
-- Argument bytes left aligned in CMD_ARGS_O, unused bytes zero.
-- Reply: 51, opcode, transaction ID32 BE, status, 24 result bytes.
-- Backend must reply once per accepted command, holding RSP_VALID until ready.
-- Status 00 success, 01 malformed, 02 unknown opcode, 03 reserved bits/arg.
-- Backend status codes >=10 hex reserved for execution failures.
-- No replay cache; transaction ID is correlation only.
entity axis_snbl_command_interface is
    port (
        CLK_I, RST_I : in std_logic;
        TIME_I : in std_logic_vector(63 downto 0);
        S_TDATA_I : in std_logic_vector(7 downto 0);
        S_TKEEP_I : in std_logic_vector(0 downto 0);
        S_TVALID_I, S_TLAST_I : in std_logic;
        S_TREADY_O : out std_logic;
        CMD_OPCODE_O : out std_logic_vector(7 downto 0);
        CMD_TXID_O : out std_logic_vector(31 downto 0);
        CMD_ARGS_O : out std_logic_vector(127 downto 0);
        CMD_VALID_O : out std_logic;
        CMD_READY_I : in std_logic;
        RSP_STATUS_I : in std_logic_vector(7 downto 0);
        RSP_DATA_I : in std_logic_vector(191 downto 0);
        RSP_VALID_I : in std_logic;
        RSP_READY_O : out std_logic;
        M_TDATA_O : out std_logic_vector(7 downto 0);
        M_TVALID_O, M_TLAST_O : out std_logic;
        M_TREADY_I : in std_logic;
        M_TIME_O : out std_logic_vector(63 downto 0);
        M_TIME_VALID_O : out std_logic;
        BUSY_O : out std_logic
    );
end entity;

architecture rtl of axis_snbl_command_interface is
    type state_t is (RECEIVE, VALIDATE, DISPATCH, WAIT_REPLY, SEND_REPLY);
    signal state : state_t := RECEIVE;
    -- At most 21 bytes stored, excess consumed without indexing outside.
    signal frame : std_logic_vector(167 downto 0) := (others=>'0');
    signal count : natural range 0 to 21 := 0;
    signal malformed : std_logic := '0';
    signal reply : std_logic_vector(247 downto 0) := (others=>'0');
    signal stamp : std_logic_vector(63 downto 0) := (others=>'0');
    signal idx : natural range 0 to 30 := 0;

    function expected_length(op : std_logic_vector(7 downto 0)) return natural is
    begin
        case op is
            when x"01" | x"04" | x"07" | x"08" => return 5;
            when x"02" => return 18;
            when x"03" | x"05" => return 6;
            when x"06" => return 15;
            when others => return 0;
        end case;
    end function;

    function args_valid(op : std_logic_vector(7 downto 0);
                        a : std_logic_vector(127 downto 0)) return boolean is
    begin
        case op is
            when x"02" =>
                -- in-map6, out-map4, in-inv2, out-inv1.
                return a(127 downto 124)="0000" and a(47 downto 43)="00000";
            when x"03" =>
                return a(127 downto 120)=x"00" or a(127 downto 120)=x"01";
            when x"06" =>
                -- mask9 (top six reserved bits), extra1.
                return a(127 downto 122)="000000" and
                       (a(55 downto 48)=x"00" or a(55 downto 48)=x"01");
            when others => return true;
        end case;
    end function;
begin
    S_TREADY_O <= '1' when state=RECEIVE and RST_I='0' else '0';
    CMD_OPCODE_O <= frame(167 downto 160);
    CMD_TXID_O <= frame(159 downto 128);
    CMD_ARGS_O <= frame(127 downto 0);
    CMD_VALID_O <= '1' when state=DISPATCH and RST_I='0' else '0';
    RSP_READY_O <= '1' when state=WAIT_REPLY and RST_I='0' else '0';
    M_TDATA_O <= reply(247-8*idx downto 240-8*idx);
    M_TVALID_O <= '1' when state=SEND_REPLY and RST_I='0' else '0';
    M_TLAST_O <= '1' when state=SEND_REPLY and idx=30 and RST_I='0' else '0';
    M_TIME_O <= stamp;
    M_TIME_VALID_O <= '1' when state=SEND_REPLY and RST_I='0' else '0';
    BUSY_O <= '0' when state=RECEIVE and count=0 else '1';

    process(CLK_I)
        variable len : natural;
        variable status : std_logic_vector(7 downto 0);
        variable tx : std_logic_vector(31 downto 0);
        variable op : std_logic_vector(7 downto 0);
    begin
        if rising_edge(CLK_I) then
            if RST_I='1' then
                state <= RECEIVE;
                frame <= (others=>'0');
                count <= 0;
                malformed <= '0';
                reply <= (others=>'0');
                stamp <= (others=>'0');
                idx <= 0;
            else
                case state is
                    when RECEIVE =>
                        if S_TVALID_I='1' then
                            if count<21 then
                                frame(167-8*count downto 160-8*count) <= S_TDATA_I;
                                count <= count+1;
                            else
                                malformed <= '1';
                            end if;
                            if S_TKEEP_I/="1" or is_x(S_TDATA_I) then
                                malformed <= '1';
                            end if;
                            if S_TLAST_I='1' then state <= VALIDATE; end if;
                        end if;
                    when VALIDATE =>
                        len := expected_length(frame(167 downto 160));
                        status := x"00";
                        if malformed='1' or count<5 then status:=x"01";
                        elsif len=0 then status:=x"02";
                        elsif count/=len then status:=x"01";
                        elsif not args_valid(frame(167 downto 160),frame(127 downto 0)) then status:=x"03";
                        end if;
                        if status=x"00" then
                            state <= DISPATCH;
                        else
                            op := frame(167 downto 160);
                            tx := frame(159 downto 128);
                            if count<5 or is_x(tx) then tx := (others=>'0'); end if;
                            if is_x(op) then op := (others=>'0'); end if;
                            reply <= x"51" & op & tx & status & (191 downto 0=>'0');
                            stamp <= TIME_I;
                            idx <= 0;
                            state <= SEND_REPLY;
                        end if;
                    when DISPATCH =>
                        if CMD_READY_I='1' then state <= WAIT_REPLY; end if;
                    when WAIT_REPLY =>
                        if RSP_VALID_I='1' then
                            reply <= x"51" & frame(167 downto 128) & RSP_STATUS_I & RSP_DATA_I;
                            stamp <= TIME_I;
                            idx <= 0;
                            state <= SEND_REPLY;
                        end if;
                    when SEND_REPLY =>
                        if M_TREADY_I='1' then
                            if idx=30 then
                                state <= RECEIVE;
                                frame <= (others=>'0');
                                count <= 0;
                                malformed <= '0';
                                idx <= 0;
                            else idx <= idx+1; end if;
                        end if;
                end case;
            end if;
        end if;
    end process;
end architecture;
