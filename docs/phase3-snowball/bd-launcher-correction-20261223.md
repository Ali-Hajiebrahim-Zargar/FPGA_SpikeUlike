# Isolated BD launcher correction

Owner console, 2026-12-23: tested commit 9115b6eecbea721758b74f2c16fdfd02c9bd0519.
AH13 preflight passed on the second invocation, but the Tcl rebuild stopped at argc != 2 before creating the project. The launcher placed -log and -journal after -tclargs. Move all Vivado options before -tclargs and pass the project directory and HPU repository as the final two arguments. Add an argc diagnostic without relaxing validation. No RTL, BD connectivity, safety acknowledgement, or physical constraints changed. Rerun required; no BD pass claimed.
