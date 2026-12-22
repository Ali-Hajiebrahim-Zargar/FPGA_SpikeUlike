# DAC scheduler and waveform workflow

The DAC scheduler matrix is the only output selector. Click any active or inactive cell, a DAC row label, Select all, Select active, or Clear. Selection and field edits do not send hardware commands. The blue outline indicates selection independently of green active, grey inactive, orange unknown/pending, and red unconfirmed scheduler state.

- Load & arm applies the common editor settings to all selected channels, one waveform load at a time. It waits for the matching UDP echo before advancing. An echo confirms receipt, not stored waveform integrity.
- Load & start first loads all selected channels arm-only, then sends one START mask per DAC. Channels within one DAC share its existing masked start mechanism; across chips, separate commands are not simultaneous.
- Start selected uses the individually remembered configurations previously echo-acknowledged in the current connection; it does not apply the current editor draft. Mixed configurations can be started without replacing them.
- Stop / zero selected sends one STOP mask per selected DAC. Stop / zero all sends 0xFF to each of the four DACs, independent of selection or known activity. STOP cancels any remaining queued batch jobs. Already issued commands may have taken effect.
- A fresh scheduler active-mask observation confirms active/inactive state, not the analog output voltage or waveform memory contents. The dashboard reads register 0xC4 at a bounded 5 Hz while the DAC tab is visible or a transition is pending. A missing readback is shown as unconfirmed; retry STOP if needed.
- Reconnection retains locally remembered waveform parameters but invalidates current-connection load acknowledgements. Reload before START. Loading over active/unknown outputs and applying a common waveform to several outputs require confirmation.

Periodic waveforms use amplitude as the voltage excursion above Offset (V),
which defaults to zero. The waveform range is offset to offset + amplitude;
loads are rejected if either is negative or the sum exceeds the configured DAC
full scale (fixed at 1.8 V in the GUI). This also applies to the DDR generator, not imported raw codes.

Advanced settings and diagnostics are collapsed by default. The GUI and experiment controller now share the application-thread DacController in SpikeUlike_API. One instance is used per frontend; the GUI suspends manual batch ticking while the experiment runs. The CLI creates its own instance for its exclusive connection. The Experiment controller still requires exactly one DAC cell selected, uses the current editor draft, and retains its own stimulation deadlines, command timeouts, echo-plus-fresh-readback verification and bounded STOP retries. Experiment loads do not become manual load acknowledgements. Manual grouped STOP retains readback-only confirmation. No new timers, workers, firmware or packet formats are introduced.
