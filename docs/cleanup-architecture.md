# Cleanup branch: host software organization

This branch is based on feature/experiment-framework at ff0f30e.
The first cleanup stage is deliberately structural: no changes to the FPGA
protocol, firmware, programming encoding, acquisition, recorder formats or
experiment state machine.

## Build from the repository root

CMake 3.21+, C++17, Qt 6.5+ and Boost 1.83+ are required for host applications.
The Qt-free test preset needs only the compiler and CMake.

| Preset | Targets | Output |
| --- | --- | --- |
| gui | Native Qt GUI and libraries | build/gui/bin/Mercury_XU5_GUI |
| cli | Headless CLI and libraries | build/cli/bin/spikeulike_cli |
| development | GUI, CLI, regression tests and benchmarks | build/development |
| core-tests | Qt-free protocol, capture and other core tests | build/core-tests |

```sh
cmake --preset development
cmake --build --preset development --parallel
ctest --preset development
```

On macOS, if CMake cannot locate Homebrew dependencies, use:

```sh
cmake --preset development \
  "-DCMAKE_PREFIX_PATH=$(brew --prefix qt@6);$(brew --prefix boost)" \
  "-DCMAKE_OSX_SYSROOT=$(xcrun --sdk macosx --show-sdk-path)"
```

For offline CLI recipe validation:

```sh
cmake --preset cli
cmake --build --preset cli --parallel
./build/cli/bin/spikeulike_cli experiment validate /path/to/experiment.json
```

The paths above assume a single-configuration generator. Visual Studio and
other multi-configuration generators add a Release subdirectory.

The existing macOS Finder launchers and Linux shell scripts configure/build
only the GUI and CLI, not the tests or benchmarks. Both macOS launch entry
points use the existing GUI/cpp_qt6_realtime_v1/build-native directory.
The macOS builder supplies the active SDK path on each configuration; it does
not delete any existing build or source files. A separate development preset
is recommended for test builds. The historical Windows configure entry
remains supported; its script explicitly builds/runs regression tests.

The root build and historical GUI-directory build share cmake/SpikeUlikeBuild.cmake.
Individual target definitions live with their libraries/application; test and
benchmark definitions live in GUI/cpp_qt6_realtime_v1/tests/CMakeLists.txt.
BUILD_TESTING and XU5_BUILD_BENCHMARKS can be set independently.

## Native GUI source layout

All files below are in GUI/cpp_qt6_realtime_v1/src.

- main.cpp: application entry point.
- main_window.hpp/.cpp: window state, navigation, connection, shared UI refresh.
- gui_common.hpp: shared UI helpers and common includes.
- adc_page.hpp/.cpp and adc_tab.cpp: ADC views, controls and signal dashboard.
- dac_tab.cpp: DAC editor, manual scheduler and display.
- hpu_tab.cpp: HPU registers and events; hpu_event_monitor.hpp is unchanged.
- recording_tab.cpp and recording_monitor.hpp: manual recording and live preview.
- signal_replay_page.hpp: recorded signal inspection and rendering.
- experiment_tab.cpp: setup, recipe import/export and progress dialog.
- trace_widget.hpp: shared ADC/DAC waveform drawing.
- chip_editor.cpp: native programming chain editor, unchanged by this refactor.

The initial source split retains the same MercuryGui class and widget
ownership. This avoids moving hardware lifecycle state during a structural
refactor. Shared DAC command verification and manual batch lifecycle now live in
SpikeUlike_API/dac_controller.hpp, used by the GUI and experiment controller.
ADC acquisition requests and unified recording pair ownership now live in
SpikeUlike_API/adc_acquisition_manager.hpp. GUI and CLI use the same manager.
Register request timing now lives in SpikeUlike_API/register_poll_scheduler.hpp.
Legacy recording
formats, the optional web editor, Python tools and historical firmware sources
remain available; they have not been removed.

## Validation before hardware use

