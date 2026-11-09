# Stage 3 Buffer Manager Evaluation

Group: G2

| Team member | NetID | Email |
| --- | --- | --- |
| Tianyi Chen | tchen532 | tchen532@wisc.edu |
| Hua Zhou | hzhou397 | hzhou397@wisc.edu |
| Tianrui Shang | Pending | Pending |

Tianrui Shang's NetID and email must be filled in before submission.

## Reproduction and environment

Run `python3 run_part_c.py` from this directory. Python 3, make and g++ are required. The runner copies sources into separate temporary directories for each policy, applies a 120-second timeout per command, and saves build/test logs and workloads.csv under results/. The standard build uses -g -Wall; the enhanced build adds -DENHANCED_CLOCK. The original testbuf returns 1 on success, so the runner checks both that status and its success marker and rejects its failure marker.

Measured locally on macOS 26.5.1, Apple Clang 21.0.0 (g++ command). Department Unix/GNU g++ validation remains outstanding. These results were generated from the supplied integrated buf.C. Production source and header files were not changed for this evaluation.

## Correctness

Both configurations passed the supplied testbuf. Additional public API checks verify repeated pinning, cached pointer identity, rejection of flushing pinned pages, BUFFEREXCEEDED when every frame is pinned, recovery after unpinning, PAGENOTPINNED on duplicate unpin, removal of evicted mappings, and preservation of dirty data across an unpin with dirty=false.

For each policy, 1,536 controlled states cover all three clock-hand positions and every combination of reference, dirty and pin bits across three valid frames (3 × 8³). A test-side model follows the assignment's scan rules. Checks compare status, exact victim, write count, old mapping removal and remaining reference bits after successful allocation. This covers clean-versus-dirty priority, first-pass reference preservation, second-pass clearing, pinned-frame exclusion and circular wraparound. The model interprets the stored hand as the last examined frame, so scanning advances before examining the next frame, consistent with the integrated implementation and starter initialization.

The state test exposes private members only in the test translation unit using a preprocessor macro; buf.h itself is unchanged. It is a white-box diagnostic technique. The separate public API and workload tests exercise normal entry points. Tests do not prove correctness over all pool sizes or reproduce injected I/O failures. The three-frame state model follows the same specification as the implementation and is not an independent formal proof.

## Workloads and measurement

Each policy runs four deterministic workloads at buffer capacities 4, 8 and 16, for 12,000 requests per run, totaling 288,000 verified requests over 24 runs. The file contains 64 pages. Setup creates zero-valued pages and flushes the pool before clearing statistics. Every read is checked against a separate integer-version array. Writes increment that page's version. A final flush is followed by direct File reads verifying every persisted value.

- sequential cycles over all 64 pages, read-only.
- hot cycles over four pages, writing on every third request.
- scan_pollution mixes four hot pages with one sequential scan request in every five requests; every third request writes.
- mixed chooses pages using a fixed unsigned 32-bit linear congruential generator seeded with 564, taking the upper bits modulo 64; every third request writes.

The scan and pollution sequences deliberately pressure the cache and provoke eviction. They are deterministic adversarial access patterns, not injected operating-system failures.

Reads count successful buffer-manager disk reads during requests. Because setup allocations are excluded, reads also equal cache misses in these successful runs. Eviction writes exclude the final flush. Total writes include final flush so that retaining dirty pages until the end cannot conceal deferred writes. Direct verification reads are excluded. These are logical buffer-manager I/O counts, not physical storage measurements, and no runtime speed claim is made.

## Measured results

All rows have 12,000 accesses. S = Standard Clock; E = Enhanced Second-Chance.

| Workload | Frames | S reads | E reads | S total writes | E total writes |
|---|---:|---:|---:|---:|---:|
| sequential | 4 | 12000 | 12000 | 0 | 0 |
| hot | 4 | 4 | 4 | 4 | 4 |
| scan_pollution | 4 | 6896 | 6495 | 3860 | 3485 |
| mixed | 4 | 11234 | 11240 | 3946 | 3927 |
| sequential | 8 | 12000 | 12000 | 0 | 0 |
| hot | 8 | 4 | 4 | 4 | 4 |
| scan_pollution | 8 | 2253 | 2252 | 754 | 753 |
| mixed | 8 | 10524 | 10493 | 3870 | 3797 |
| sequential | 16 | 12000 | 12000 | 0 | 0 |
| hot | 16 | 4 | 4 | 4 | 4 |
| scan_pollution | 16 | 2253 | 2252 | 754 | 753 |
| mixed | 16 | 9002 | 9001 | 3646 | 3497 |

## Interpretation

Sequential scans exceed every tested capacity, so both policies miss on every request. Four-page hot sets fit in every tested pool and incur four initial reads and four final writes.

With four frames, scan pollution causes substantial churn. Enhanced Clock reduces reads from 6,896 to 6,495 (about 5.8%) and total writes from 3,860 to 3,485 (about 9.7%). With eight or sixteen frames the differences are much smaller.

For the mixed workload at sixteen frames, enhanced total writes fall from 3,646 to 3,497 (about 4.1%), while reads differ by one. At four frames, enhanced reads increase from 11,234 to 11,240 even though writes decline. Dirty-page preference therefore does not guarantee a higher hit rate. The observed benefits depend on locality, pool size and write distribution.

## Limits and submission checks

No sanitizer run, department-machine run, I/O fault injection, exhaustive invalid-descriptor testing or concurrency testing is claimed. The inherited disposePage helper clears cached state before confirming disk disposal and does not reject pinned pages. That helper was not modified or covered by the new tests; the normal flush/eviction paths were tested. The supplied I/O layer also constrains rollback of a failed first-page allocation.

Team names and known NetIDs/emails are listed above and in the buf.C header. G2.txt contains the repository URL, team details and contributions. Before submission, fill in Tianrui Shang's NetID/email, verify both TA invitations, and validate on the department platform. Tests, logs and CSV belong in the collaboration repository; the final Canvas ZIP contains only G2/buf.C, G2/G2.txt and G2/REPORT.md. Regenerate the ZIP after filling in the missing information.
