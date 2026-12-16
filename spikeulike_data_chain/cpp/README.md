# Minimal C++ programming chain

The library reads the same four JSON files as the Python generator and
returns exactly 3371 logical bits in transmission order. The original
Python code and GUI are unchanged.

Requirements: C++17, CMake >= 3.16, Boost >= 1.83 (Boost.JSON headers).
Python with numpy and matplotlib is needed only for the equivalence test.

From the repository root:

```sh
cmake -S cpp -B build-cpp
cmake --build build-cpp
ctest --test-dir build-cpp --output-on-failure
./build-cpp/spikeulike_chain configs > cpp_bits.txt
```

For a library-only build without Python, configure with `-DBUILD_TESTING=OFF`.

Use the same library from a C++ application:

```cpp
#include "programming_chain.hpp"

auto config = spikeulike::Configuration::load("configs");
config.voltages[0].as_object()["voltage"] = 0.9;
auto bits = spikeulike::generateBitSequence(config);
```

The CTest test runs the unchanged Python FileGenerator and compares every
bit against the C++ CLI for the default, mixed and legacy PAER configurations.
It reports differing global bit indices on failure. The port deliberately
preserves Python rounding, capacitor enumeration and the shared unused-mask
behavior, bias selection and transmission order rather than changing
the underlying electrical algorithms. It expects the current full-chip
configuration, eight positive capacitors and distinct positive master currents.
Only SI-suffixed currents are supported.

The initial port is intentionally restricted to raw bit generation.
GUI/FPGA integration, metadata and simulation file exporters can be added
after equivalence is established.
