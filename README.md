# CS 564 — Minirel Stage 3

Private team repository for the dual-policy buffer manager assignment.

## Current status and responsibilities

| Part | Scope | Status |
| --- | --- | --- |
| A — Ricardo-ChenTY | `readPage`, `unPinPage`, `allocPage`, `flushFile`, destructor | Implemented; see [PART_A.md](PART_A.md) |
| B | Standard Clock and Enhanced Second-Chance in `allocBuf`; compile-time policy selection | Pending |
| C | Integration, final testing/debugging, policy comparison experiments, report and submission packaging | Pending |

The current `allocBuf()` is still the empty course starter. The project is not yet ready to run the full test driver or submit.

## Build after merging Part B

Standard Clock:

```sh
make clean
make
./testbuf
```

Enhanced Second-Chance:

```sh
make clean
make CXXFLAGS="-g -Wall -DENHANCED_CLOCK"
./testbuf
```

Both policies must remain in one `buf.C`. Keep `buf.h` and the supplied I/O/hash/page implementations unchanged. Part C must add tests beyond the supplied `testbuf` and document measured results in `REPORT.md`.

The initial commit imports the provided course starter. The following commit contains Part A and its handoff documentation.
