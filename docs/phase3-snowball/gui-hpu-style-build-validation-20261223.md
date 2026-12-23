# HPU-style Snowball GUI build validation — 2026-12-23

Owner-provided 852-line console log for source commit 5e2fe779c0bc1ff04271341816b58efc6ea398f1. Fresh Windows x64 Release build, GCC 13.1.0, Qt 6.12.0 environment, CMake/Ninja. Configure 10.9s, 81/81 build steps completed, 30/30 CTest tests passed in 30.06s, including snbl_protocol and all 29 prior tests. Qt/MinGW deployment completed. Exact final marker PHASE3_GUI_BUILD_PASS.

Executable: C:/p3gui_20261223_190023/release/Mercury_XU5_GUI.exe
SHA256: 1898DED457CFFDCD4C126D688645825672F9D3812BCD0C63DCB638B96070496C

Warnings: misleading indentation in SNBL protocol and existing source; missing optional Vulkan headers and Direct3D compiler DLLs; optional OpenSSL plugin skipped. No blocking errors. No dedicated automated HPU-style Snowball widget interaction or physical event reception test in this build. Owner previously reported PAER events but no SNBL events; cause remains unresolved until read-only status confirms the receiver state. Next: open the new executable, connect to the existing Phase3 boot image, inspect Snowball AER > Control and pin status with auto read enabled. No ARM or configuration change requested at this step. Boot image unchanged. Executable resides on owner's Windows PC; only build evidence is committed here.
