LIBRARY IEEE;
USE IEEE.STD_LOGIC_1164.ALL;
USE IEEE.NUMERIC_STD.ALL;

ENTITY AD7266_AXIS_DRIVER IS
    GENERIC (
        G_SPI_DIV_HALF      : POSITIVE := 10;
        G_ACQ_CYCLES        : NATURAL  := 16;
        G_CHANNEL_COUNT     : POSITIVE := 6;
        G_FIFO_DEPTH : POSITIVE := 1024;
        G_DEFAULT_PERIOD_CYCLES : POSITIVE := 1000
    );
    PORT (
        CLK_I               : IN  STD_LOGIC;
        RST_I               : IN  STD_LOGIC;

        S_CMD_TDATA_I       : IN  STD_LOGIC_VECTOR(7 DOWNTO 0);
        S_CMD_TVALID_I      : IN  STD_LOGIC;
        S_CMD_TREADY_O      : OUT STD_LOGIC;
        S_CMD_TLAST_I       : IN  STD_LOGIC;

        M_AXIS_TDATA_O      : OUT STD_LOGIC_VECTOR(7 DOWNTO 0);
        M_AXIS_TVALID_O     : OUT STD_LOGIC;
        M_AXIS_TREADY_I     : IN  STD_LOGIC;
        M_AXIS_TLAST_O      : OUT STD_LOGIC;

        ADC_CS_O            : OUT STD_LOGIC;
        ADC_SCLK_O          : OUT STD_LOGIC;
        ADC_A_O             : OUT STD_LOGIC_VECTOR(2 DOWNTO 0);
        ADC_DOUTA_I         : IN  STD_LOGIC;
        ADC_DOUTB_I         : IN  STD_LOGIC;

        ACTIVE_MASK_O       : OUT STD_LOGIC_VECTOR(7 DOWNTO 0);
        BUSY_O              : OUT STD_LOGIC;
        SAMPLE_VALID_PULSE_O: OUT STD_LOGIC;

        GLOBAL_TIME_I : IN STD_LOGIC_VECTOR(63 DOWNTO 0)
            := (OTHERS => '0');

        M_SAMPLE_TIME_O : OUT STD_LOGIC_VECTOR(63 DOWNTO 0);
        M_SAMPLE_TIME_VALID_O : OUT STD_LOGIC;

        FIFO_LEVEL_O : OUT STD_LOGIC_VECTOR(15 DOWNTO 0);
        DROPPED_COUNT_O : OUT STD_LOGIC_VECTOR(31 DOWNTO 0);
        PERIOD_CYCLES_O : OUT STD_LOGIC_VECTOR(31 DOWNTO 0);
        CONFIG_ERROR_O : OUT STD_LOGIC
    );


END ENTITY AD7266_AXIS_DRIVER;

