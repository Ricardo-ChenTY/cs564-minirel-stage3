# CS 564 — Minirel Stage 3

Group **G2**. Team details and contributions are listed in [G2.txt](G2.txt).

`buf.C` implements the buffer manager, with Standard Clock as the default and Enhanced Second-Chance selected by `-DENHANCED_CLOCK`. Enhanced Clock starts at the current hand. Page disposal rejects pinned pages and preserves cached data when disk disposal fails.

## Build and test

```sh
# Standard Clock
make clean
make
./testbuf

# Enhanced Second-Chance
make clean
make CXXFLAGS="-g -Wall -DENHANCED_CLOCK"
./testbuf
```

The supplied `testbuf` returns exit code 1 on success. Check for its final `Passed all tests.` message.

## Reproduce the evaluation

```sh
python3 run_part_c.py
python3 run_part_c.py --sanitize
```

The runner checks both policies and regenerates the experiments. Logs, CSV data and source hashes are saved in `results/`; sanitizer results go in `results/sanitized/`. See [REPORT.md](REPORT.md) for the setup, results and analysis.

## Canvas submission

Package these three files inside a `G2` directory as `G2.zip`:

```text
G2/buf.C
G2/G2.txt
G2/REPORT.md
```
