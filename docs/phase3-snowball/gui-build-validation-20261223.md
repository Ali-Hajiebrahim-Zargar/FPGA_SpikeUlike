# Phase 3 Windows GUI build validation — 2026-12-23

Owner console, 868 lines, source commit 837a7ee12b742b0576e4f4756944aec610cd435f. Fresh Windows x64 Release build using Qt 6.12.0, GNU 13.1.0, CMake/Ninja. Configure 83.3s, 81/81 build steps completed, 30/30 CTest tests passed in 29.63s including snbl_protocol and all 29 prior tests. windeployqt completed and deployed Qt6 Core, Gui, Network, Svg, Widgets, MinGW runtime, Windows platform and other plugins. Exact final marker PHASE3_GUI_BUILD_PASS.

Executable: C:/p3gui_20261223_184624/release/Mercury_XU5_GUI.exe
SHA256: 6B4B5FE584A7F08195641C7BAFEA1899B4688F79043E271222D465272E5F0D92

Warnings: misleading indentation in new snbl_protocol.hpp and existing source; optional Vulkan headers missing; deployment skips optional OpenSSL plugin and warns dxcompiler/dxil absent. No blocking compile, test or deployment failure. The full runtime directory must accompany executable. Tests are not a physical Snowball integration test; new tab startup and on-board readback not yet demonstrated. Existing Phase2 release untouched. Binary remains on owner's Windows PC; this commit records evidence, not the executable itself. Phase3 BOOT.BIN previously built and unchanged. Next: launch new GUI and verify new tab before hardware writes.
