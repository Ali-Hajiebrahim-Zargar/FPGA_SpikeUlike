# Physical engineering build candidate (2026-12-23)

Owner confirmed all 19 connections and instructed proceeding to BOOT.BIN without further electrical checks. PE1 R4.9 and XU5 R1.4 schematics were provided; measured rail voltages and SC direction not independently verified. This is an offline build candidate, not an electrically qualified hardware release. Do not deploy before review of build reports. The isolated wrapper remains the default.

Physical wrapper: fixed 19 pins, tri-state eight outputs while disarmed/reset or programming permit false. Permit requires programmer success/done/bias, no busy/error/overflow. Sample physical LAST/OBS rails through two flops, require 16 cycles zero and disarmed before mapping/ARM. This is a spacer observation, not proof of ASIC silence; host must ensure traffic stopped. Host CONFIG_TAXEL_MAP is the assertion of the actual mask; programming success is not mask readback. Reprogramming invalidates trust and stops RX. No independent hardware emergency-stop, lease, or automatic injection; no claim of safe live reprogramming. Physical wrapper and routed timing not yet verified.

Firmware V1 source upper bound extends 09 to 0A; V2 remains Spike-only. Existing DMA 64-byte telemetry buffer can hold 43-byte SNBL replies and 29-byte events. Firmware must be rebuilt; reusing the old Phase2 application ELF would reject SNBL commands. Phase2 release is unchanged.

Build sequence: fresh physical project, synth/route, timing/DRC gate, .bit/.xsa, then rebuild Vitis platform/firmware and Bootgen. New launcher executes first stage only, never programs FPGA or replaces existing BOOT.BIN. All build artifacts local until validated.
