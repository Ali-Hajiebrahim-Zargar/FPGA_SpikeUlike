library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity waveform_playback_progress_32ch is

    port (
        CLK_I : in std_logic;
        RST_I : in std_logic;
        LOAD_TOTAL_I : in std_logic_vector(1023 downto 0);
        LOAD_VALID_I : in std_logic_vector(31 downto 0);
        LOAD_READY_O : out std_logic_vector(31 downto 0);
        LOAD_DONE_O : out std_logic_vector(31 downto 0);
        LOAD_ERROR_O : out std_logic_vector(31 downto 0);
        REUSE_SAFE_I : in std_logic_vector(31 downto 0);
        START_VALID_I : in std_logic_vector(31 downto 0);
        START_READY_O : out std_logic_vector(31 downto 0);
        STOP_REQUEST_I : in std_logic_vector(31 downto 0);
        SAMPLE_ACCEPT_I : in std_logic_vector(31 downto 0);
        SAMPLE_APPLIED_I : in std_logic_vector(31 downto 0);
        DRAIN_SAFE_I : in std_logic_vector(31 downto 0);
        SAMPLE_ADMIT_O : out std_logic_vector(31 downto 0);
        TOTAL_O : out std_logic_vector(1023 downto 0);
        ACCEPTED_O : out std_logic_vector(1023 downto 0);
        APPLIED_O : out std_logic_vector(1023 downto 0);
        REMAINING_O : out std_logic_vector(1023 downto 0);
        INFLIGHT_O : out std_logic_vector(31 downto 0);
        ARMED_O : out std_logic_vector(31 downto 0);
        RUNNING_O : out std_logic_vector(31 downto 0);
        STOPPING_O : out std_logic_vector(31 downto 0);
        STOPPED_O : out std_logic_vector(31 downto 0);
        FINISHED_O : out std_logic_vector(31 downto 0);
        FINISHED_PULSE_O : out std_logic_vector(31 downto 0);
        PROTOCOL_ERROR_O : out std_logic_vector(31 downto 0);
        LOOP_ENABLE_I : in std_logic_vector(31 downto 0) := (others => '0')
    );

end entity;

architecture rtl of waveform_playback_progress_32ch is

begin

    -- Each global channel has an independent controller.
    -- Channel zero occupies the least-significant slice.

    channels : for ch in 0 to 31 generate

    begin

        progress_core : entity work.waveform_playback_progress

            port map (
                CLK_I => CLK_I,
                RST_I => RST_I,
                LOAD_TOTAL_I => LOAD_TOTAL_I(32*ch+31 downto 32*ch),
                LOAD_VALID_I => LOAD_VALID_I(ch),
                LOAD_READY_O => LOAD_READY_O(ch),
                LOAD_DONE_O => LOAD_DONE_O(ch),
                LOAD_ERROR_O => LOAD_ERROR_O(ch),
                REUSE_SAFE_I => REUSE_SAFE_I(ch),
                START_VALID_I => START_VALID_I(ch),
                START_READY_O => START_READY_O(ch),
                STOP_REQUEST_I => STOP_REQUEST_I(ch),
                SAMPLE_ACCEPT_I => SAMPLE_ACCEPT_I(ch),
                SAMPLE_APPLIED_I => SAMPLE_APPLIED_I(ch),
                DRAIN_SAFE_I => DRAIN_SAFE_I(ch),
                SAMPLE_ADMIT_O => SAMPLE_ADMIT_O(ch),
                TOTAL_O => TOTAL_O(32*ch+31 downto 32*ch),
                ACCEPTED_O => ACCEPTED_O(32*ch+31 downto 32*ch),
                APPLIED_O => APPLIED_O(32*ch+31 downto 32*ch),
                REMAINING_O => REMAINING_O(32*ch+31 downto 32*ch),
                INFLIGHT_O => INFLIGHT_O(ch),
                ARMED_O => ARMED_O(ch),
                RUNNING_O => RUNNING_O(ch),
                STOPPING_O => STOPPING_O(ch),
                STOPPED_O => STOPPED_O(ch),
                FINISHED_O => FINISHED_O(ch),
                FINISHED_PULSE_O => FINISHED_PULSE_O(ch),
                PROTOCOL_ERROR_O => PROTOCOL_ERROR_O(ch),
            LOOP_ENABLE_I => LOOP_ENABLE_I(ch)
            );

    end generate;

end architecture;
