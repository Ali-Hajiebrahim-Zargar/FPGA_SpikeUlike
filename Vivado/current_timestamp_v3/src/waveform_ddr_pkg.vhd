library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

package waveform_ddr_pkg is

    subtype wf_u32 is unsigned(31 downto 0);
    subtype wf_u64 is unsigned(63 downto 0);

    constant WF_DDR_BASE : wf_u32 :=
        x"40000000";

    constant WF_DDR_LIMIT : wf_u32 :=
        x"60000000";

    constant WF_DDR_SIZE : wf_u32 :=
        x"20000000";

    constant WF_CHANNEL_COUNT : positive := 32;

    constant WF_SAMPLE_BYTES : positive := 2;

    constant WF_BUFFER_ALIGNMENT : positive := 64;

    constant WF_AXI_BEAT_BYTES : positive := 16;

    constant WF_AXI_MAX_BEATS : positive := 16;

    constant WF_SAMPLES_PER_BEAT : positive := 8;

    constant WF_MAX_BURST_SAMPLES : positive := 128;

    constant WF_AXI_ARSIZE :
        std_logic_vector(2 downto 0) := "100";

    constant WF_AXI_ARBURST :
        std_logic_vector(1 downto 0) := "01";

    function wf_descriptor_valid(
        address : wf_u32;
        sample_count : wf_u32
    ) return boolean;

    function wf_burst_beats(
        address : wf_u32;
        remaining_samples : wf_u32
    ) return natural;

    function wf_burst_samples(
        address : wf_u32;
        remaining_samples : wf_u32
    ) return natural;

end package waveform_ddr_pkg;


package body waveform_ddr_pkg is

    function wf_descriptor_valid(
        address : wf_u32;
        sample_count : wf_u32
    ) return boolean is

        variable byte_count : wf_u64;
        variable padded_count : wf_u64;
        variable end_address : wf_u64;

    begin

        if sample_count = 0 then
            return false;
        end if;

        if address < WF_DDR_BASE or
           address >= WF_DDR_LIMIT then

            return false;
        end if;

        if address(5 downto 0) /= "000000" then
            return false;
        end if;

        -- Use 64-bit arithmetic to avoid overflow
        -- when the 32-bit sample count is large.

        byte_count :=
            shift_left(resize(sample_count,64),1);

        padded_count := byte_count + 63;

        padded_count(5 downto 0) :=
            (others => '0');

        end_address :=
            resize(address,64) + padded_count;

        return end_address <=
            resize(WF_DDR_LIMIT,64);

    end function;


    function wf_burst_beats(
        address : wf_u32;
        remaining_samples : wf_u32
    ) return natural is

        variable remaining_bytes : wf_u64;
        variable padded_bytes : wf_u64;

        variable needed_beats :
            natural range 0 to WF_AXI_MAX_BEATS;

        variable boundary_beats :
            natural range 1 to 256;

    begin

        if remaining_samples = 0 then
            return 0;
        end if;

        if address < WF_DDR_BASE or
           address >= WF_DDR_LIMIT then

            return 0;
        end if;

        -- Subsequent burst addresses require only
        -- AXI beat alignment, not buffer alignment.

        if address(3 downto 0) /= "0000" then
            return 0;
        end if;

        remaining_bytes :=
            shift_left(
                resize(remaining_samples,64),1
            );

        padded_bytes := remaining_bytes + 15;

        padded_bytes(3 downto 0) :=
            (others => '0');

        -- Reject any request whose padded extent
        -- would exceed the reserved DDR window.

        if resize(address,64) + padded_bytes >
           resize(WF_DDR_LIMIT,64) then

            return 0;
        end if;

        if remaining_samples >
           to_unsigned(WF_MAX_BURST_SAMPLES,32)
        then

            needed_beats := WF_AXI_MAX_BEATS;

        else

            needed_beats :=
                (to_integer(remaining_samples)+7)/8;

        end if;

        -- Number of aligned beats available before
        -- the next 4 KiB address boundary.

        boundary_beats :=
            256 - to_integer(address(11 downto 4));

        if needed_beats > boundary_beats then

            return boundary_beats;

        else

            return needed_beats;

        end if;

    end function;


    function wf_burst_samples(
        address : wf_u32;
        remaining_samples : wf_u32
    ) return natural is

        variable beats : natural;
        variable capacity : natural;

    begin

        beats := wf_burst_beats(
            address,
            remaining_samples
        );

        if beats = 0 then
            return 0;
        end if;

        capacity := beats * WF_SAMPLES_PER_BEAT;

        if remaining_samples <
           to_unsigned(capacity,32) then

            return to_integer(remaining_samples);

        else

            return capacity;

        end if;

    end function;

end package body waveform_ddr_pkg;