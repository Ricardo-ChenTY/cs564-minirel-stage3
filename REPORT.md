# Stage 3 Buffer Manager Evaluation

Group: G2

| Team member | NetID | Email |
| --- | --- | --- |
| Tianyi Chen | tchen532 | tchen532@wisc.edu |
| Hua Zhou | hzhou397 | hzhou397@wisc.edu |
| Tianrui Shang | tshang7 | tshang7@wisc.edu |

## Setup

We compared Standard Clock and Enhanced Second-Chance using the same buffer manager and access sequences. Standard Clock is the default build; compiling with `-DENHANCED_CLOCK` selects Enhanced Clock. The experiments ran on macOS 14.4 with Apple Clang 15.0.0.

Run the following commands from the repository root, which contains the test sources and the supplied course files:

```sh
python3 run_part_c.py
python3 run_part_c.py --sanitize
```

The runner builds each policy separately and saves the logs and measurements in `results/`. Sanitizer results are saved in `results/sanitized/`.

## Correctness tests

Both policies passed the supplied `testbuf` program. Additional API tests checked repeated pinning, buffer exhaustion, recovery after unpinning, dirty-page persistence, and removal of evicted pages from the hash table.

For each policy, we tested 1,536 controlled states: all three starting hand positions and all reference, dirty, and pin-bit combinations in a three-frame pool. We checked the selected frame, write count, old hash entry, and reference bits left on the other frames. These cases cover clean-page priority, second chances, pinned pages, and circular wraparound.

Three separate starting-position tests used a pool in which every frame was eligible. Enhanced Clock selected the current hand, following Pass 1 of the assignment. Standard Clock selected the next frame. The tests inspect frame metadata without changing the supplied headers.

Seven disposal scenarios checked invalid inputs, pinned pages, rejection of the first user page, an injected I/O error, resident and nonresident page disposal, and an inconsistent descriptor. Failed disposal preserved dirty data and its mapping. Successful disposal removed the mapping and allowed the page to be reused. We also verified that a zeroed reused page remained zero after `unPinPage(..., false)`, flushing, and reading it from disk.

All checks passed in both normal and AddressSanitizer/UndefinedBehaviorSanitizer runs. Leak detection was disabled. Only the unchanged `db.C` was compiled with `-fwrapv` because its filename hash relies on signed integer wraparound.

## Workloads and measurements

Each run used a 64-page file and 12,000 requests. We tested buffer capacities of 4, 8, and 16 frames, giving 24 runs and 288,000 checked requests across both policies.

| Workload | Access pattern |
|---|---|
| sequential | Repeatedly scan all 64 pages without writing. |
| hot | Repeatedly access four pages. |
| scan_pollution | Access four hot pages, with every fifth request drawn from a sequential scan of all 64 pages. |
| mixed | Use a deterministic pseudo-random sequence over all 64 pages, seeded with 564. |

For each workload except sequential, every third request modified the page. The sequential and scan_pollution patterns pressure the cache by repeatedly accessing more pages than it can hold.

We initialized the pages and flushed the pool before clearing the counters. During the measured requests, disk reads therefore equal cache misses. Total writes include the final flush, so dirty pages retained until the end are still counted. Each read was checked against a separate array of expected page versions, and all disk contents were checked again after the final flush.

## Results

Every row represents 12,000 requests per policy. S denotes Standard Clock; E denotes Enhanced Second-Chance.

| Workload | Frames | S reads | E reads | S total writes | E total writes |
|---|---:|---:|---:|---:|---:|
| sequential | 4 | 12000 | 12000 | 0 | 0 |
| hot | 4 | 4 | 4 | 4 | 4 |
| scan_pollution | 4 | 6896 | 7395 | 3860 | 3529 |
| mixed | 4 | 11234 | 11240 | 3946 | 3917 |
| sequential | 8 | 12000 | 12000 | 0 | 0 |
| hot | 8 | 4 | 4 | 4 | 4 |
| scan_pollution | 8 | 2253 | 2252 | 754 | 753 |
| mixed | 8 | 10524 | 10497 | 3870 | 3774 |
| sequential | 16 | 12000 | 12000 | 0 | 0 |
| hot | 16 | 4 | 4 | 4 | 4 |
| scan_pollution | 16 | 2253 | 2252 | 754 | 753 |
| mixed | 16 | 9002 | 9010 | 3646 | 3401 |

## Discussion

The sequential workload missed on every request because its 64-page working set exceeded every tested capacity. In contrast, the four-page hot workload fit in every pool. Both policies needed only four initial reads and four final writes.

With four frames, scan_pollution exposed a tradeoff. Enhanced Clock performed 499 more reads but 331 fewer writes than Standard Clock. Its total page I/O count increased by 168. Preferring clean victims reduced writes, but did not improve the hit rate in this workload. At eight and sixteen frames, the differences were only one read and one write.

For mixed access with sixteen frames, Enhanced Clock reduced total writes from 3,646 to 3,401, a 6.7% decrease, while reads increased by eight. The same policy can therefore help one metric while hurting another. Across these experiments, Enhanced Clock consistently reduced or matched total writes, but did not consistently reduce reads.

These measurements count buffer-manager page I/O. We did not measure elapsed time or physical device operations, so the results do not establish which policy runs faster. The tests cover deterministic, single-threaded workloads on one local platform; department-machine behavior and crash recovery remain outside this evaluation.
