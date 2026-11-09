# CS 564 — Minirel Stage 3

Private team repository for the dual-policy buffer manager assignment.

Group: **G2**

| Team member | NetID | Email |
| --- | --- | --- |
| Tianyi Chen | tchen532 | tchen532@wisc.edu |
| Hua Zhou | hzhou397 | hzhou397@wisc.edu |
| Tianrui Shang | Pending | Pending |

The group information and contribution statement are in [G2.txt](G2.txt), a plain-text file. Tianrui Shang's NetID and email remain to be supplied.

## Status and responsibilities

| Part | Scope | Status |
| --- | --- | --- |
| A — Ricardo-ChenTY - Tianyi Chen | `readPage`, `unPinPage`, `allocPage`, `flushFile`, destructor | Implemented and reviewed with the completed allocator |
| B — Damaolucky - Hua Zhou | Standard Clock and Enhanced Second-Chance in `allocBuf`; compile-time policy selection | Implemented and locally validated |
| C — Tianrui Shang | Final integration review, reproducible tests, comparison workloads and evaluation report | Tests and report included; department validation pending |

Parts A and B are integrated in `buf.C`. Part C adds `test_part_c.C`, `run_part_c.py`, [REPORT.md](REPORT.md) and reproducible evidence under `results/`. The supplied headers, supporting I/O/hash/page implementations, makefile and `testbuf.C` remain unchanged.

[PART_A.md](PART_A.md) records the earlier Part A handoff. Its references to an empty `allocBuf()` describe the state before this Part B implementation.

## Part B implementation

`allocBuf(int& frame)` returns a reusable frame to `readPage()` or `allocPage()`. It removes the previous page's ownership; the Part A caller installs the new page and its hash entry.

### Standard Clock (default)

- Advance the clock hand and inspect frames in circular order.
- Reuse an invalid frame immediately.
- Clear a set reference bit and give that page a second chance.
- Select a valid frame only when its reference bit is clear and its pin count is zero.
- Return `BUFFEREXCEEDED` if no frame is eligible after two complete sweeps.

### Enhanced Second-Chance (`-DENHANCED_CLOCK`)

1. **Pass 1:** search for an invalid frame or an unpinned `(refbit, dirty) = (0, 0)` page. Do not change reference bits.
2. **Pass 2:** search for an unpinned page that is already `(0, 1)`. Check eligibility before clearing the reference bit on a skipped frame, so a `(1, 1)` page receives its second chance.
3. **Fallback:** repeat the two passes after reference bits have been cleared. At most four complete sweeps are required when an eligible frame exists.

Both policies use the starter's clock-hand convention: the hand records the last examined/selected frame and advances before a new search. The first search in a newly constructed pool starts at frame 0. Full Enhanced Clock passes return to the same starting position.

### Shared eviction and error handling

- Pinned pages are never selected as victims.
- Dirty victims are written to disk before their old hash entries are removed.
- A failed write preserves the dirty page, descriptor and hash mapping for retry.
- Successful eviction writes increment `diskwrites` exactly once; Part A owns `accesses` and `diskreads`.
- After successful hash removal, the descriptor is cleared and `refbit` is explicitly reset because the supplied `Clear()` does not reset it.
- The output frame number is assigned only on success. Write and hash errors are returned to the caller.
- A zero-sized pool returns `BUFFEREXCEEDED` before advancing the clock.

## Build and run the supplied tests

Run these commands from the repository root.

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

The supplied `testbuf` returns exit code **1 even on success**. Check for the final `Passed all tests.` message and the absence of `TEST DID NOT PASS`. Run `make clean` when switching policies because the supplied makefile does not track compiler-flag changes.

## Earlier Part B validation

The following checks passed for both policy configurations on macOS 14.4 with Apple Clang 15.0.0 (`g++` resolves to Apple Clang on this machine):

| Check | Coverage |
| --- | --- |
| Supplied makefile and `testbuf.C` | Both policies build and complete the original tests |
| Additional regression suite | 22 groups per policy covering Part A behavior, policy choices, reference-bit handling, pin protection, wraparound, allocation/reuse, write failures and hash-removal failures |
| Exhaustive small-pool checks | 28,602 states per policy across pool sizes 1–4, every hand position, invalid frames and all ref/dirty/pin combinations |
| Workload checks | 21 runs per policy; 504,000 validated page accesses in total, with final disk contents checked against a version oracle |
| Sanitizer rerun | The original tests, regressions and workloads pass with AddressSanitizer and UndefinedBehaviorSanitizer |

The earlier Part B test harness and walkthrough are not included in this repository, so the checks in this section are historical author-reported results. Part C provides a separate checked-in test suite and experiment data; [REPORT.md](REPORT.md) describes only that reproducible evidence.

Sanitizer builds used `-fwrapv` only for the unchanged `db.C`, whose filename hash overflows signed integers. Other units, including `buf.C`, retained full sanitizer checks. Leak detection was disabled. These results do not cover the department's Linux/GNU g++ environment or hidden autograder tests.

## Reproduce the integrated evaluation

```sh
python3 run_part_c.py
```

The runner builds both policies in isolated temporary directories and runs the supplied tests, public API checks, 1,536 policy states per policy, and 24 comparison workloads. It refreshes the logs and CSV under `results/`. See [REPORT.md](REPORT.md) for measured results and limitations.

## Submission packaging

The submission archive contains only these three files under `G2/`: `buf.C`, `G2.txt` and `REPORT.md`. From the repository root, this command creates `G2.zip` in the parent directory:

```sh
python3 - <<'PY'
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
with ZipFile(Path('..') / 'G2.zip', 'w', ZIP_DEFLATED) as archive:
    for name in ('buf.C', 'G2.txt', 'REPORT.md'):
        archive.write(name, 'G2/' + name)
PY
```

Before uploading to Canvas, fill in Tianrui Shang's NetID/email in all three files, validate both policies on the department platform, and confirm TA repository access. Regenerate the ZIP after any changes.

The inherited `disposePage()` helper does not reject pinned pages and clears cached state before disk disposal is known to have succeeded. It remains unchanged from the starter and is outside the five assigned Part A methods and the Part B allocator. Part C documents this limitation; its tests do not cover that helper's failure cases.

Other inherited API limitations remain: disk-first allocation cannot always roll back the first user page, and `File::close()` ignores flush errors. Callers should unpin pages and explicitly check `flushFile()` before closing the last file reference.
