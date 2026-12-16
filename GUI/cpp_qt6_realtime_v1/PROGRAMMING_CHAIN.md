# SpikeUlike programming chain

The native Qt GUI links the C++ encoder in `../../spikeulike_data_chain/cpp`.
Its default configuration directory is `../../spikeulike_data_chain/configs`
relative to the GUI source directory. No separate checkout is required.
The four files are global.json, biases.json, voltages.json and taxels.json.

## macOS

From GUI/cpp_qt6_realtime_v1:

```sh
brew install cmake qt@6 boost
cmake --fresh -S . -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$(brew --prefix qt@6);$(brew --prefix boost)" \
    -DXU5_BUILD_GUI=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/bin/Mercury_XU5_GUI
```

## Windows

With Qt 6.5+, MSVC 2022 and Boost 1.83+ (Boost.JSON headers):

```powershell
.\build-windows.ps1
```

If Boost is not discovered, pass `-BoostDir` pointing to the directory containing
BoostConfig.cmake. For an external encoder checkout, optionally pass
`-SpikeUlikeChainDir` on Windows or `-DSPIKEULIKE_CHAIN_DIR=/absolute/path` to CMake.
The GUI always requires the encoder; headless protocol-only builds do not.

## Use

The SpikeUlike tab is a standalone configuration editor (native Qt Widgets by default, optional embedded web interface for comparison). It loads
the default JSON files on startup, allows offline edits and regenerates the
entire 3371-bit sequence with the existing C++ encoder after each accepted edit.

- Select a programming block and a circuit instance. Taxels can be inspected individually or selected in groups. Instance cards
  follow transmission order and the names match the JSON configuration.
- Edit all 23 output buffers independently (or use Enable all/Disable all in the native editor), target FA/SA gains, circuit enable states, sweep direction, five individual
  PAER bits, voltages and buffers, bias currents and transistor type, and shared flags.
  Apply numeric/text inputs explicitly; toggles update immediately.
- The inspector displays the selected instance's encoded bits in transmission
  order; hover for exact index and field. Orange marks bits changed relative to
  the loaded configuration. For bulk selection the focused taxel is displayed.
- Undo, redo and reset operate on the working configuration. Save as writes the
  four JSON files into a new directory without overwriting the loaded files.
  Export all bits saves the complete chronological binary sequence; instance and block exports are available in the native editor.
- Program chip sends the generated chain through the existing command function.
  Editing never transmits anything. The displayed last queued chain is not
  hardware confirmation; HDL inserts C5 and UDP echo is not completion.
- The programming log can be expanded at the bottom of the tab.

The default path points to the source checkout. If moved to another machine,
select the desired JSON directory manually. DAC, ADC and HPU controls and the
network worker are unchanged. The editor has no network socket.

## Tests

The existing programming_bits and programming_config tests check packing,
V2 framing and the bundled JSON encoder. The configuration_editor test adds
metadata indices, independent output buffer and PAER bits, bulk edits, failure atomicity, history,
save/reload and programming packet checks. The electrical encoding algorithms
are unchanged. Output buffer bits use the optional `output_buffer_bits` array of 23 booleans in transmission order (`buf_1` through `buf_23`). The legacy `output_buffers_enabled` flag remains the fallback; individual edits migrate it to the array. Metadata is a read-only description of the reference Python
inspector layout, checked by the regression tests; it does not encode bits.

These tests do not replace the Python/C++ equivalence tests in the original
data-chain repository or hardware validation. Bundled Windows executables
are not rebuilt by these source changes.

## Original web frontend

The default build uses only native Qt Widgets and QPainter. To compare against the original HTML/CSS/JavaScript, configure with `-DXU5_WEB_CHIP_EDITOR=ON`.
The assets are bundled in Qt resources; no Python, Flask, HTTP server or
internet connection is required. Qt WebChannel calls the same C++ configuration
model. The original block overview, search, bit navigation, bulk editing, theme
switching and ideal electrical readouts are retained. Spectre IC paths are
not implemented in this bridge and are shown as unspecified.

Install matching Qt WebEngine and WebChannel development modules in addition
to Widgets and Network. On Homebrew use `brew install qt@6 qtwebengine qtwebchannel boost`.
If needed, include their prefixes in CMAKE_PREFIX_PATH. To explicitly build the native
Qt Widgets editor, configure with `-DXU5_WEB_CHIP_EDITOR=OFF`.
On Windows select Qt WebEngine and WebChannel in the Qt installer; deploy
the matching runtime with windeployqt.

The browser renders configuration only. ADC/HPU samples and DAC controls
do not pass through it. CPU/RAM overhead and acquisition throughput still
require measurement on the target machine.

The native editor reproduces the original overview, colored circuit cards, search, bulk selection, clickable bit cells, ideal encoded values, bit navigation, and light/dark themes. The IC paths follow the Python reference mapping; unknown voltage and SA-pad paths remain unspecified. Configuration export writes a new directory of four JSON files rather than a ZIP archive.

The native instance cards now show electrical target settings, enabled/disabled states, sweep direction, and ideal encoded voltage/current where relevant. Filters affect the visible instance cards only, not bulk-selection targets or exported data. Orange outlines and the Modified bits filter refer to encoded bit differences from the loaded configuration. Programming chain details are collapsed by default; Expand reveals the existing raw sequence, field cells, IC path and bit inspector. The encoder continues to regenerate all bits after every accepted edit.

The native editor keeps the working configuration directory name and supply voltages in the fixed toolbar; hover over the directory name for the full absolute path. The instance list and parameter inspector scroll independently beneath the compact overview. The global bit jump and visible programming log have been removed; previous/next bit navigation is retained in the expanded inspector, and the latest diagnostic is available as a status tooltip with a bounded internal log. Programming status refers to the last queued command, not confirmed hardware completion.

Multi-taxel mode uses the electrical cards as checkable selection controls. Select all, clear, invert, add filtered, selected-only, range entry (Replace/Add/Remove) and a collapsible numerical grid share one set of model indices. Numeric selection and Shift-click ranges map the standard taxel1..taxel66 names to their actual configuration indices; nonstandard names can still be selected by cards. The inspector shows compressed selected ranges, mixed target/ideal values, and individual Apply controls. Bit inspection is available for single selection only. Selection persists across filters, edits and block changes; loading a new configuration clears it. The numeric grid is a numbering aid, not a physical chip layout.
