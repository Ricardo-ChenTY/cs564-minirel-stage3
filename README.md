# CS 564 — Minirel Stage 3

Private team repository for the dual-policy buffer manager assignment.

## Status and responsibilities

| Part | Scope | Status |
| --- | --- | --- |
| A — Ricardo-ChenTY - Tianyi Chen | `readPage`, `unPinPage`, `allocPage`, `flushFile`, destructor | Implemented and reviewed with the completed allocator |
| B — Damaolucky - Hua Zhou | Standard Clock and Enhanced Second-Chance in `allocBuf`; compile-time policy selection | Implemented and locally validated |
| C | Final integration review, empirical evaluation report, team information and submission packaging | Pending |

This Part B contribution updates only `buf.C` and this README. Both replacement policies are implemented in the same `buf.C`. The five Part A methods, `buf.h`, the supporting I/O/hash/page implementations, the supplied makefile and `testbuf.C` are unchanged.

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

## Local validation performed

The following checks passed for both policy configurations on macOS 14.4 with Apple Clang 15.0.0 (`g++` resolves to Apple Clang on this machine):

| Check | Coverage |
| --- | --- |
| Supplied makefile and `testbuf.C` | Both policies build and complete the original tests |
| Additional regression suite | 22 groups per policy covering Part A behavior, policy choices, reference-bit handling, pin protection, wraparound, allocation/reuse, write failures and hash-removal failures |
| Exhaustive small-pool checks | 28,602 states per policy across pool sizes 1–4, every hand position, invalid frames and all ref/dirty/pin combinations |
| Workload checks | 21 runs per policy; 504,000 validated page accesses in total, with final disk contents checked against a version oracle |
| Sanitizer rerun | The original tests, regressions and workloads pass with AddressSanitizer and UndefinedBehaviorSanitizer |

The additional test harness, generated logs, workload CSV files and walkthrough are local development materials and are **not included in this two-file contribution**. The build commands above reproduce the supplied tests; they do not reproduce the additional checks. Part C should obtain those materials or provide its own reproducible tests and experiment data for the final evaluation.

Sanitizer builds used `-fwrapv` only for the unchanged `db.C`, whose filename hash overflows signed integers. Other units, including `buf.C`, retained full sanitizer checks. Leak detection was disabled. These results do not cover the department's Linux/GNU g++ environment or hidden autograder tests.

## Part C handoff

1. Validate the final integrated version under both compiler configurations, including the department's toolchain where available.
2. Review the inherited `disposePage()` helper's edge cases: it does not reject pinned pages and clears cached state before disk disposal is known to have succeeded. It is unchanged from the starter and is outside the five assigned Part A methods and the Part B allocator. If hardened, add regression coverage for these cases.
3. Run reproducible adversarial tests and comparison workloads. Write `REPORT.md` explaining the setup, correctness checks, misses/reads, writes including final flush, policy tradeoffs and limitations.
4. Complete team information and individual contributions consistent with Git history; confirm TA access, prepare the required submission ZIP and upload it to Canvas.

Other inherited API limitations remain: disk-first allocation cannot always roll back the first user page, and `File::close()` ignores flush errors. Callers should unpin pages and explicitly check `flushFile()` before closing the last file reference.
