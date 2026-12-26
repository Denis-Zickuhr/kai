# Run history

Menu **File → Run History** (it opens as the **History** [panel](layout.md), in the Output's cell by default, as a tab — move it wherever you like). Lists the latest runs (Shell and HTTP)
with:

- **Timestamp** and **duration**
- **Status** (✓ success / ✗ failure)
- **Type** (shell/http) and command name
- **Saved output** (stdout/stderr, truncated)

## Timing

With two or more successful runs of a command, the detail shows their **median**, how the selected run compares and a chart
of the latest ones. Failed runs are left out. Up to 500 measurements per command are kept, even after the output of an old
run is gone.

## Own history

The general history keeps 200 runs across all commands. Turn on **Own history** in a command's advanced options
(`history_limit: 50`, up to 200) to keep its runs, with output, apart from the rest.

## Actions

- Select a run → see the full output.
- **Re-run** → fires the command again.
- **Clear** → wipes the history.

## Persistence

`~/.config/kai/runs.json` — the runs and their output (most recent first; each output is capped).
`~/.config/kai/run-stats.json` — date, duration and result of each run, for the timing.
