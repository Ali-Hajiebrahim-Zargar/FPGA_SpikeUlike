# Windows GUI binary

The executable is the exact Qt 6.12.0 MinGW x64 Release build. It requires the matching Qt and MinGW runtime. Use the root README's `windeployqt --release --compiler-runtime` instructions with the executable in a writable deployment directory. Third-party runtime DLLs are intentionally not uploaded to the public repository; the complete deployed local GUI remains at the original Windows release path. Review Qt/MinGW redistribution licenses before publishing a self-contained runtime bundle.