ARCHITECTURE RTL OF AD7266_AXIS_DRIVER IS
    ATTRIBUTE X_INTERFACE_INFO : STRING;
    ATTRIBUTE X_INTERFACE_PARAMETER : STRING;

    ATTRIBUTE X_INTERFACE_INFO OF CLK_I : SIGNAL IS "xilinx.com:signal:clock:1.0 CLK_I CLK";
    ATTRIBUTE X_INTERFACE_PARAMETER OF CLK_I : SIGNAL IS "XIL_INTERFACENAME CLK_I, ASSOCIATED_BUSIF S_CMD_I:M_AXIS_O, ASSOCIATED_RESET RST_I, FREQ_HZ 100000000";

    ATTRIBUTE X_INTERFACE_INFO OF RST_I : SIGNAL IS "xilinx.com:signal:reset:1.0 RST_I RST";
    ATTRIBUTE X_INTERFACE_PARAMETER OF RST_I : SIGNAL IS "XIL_INTERFACENAME RST_I, POLARITY ACTIVE_HIGH";

    ATTRIBUTE X_INTERFACE_INFO OF S_CMD_TDATA_I : SIGNAL IS "xilinx.com:interface:axis:1.0 S_CMD_I TDATA";
    ATTRIBUTE X_INTERFACE_INFO OF S_CMD_TVALID_I : SIGNAL IS "xilinx.com:interface:axis:1.0 S_CMD_I TVALID";
    ATTRIBUTE X_INTERFACE_INFO OF S_CMD_TREADY_O : SIGNAL IS "xilinx.com:interface:axis:1.0 S_CMD_I TREADY";
    ATTRIBUTE X_INTERFACE_INFO OF S_CMD_TLAST_I : SIGNAL IS "xilinx.com:interface:axis:1.0 S_CMD_I TLAST";

    ATTRIBUTE X_INTERFACE_INFO OF M_AXIS_TDATA_O : SIGNAL IS "xilinx.com:interface:axis:1.0 M_AXIS_O TDATA";
    ATTRIBUTE X_INTERFACE_INFO OF M_AXIS_TVALID_O : SIGNAL IS "xilinx.com:interface:axis:1.0 M_AXIS_O TVALID";
    ATTRIBUTE X_INTERFACE_INFO OF M_AXIS_TREADY_I : SIGNAL IS "xilinx.com:interface:axis:1.0 M_AXIS_O TREADY";
    ATTRIBUTE X_INTERFACE_INFO OF M_AXIS_TLAST_O : SIGNAL IS "xilinx.com:interface:axis:1.0 M_AXIS_O TLAST";

    TYPE T_STATE IS (
        ST_IDLE,
        ST_ACQUIRE,
        ST_SCLK_LOW,
        ST_SCLK_HIGH
    );

    CONSTANT C_MIN_PERIOD : POSITIVE :=
        G_ACQ_CYCLES + 32 * G_SPI_DIV_HALF + 2;

    TYPE T_MEMORY IS ARRAY (0 TO G_FIFO_DEPTH-1)
        OF STD_LOGIC_VECTOR(95 DOWNTO 0);

    SIGNAL MEM_R : T_MEMORY;

    ATTRIBUTE ram_style : STRING;
    ATTRIBUTE ram_style OF MEM_R : SIGNAL IS "block";

    SIGNAL STATE_R : T_STATE := ST_IDLE;

    SIGNAL MASK_R : STD_LOGIC_VECTOR(7 DOWNTO 0)
        := (OTHERS => '0');

    SIGNAL PERIOD_R : UNSIGNED(31 DOWNTO 0) :=
        TO_UNSIGNED(G_DEFAULT_PERIOD_CYCLES,32);

    SIGNAL WAIT_R : UNSIGNED(31 DOWNTO 0)
        := (OTHERS => '0');

    -- Atomic command configuration.
    SIGNAL CMD_POS_R : NATURAL RANGE 0 TO 5 := 0;

    SIGNAL CMD_MASK_R : STD_LOGIC_VECTOR(7 DOWNTO 0)
        := (OTHERS => '0');

    SIGNAL CMD_PERIOD_R : UNSIGNED(31 DOWNTO 0)
        := (OTHERS => '0');

    SIGNAL PENDING_R : STD_LOGIC := '0';

    SIGNAL PENDING_MASK_R : STD_LOGIC_VECTOR(7 DOWNTO 0)
        := (OTHERS => '0');

    SIGNAL PENDING_PERIOD_R : UNSIGNED(31 DOWNTO 0)
        := (OTHERS => '0');

    SIGNAL CONFIG_ERROR_R : STD_LOGIC := '0';

    SIGNAL PAIR_IDX_R : NATURAL RANGE 0 TO 5 := 0;
    SIGNAL CURRENT_PAIR_R : NATURAL RANGE 0 TO 5 := 0;

    SIGNAL ACQ_COUNT_R : NATURAL RANGE 0 TO G_ACQ_CYCLES := 0;

    SIGNAL DIV_COUNT_R :
        NATURAL RANGE 0 TO G_SPI_DIV_HALF-1 := 0;

    SIGNAL BIT_COUNT_R : NATURAL RANGE 0 TO 15 := 0;

    SIGNAL ADC_CS_R : STD_LOGIC := '1';
    SIGNAL ADC_SCLK_R : STD_LOGIC := '0';

    SIGNAL ADC_A_R : STD_LOGIC_VECTOR(2 DOWNTO 0)
        := (OTHERS => '0');

    SIGNAL SHIFT_A_R : STD_LOGIC_VECTOR(15 DOWNTO 0)
        := (OTHERS => '0');

    SIGNAL SHIFT_B_R : STD_LOGIC_VECTOR(15 DOWNTO 0)
        := (OTHERS => '0');

    SIGNAL CAPTURE_TIME_R : STD_LOGIC_VECTOR(63 DOWNTO 0)
        := (OTHERS => '0');

    SIGNAL SAMPLE_PULSE_R : STD_LOGIC := '0';

    SIGNAL WR_R : NATURAL RANGE 0 TO G_FIFO_DEPTH-1 := 0;
    SIGNAL RD_R : NATURAL RANGE 0 TO G_FIFO_DEPTH-1 := 0;
    SIGNAL COUNT_R : NATURAL RANGE 0 TO G_FIFO_DEPTH := 0;

    SIGNAL DROP_R : UNSIGNED(31 DOWNTO 0)
        := (OTHERS => '0');

    -- Output staging register is independent of FIFO memory.
    SIGNAL OUT_WORD_R : STD_LOGIC_VECTOR(95 DOWNTO 0)
        := (OTHERS => '0');

    SIGNAL OUT_VALID_R : STD_LOGIC := '0';
    SIGNAL OUT_INDEX_R : NATURAL RANGE 0 TO 5 := 0;

    FUNCTION NEXT_PTR(P : NATURAL) RETURN NATURAL IS
    BEGIN
        IF P = G_FIFO_DEPTH-1 THEN
            RETURN 0;
        ELSE
            RETURN P+1;
        END IF;
    END FUNCTION;

    FUNCTION NEXT_PAIR(
        M : STD_LOGIC_VECTOR(7 DOWNTO 0);
        START_PAIR : NATURAL
    ) RETURN NATURAL IS
        VARIABLE IDX : NATURAL RANGE 0 TO 5;
    BEGIN
        FOR K IN 0 TO 5 LOOP
            IDX := (START_PAIR+K) MOD 6;
            IF M(7-IDX) = '1' THEN
                RETURN IDX;
            END IF;
        END LOOP;
        RETURN START_PAIR;
    END FUNCTION;

