# Chip configuration

Edit the four JSON files in this directory, then run `python file_generator.py` from the repository.

- `global.json`: supplies, clock/data timing, master currents, capacitor weights and shared enable flags. The flags change bit values, not chain length.
- `biases.json`: 65 entries, including the drive/buffer bias first. Keep the original order. Each bias uses 3 master-current selection bits, 8 fraction bits and 1 NMOS/PMOS bit.
- `voltages.json`: six entries in physical data-input-to-output order; the generator reverses them when transmitting. Names are positional placeholders until confirmed against the schematic.
- `taxels.json`: 66 entries in the original taxel order; the generator reverses them when transmitting.

Use JSON booleans (`true` and `false`) and numeric voltage/gain values. Current and timing values retain their SI-suffix strings. Array order is significant. Do not sort the records alphabetically. The full chain is 3371 bits.

To use another configuration directory, call `FileGenerator.load_config(path)` before populating biases and taxels and generating the data stream.



## Spectre initial conditions

The same `FileGenerator` generates the raw programming sequence, optional
serial data/clock waveforms and a full-chip IC file. Populate `ic_paths.sa_direct_pad` with the full hierarchical
bit-cell instance path (without `.ff_in.SQIB`) and each `ic_paths.voltages`
entry with the full voltage-generator instance path. Null paths intentionally
prevent full-chip IC export until they are confirmed in the netlist.

`path_prefix` is the complete core instance path, e.g. `chip.core`. The other
cell paths follow the existing organization repository's IC mappings:
`<prefix>.core_iit` for taxels, PAER and output buffers, and
`<prefix>.bias_generator` for current biases. Verify these paths and bit
ordering against the current Spectre netlist before using the IC file.

Run `python file_generator.py` to write `test_sequence_bits.txt`, a single
line of 3371 binary characters in transmission order (leftmost bit first).
Add `--waveforms` for timed data and clock files or `--ic` for the Spectre IC
file. Use `--config` and `--output` to select another configuration directory
and output base name. Programmatic users can call `generate_bit_sequence()`
to return the raw string without writing any file.

The IC file initializes `ff_in.SQIB` with the complement of the logical
programming bit. Set the enable and latch controls appropriately in the
simulation testbench; the IC file does not drive those controls.

## Programming chain explorer

Install the optional GUI dependencies and run from the repository root:

```bash
python -m pip install -r requirements-gui.txt
python gui.py
```

This starts the local interactive editor at http://127.0.0.1:8765 and opens
the default browser. Use `--config` to load another configuration directory,
`--port` to select another local port, and `--no-open` to suppress the browser.
Stop the server with Ctrl+C.

Click a block, then an instance. Edit voltage, buffer state, current,
transistor type, taxel gains or enable/polarity controls. Numeric and text
edits are applied on field commit (Enter or focus change); toggles apply
immediately. PAER has five independent switches, bit_0 through bit_4,
corresponding to global indices 2532 through 2536. The ordered boolean
array `paer_bits` in global.json defaults to all true. Older configurations
using `paer_enabled` still load; the first PAER edit migrates the flag to
the array. SA pad retains its existing shared flag. The bundled C++ encoder and Qt editor also accept `output_buffer_bits`, an ordered array of 23 booleans (`buf_1` through `buf_23`, global indices 0 through 22). Older configurations using `output_buffers_enabled` remain supported. Individual edits in the Qt editor migrate the shared flag to this array. The external Python generator may require a corresponding update to read mixed buffer configurations.
The Python encoder recalculates the
chain, and orange outlines mark differences from the initially loaded bits.
The inspector also displays ideal electrical values inferred from the encoded
bits, not measured hardware values.

For bulk taxel edits enable the multiple-taxel option, choose the target
taxels (or Select all), then choose a value and click Apply on that parameter.
Controls display Mixed values when selected targets disagree. Each operation is atomic and
can be undone/redone. Reset restores the loaded configuration and can itself
be undone. The original configuration files are never overwritten.

Save configuration ZIP exports the four JSON files. Extract them into a
new directory and use it with `--config` to reproduce the working state.
Export all bits downloads the current 3371-bit string. Save/export does not
change the original comparison baseline.

The offline read-only report remains available:

```bash
python gui.py --offline --output chain_inspector.html
```

The HTML report is self-contained and can be shared without a server.
It contains chip configuration data and IC hierarchy. Hardware bit order
and ideal electrical models still require netlist/simulation verification.

Run the regression tests:

```bash
python -m unittest test_file_generator test_chain_inspector test_gui test_editor
```
