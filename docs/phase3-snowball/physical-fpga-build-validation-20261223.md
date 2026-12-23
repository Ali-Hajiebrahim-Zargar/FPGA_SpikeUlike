# Physical FPGA build evidence

Owner console, 2026-12-23 17:25:31--18:23:20, Vivado 2025.1, commit 94de1fab72aefb4b11dc430065f5627fc9b2fff6. Full fresh project and implementation succeeded. Exact markers PHASE3_SNBL_PHYSICAL_BD_CONNECTED, PHASE3_SNBL_CONSTRAINTS_REGISTERED, PHASE3_SNBL_PHYSICAL_PORTS=19, PHASE3_FPGA_BUILD_PASS and PHASE3_FPGA_ARTIFACTS_PASS. Routed timing gate: setup +0.262 ns, hold +0.011 ns, timing constraints met; bitgen DRC 0 errors. Output C:/p3f_20261223_172528/artifacts.

- Mercury_XU5_Phase3.bit SHA256 9D4EEB1A957E02149CB85B1365053B843B36E415AC0DA70EACB2ECF69551956A
- Mercury_XU5_Phase3.xsa SHA256 C115F2B9085A274188B3F49C830094F2B544F8C1BE6CD67D11EF27A35560B73C

Implementation log contains 32 occurrences of Designutils 20-1280 critical warnings about missing module constraints in HPU optional FIFO IP (SAER, GT data/message, and ZYNQ rather than ZYNQUPLUS RX/TX FIFO variants). They did not prevent timing/DRC/bitstream generation. They are consistent with optional disabled IP or alternate device variants, but not independently proven irrelevant from console alone. CDC and methodology reports generated, not yet inspected. No physical tests. Electrical assumptions from prior candidate retained. 

Next stage: new workspace from exact XSA, import validated Phase2 BSP library sections, regenerate, apply existing PHY and UART patches, compare lwIP macros with prior successful Phase2 workspace, build platform and updated app, package three partitions with Bootgen. New automation not yet run; no SD card or previous release touched. Bootgen readout must be reviewed before release acceptance.