Build and run the development tests, then verify the native GUI starts and
each tab works offline. On hardware, compare ADC/PAER capture, DAC arm/start/stop,
programming verification, experiment cancellation, recording finalization and
reconnect behavior with the base branch. Do not treat successful compilation
as proof of hardware equivalence.

## ADC acquisition ownership

`AdcAcquisitionManager` tracks four requested-channel masks and the last
queued physical pair masks (not hardware-confirmed states). It calls
`SpikeUlike::requiredAdcPairs` to combine manual requests with active group,
individual-channel and unified recording dependencies. The GUI retains only
presentation state, such as visible cards and sample reception indicators.

GUI and CLI unified recordings use the same start/release workflow. A recorder
is opened before requesting its acquisition pairs; finalization releases only
pairs no longer required. Explicit Stop all still queues four zero masks and
finalizes the affected recorders. Heartbeat loss invalidates acquisition state;
recovery never automatically restores old masks. The manager is application-thread
only and is refreshed at the existing GUI recording refresh or CLI completion
boundary. Low-level ADC commands and recording APIs remain available for
diagnostics and tests; callers using managed acquisition should not bypass
the manager for mask changes. No change to wire encoding, telemetry processing
or recording format.

## Hardware register polling

The application-thread register scheduler in SpikeUlike tracks only the last
successful enqueue time per 8-bit register address. Periodic callers share
that history, so a recent fast verification request can satisfy the cadence
of a slower dashboard. There is no background polling service or new timer.
The existing HPU Auto status timer and PAER/monitor tick remain in place.

- Routine DAC activity: 200 ms; experiment verification: 50 ms.
- Programmer count/status: 500 ms when visible, 100 ms while verifying.
- Capability ID: 5 s for routine consumers; 500 ms when programming needs identification.
- General HPU polling: existing user-selected interval.

Explicit reads always enqueue a command and update the timing history.
Programmer count/status are issued in order as a pair, including forced baseline
and first post-programming reads. DAC transition boundaries force the next
activity request. All existing response freshness checks, deadlines and
verification states remain separate from request scheduling. Request enqueue
does not establish fresh telemetry, and host receipt time is not proof of
when the FPGA sampled a register. The scheduler is cleared on connection reset
or heartbeat loss. Periodic monitor requests pause during PAER configuration.
Manual reads, PAER configuration transactions and the transport heartbeat
retain their explicit behavior. No firmware or protocol changes.

The deterministic register_poll_scheduler test requires no Qt. Existing
hardware API and DAC loopback tests also cover the integration and verification
paths.

## Signal recording consolidation

All host signal recordings now share RecordingManager and UnifiedRecorder.
Stable compatibility slots preserve the existing primary session, four ADC
group sessions, 48 individual-channel sessions and all-address AER session.
Recorders are allocated on first use; only active writers have disk threads.
Telemetry is dispatched to active sessions for its source; overlapping ADC
sessions are further filtered by the channels present in the frame. The
routing lock is not held while files are opened, closed or writer threads join.

The existing API wrappers remain available and use a shared metadata and
integrity lifecycle. Individual/group/AER stop stays synchronous for existing
callers; primary session finalization stays asynchronous. The independent
recorders permit open legacy transport sessions, while the primary session
continues to require verified UDP. All signal sessions close on connection
loss/replacement and are marked incomplete, rather than automatically
resuming across a connection change. ADC calibration/timestamp controls are
locked during active signal recording; the GUI supplies ADC full scale for
its independent recordings (API callers can supply it or leave it unknown).

Record enabled now creates one multi-ADC primary recording and JSON sidecar,
rather than several group files. It requires the primary slot to be idle;
individual recording controls remain independent. Existing experiment GUI
preconditions are unchanged. Raw packet recording is separate. Phase 2 integration subsequently introduced XU5SIG2 with 64-bit timestamps;
replay still accepts XU5SIG1. No additional polling timer or
general-purpose background worker was introduced. The recording_manager
core test verifies overlapping sessions, exact binary output, release,
independent stop and integrity failures.