BEGIN

    ASSERT G_CHANNEL_COUNT = 6
        REPORT "AD7266 requires six channel pairs"
        SEVERITY FAILURE;

    ASSERT G_FIFO_DEPTH <= 65535
        REPORT "FIFO depth exceeds level output width"
        SEVERITY FAILURE;

    ASSERT G_DEFAULT_PERIOD_CYCLES >= C_MIN_PERIOD
        REPORT "Default ADC period is too short"
        SEVERITY FAILURE;

    S_CMD_TREADY_O <= NOT PENDING_R
        WHEN RST_I = '0' ELSE '0';

    ADC_CS_O <= ADC_CS_R;
    ADC_SCLK_O <= ADC_SCLK_R;
    ADC_A_O <= ADC_A_R;

    ACTIVE_MASK_O <= MASK_R;

    BUSY_O <= '0' WHEN STATE_R = ST_IDLE ELSE '1';

    SAMPLE_VALID_PULSE_O <= SAMPLE_PULSE_R;

    FIFO_LEVEL_O <= STD_LOGIC_VECTOR(
        TO_UNSIGNED(COUNT_R,16)
    );

    DROPPED_COUNT_O <= STD_LOGIC_VECTOR(DROP_R);
    PERIOD_CYCLES_O <= STD_LOGIC_VECTOR(PERIOD_R);
    CONFIG_ERROR_O <= CONFIG_ERROR_R;

    M_AXIS_TVALID_O <= OUT_VALID_R;
    M_SAMPLE_TIME_O <= OUT_WORD_R(95 DOWNTO 32);
    M_SAMPLE_TIME_VALID_O <= OUT_VALID_R;

    M_AXIS_TLAST_O <= '1'
        WHEN OUT_VALID_R = '1' AND OUT_INDEX_R = 5
        ELSE '0';

    WITH OUT_INDEX_R SELECT M_AXIS_TDATA_O <=

        STD_LOGIC_VECTOR(
            UNSIGNED(OUT_WORD_R(31 DOWNTO 24)) + 1
        ) WHEN 0,

        "0000" & OUT_WORD_R(23 DOWNTO 20) WHEN 1,

        OUT_WORD_R(19 DOWNTO 12) WHEN 2,

        STD_LOGIC_VECTOR(
            UNSIGNED(OUT_WORD_R(31 DOWNTO 24)) + 7
        ) WHEN 3,

        "0000" & OUT_WORD_R(11 DOWNTO 8) WHEN 4,

        OUT_WORD_R(7 DOWNTO 0) WHEN OTHERS;

    PROCESS(CLK_I)

        VARIABLE PUSH_V : BOOLEAN;
        VARIABLE POP_V : BOOLEAN;

        VARIABLE PAIR_V : NATURAL RANGE 0 TO 5;

        VARIABLE NEW_PERIOD_V : UNSIGNED(31 DOWNTO 0);

    BEGIN

        IF RISING_EDGE(CLK_I) THEN

            IF RST_I = '1' THEN

                STATE_R <= ST_IDLE;

                MASK_R <= (OTHERS => '0');

                PERIOD_R <= TO_UNSIGNED(
                    G_DEFAULT_PERIOD_CYCLES,32
                );

                WAIT_R <= (OTHERS => '0');

                CMD_POS_R <= 0;
                CMD_MASK_R <= (OTHERS => '0');
                CMD_PERIOD_R <= (OTHERS => '0');

                PENDING_R <= '0';
                PENDING_MASK_R <= (OTHERS => '0');
                PENDING_PERIOD_R <= (OTHERS => '0');

                CONFIG_ERROR_R <= '0';

                PAIR_IDX_R <= 0;
                CURRENT_PAIR_R <= 0;

                ACQ_COUNT_R <= 0;
                DIV_COUNT_R <= 0;
                BIT_COUNT_R <= 0;

                ADC_CS_R <= '1';
                ADC_SCLK_R <= '0';
                ADC_A_R <= (OTHERS => '0');

                SHIFT_A_R <= (OTHERS => '0');
                SHIFT_B_R <= (OTHERS => '0');

                CAPTURE_TIME_R <= (OTHERS => '0');
                SAMPLE_PULSE_R <= '0';

                WR_R <= 0;
                RD_R <= 0;
                COUNT_R <= 0;
                DROP_R <= (OTHERS => '0');

                OUT_WORD_R <= (OTHERS => '0');
                OUT_VALID_R <= '0';
                OUT_INDEX_R <= 0;

            ELSE

                PUSH_V := FALSE;
                POP_V := FALSE;
                SAMPLE_PULSE_R <= '0';

                -- Command parser.
                -- Accept exactly one or five bytes.

                IF S_CMD_TVALID_I = '1' AND
                   PENDING_R = '0' THEN

                    CASE CMD_POS_R IS

                        WHEN 0 =>

                            CMD_MASK_R <=
                                S_CMD_TDATA_I AND X"FC";

                            CMD_PERIOD_R <=
                                (OTHERS => '0');

                            IF S_CMD_TLAST_I = '1' THEN

                                PENDING_MASK_R <=
                                    S_CMD_TDATA_I AND X"FC";

                                PENDING_PERIOD_R <= PERIOD_R;
                                PENDING_R <= '1';

                            ELSE

                                CMD_POS_R <= 1;

                            END IF;

                        WHEN 1 TO 4 =>

                            NEW_PERIOD_V :=
                                CMD_PERIOD_R(23 DOWNTO 0) &
                                UNSIGNED(S_CMD_TDATA_I);

                            CMD_PERIOD_R <= NEW_PERIOD_V;

                            IF S_CMD_TLAST_I = '1' THEN

                                IF CMD_POS_R = 4 AND
                                   NEW_PERIOD_V >=
                                   TO_UNSIGNED(C_MIN_PERIOD,32)
                                THEN

                                    PENDING_MASK_R <=
                                        CMD_MASK_R;

                                    PENDING_PERIOD_R <=
                                        NEW_PERIOD_V;

                                    PENDING_R <= '1';

                                ELSE

                                    CONFIG_ERROR_R <= '1';

                                END IF;

                                CMD_POS_R <= 0;

                            ELSIF CMD_POS_R = 4 THEN

                                CONFIG_ERROR_R <= '1';
                                CMD_POS_R <= 5;

                            ELSE

                                CMD_POS_R <= CMD_POS_R+1;

                            END IF;

                        WHEN OTHERS =>

                            -- Discard malformed frame tail.
                            IF S_CMD_TLAST_I = '1' THEN
                                CMD_POS_R <= 0;
                            END IF;

                    END CASE;

                END IF;

                -- Free-running conversion interval.

                IF WAIT_R /= 0 THEN
                    WAIT_R <= WAIT_R-1;
                END IF;

                CASE STATE_R IS

                    WHEN ST_IDLE =>

                        ADC_CS_R <= '1';
                        ADC_SCLK_R <= '0';

                        IF PENDING_R = '1' THEN

                            -- Apply new settings only
                            -- between conversions.

                            MASK_R <= PENDING_MASK_R;
                            PERIOD_R <= PENDING_PERIOD_R;

                            PENDING_R <= '0';
                            PAIR_IDX_R <= 0;

                            WAIT_R <= (OTHERS => '0');

                        ELSIF MASK_R(7 DOWNTO 2) /= "000000"
                              AND WAIT_R = 0 THEN

                            PAIR_V :=
                                NEXT_PAIR(MASK_R,PAIR_IDX_R);

                            CURRENT_PAIR_R <= PAIR_V;

                            ADC_A_R <= STD_LOGIC_VECTOR(
                                TO_UNSIGNED(PAIR_V,3)
                            );

                            ACQ_COUNT_R <= 0;
                            WAIT_R <= PERIOD_R-1;
                            STATE_R <= ST_ACQUIRE;

                        END IF;

                    WHEN ST_ACQUIRE =>

                        IF ACQ_COUNT_R = G_ACQ_CYCLES THEN

                            ADC_CS_R <= '0';

                            -- Conversion start / aperture.
                            CAPTURE_TIME_R <= GLOBAL_TIME_I;

                            DIV_COUNT_R <= 0;
                            BIT_COUNT_R <= 0;

                            SHIFT_A_R <= (OTHERS => '0');
                            SHIFT_B_R <= (OTHERS => '0');

                            STATE_R <= ST_SCLK_LOW;

                        ELSE

                            ACQ_COUNT_R <= ACQ_COUNT_R+1;

                        END IF;

                    WHEN ST_SCLK_LOW =>

                        IF DIV_COUNT_R = G_SPI_DIV_HALF-1 THEN

                            DIV_COUNT_R <= 0;
                            ADC_SCLK_R <= '1';

                            SHIFT_A_R <=
                                SHIFT_A_R(14 DOWNTO 0) &
                                ADC_DOUTA_I;

                            SHIFT_B_R <=
                                SHIFT_B_R(14 DOWNTO 0) &
                                ADC_DOUTB_I;

                            STATE_R <= ST_SCLK_HIGH;

                        ELSE

                            DIV_COUNT_R <= DIV_COUNT_R+1;

                        END IF;

                    WHEN ST_SCLK_HIGH =>

                        IF DIV_COUNT_R = G_SPI_DIV_HALF-1 THEN

                            DIV_COUNT_R <= 0;
                            ADC_SCLK_R <= '0';

                            IF BIT_COUNT_R = 15 THEN

                                ADC_CS_R <= '1';
                                SAMPLE_PULSE_R <= '1';

                                -- Sample acquisition never
                                -- waits for telemetry.

                                IF COUNT_R < G_FIFO_DEPTH THEN

                                    MEM_R(WR_R) <=
                                        CAPTURE_TIME_R &
                                        STD_LOGIC_VECTOR(
                                            TO_UNSIGNED(
                                                CURRENT_PAIR_R,8
                                            )
                                        ) &
                                        SHIFT_A_R(13 DOWNTO 2) &
                                        SHIFT_B_R(13 DOWNTO 2);

                                    WR_R <= NEXT_PTR(WR_R);
                                    PUSH_V := TRUE;

                                ELSE

                                    -- Drop newest sample pair.
                                    -- Saturate the loss counter.

                                    IF DROP_R /= X"FFFFFFFF" THEN
                                        DROP_R <= DROP_R+1;
                                    END IF;

                                END IF;

                                PAIR_IDX_R <=
                                    (CURRENT_PAIR_R+1) MOD 6;

                                STATE_R <= ST_IDLE;

                            ELSE

                                BIT_COUNT_R <= BIT_COUNT_R+1;
                                STATE_R <= ST_SCLK_LOW;

                            END IF;

                        ELSE

                            DIV_COUNT_R <= DIV_COUNT_R+1;

                        END IF;

                END CASE;

                -- Independent FIFO read and AXI serializer.
                -- No memory reset: permit BRAM inference.

                IF OUT_VALID_R = '0' THEN

                    IF COUNT_R > 0 THEN

                        OUT_WORD_R <= MEM_R(RD_R);
                        RD_R <= NEXT_PTR(RD_R);

                        OUT_INDEX_R <= 0;
                        OUT_VALID_R <= '1';

                        POP_V := TRUE;

                    END IF;

                ELSIF M_AXIS_TREADY_I = '1' THEN

                    IF OUT_INDEX_R = 5 THEN

                        OUT_VALID_R <= '0';
                        OUT_INDEX_R <= 0;

                    ELSE

                        OUT_INDEX_R <= OUT_INDEX_R+1;

                    END IF;

                END IF;

                IF PUSH_V AND NOT POP_V THEN

                    COUNT_R <= COUNT_R+1;

                ELSIF POP_V AND NOT PUSH_V THEN

                    COUNT_R <= COUNT_R-1;

                END IF;

            END IF;

        END IF;

    END PROCESS;

END ARCHITECTURE RTL;