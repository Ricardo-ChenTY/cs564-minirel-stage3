#!/usr/bin/env python3
"""Build in isolated temporary directories and retain reproducible evidence."""
import pathlib
import argparse
import hashlib
import json
import os
import platform
import shutil
import subprocess
import tempfile
from datetime import datetime, timezone

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--sanitize", action="store_true", help="Run AddressSanitizer and UndefinedBehaviorSanitizer checks")
args = parser.parse_args()
root = pathlib.Path(__file__).resolve().parent
results = root / "results"
if args.sanitize:
    results = results / "sanitized"
results.mkdir(parents=True, exist_ok=True)
environment = os.environ.copy()
base_flags = "-g -Wall"
if args.sanitize:
    base_flags += " -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all"
    environment["ASAN_OPTIONS"] = "detect_leaks=0:halt_on_error=1"
    environment["UBSAN_OPTIONS"] = "halt_on_error=1:print_stacktrace=1"
sources = ["buf.C", "buf.h", "db.C", "db.h", "bufHash.C", "page.C", "page.h",
           "error.C", "error.h", "testbuf.C", "test_part_c.C", "makefile"]
metadata = {
    "timestamp_utc": datetime.now(timezone.utc).isoformat(),
    "platform": platform.platform(),
    "macos": platform.mac_ver()[0],
    "compiler": subprocess.check_output(["g++", "--version"], text=True).splitlines()[0],
    "sanitizers": args.sanitize,
    "db_only_fwrapv": args.sanitize,
    "leak_detection": False,
    "base_flags": base_flags,
    "runner_sha256": hashlib.sha256(pathlib.Path(__file__).read_bytes()).hexdigest(),
    "source_sha256": {name: hashlib.sha256((root / name).read_bytes()).hexdigest()
                      for name in sources},
    "passed": False,
}
(results / "validation.json").write_text(json.dumps(metadata, indent=2) + "\n")
rows = ["policy,workload,frames,accesses,reads,eviction_writes,total_writes"]
for policy, flags in [("standard", base_flags), ("enhanced", base_flags + " -DENHANCED_CLOCK")]:
    with tempfile.TemporaryDirectory(prefix="minirel-c-") as temporary:
        folder = pathlib.Path(temporary)
        # Copy source files only: stale objects must not select the wrong policy.
        for name in sources:
            shutil.copy2(root / name, folder / name)
        def run(args, label, expected=0):
            result = subprocess.run(args, cwd=folder, text=True, capture_output=True,
                                    timeout=120, env=environment)
            (results / (policy + "_" + label + ".log")).write_text(result.stdout + result.stderr)
            if result.returncode != expected:
                raise RuntimeError(label + " failed; inspect results")
            return result
        run(["make", "clean"], "clean")
        if args.sanitize:
            # The unchanged filename hash relies on signed wraparound.
            # Only db.C receives -fwrapv; all units retain sanitizer checks.
            run(["g++", *flags.split(), "-fwrapv", "-c", "db.C", "-o", "db.o"], "build_db")
        make_args = ["make", "CXXFLAGS=" + flags]
        if args.sanitize:
            make_args.append("LDFLAGS=-fsanitize=address,undefined")
        run(make_args, "build")
        official = run(["./testbuf"], "official", 1)
        if not official.stdout.rstrip().endswith("Passed all tests.") or \
                "TEST DID NOT PASS" in official.stdout + official.stderr:
            raise RuntimeError("Official tests did not pass; inspect results")
        run(["g++", *flags.split(), "test_part_c.C", "db.o", "buf.o",
             "bufHash.o", "page.o", "error.o", "-o", "test_part_c"], "build_extra")
        extra = run(["./test_part_c"], "extra")
        if "PART C PASSED" not in extra.stderr or \
                "Clock-hand start checks passed: 3" not in extra.stderr or \
                "Disposal scenarios passed: 7" not in extra.stderr or \
                "Policy states passed: 1536" not in extra.stderr:
            raise RuntimeError("Supplemental tests did not pass; inspect results")
        policy_rows = extra.stdout.strip().splitlines()
        if len(policy_rows) != 12:
            raise RuntimeError("Expected 12 workload rows per policy")
        rows.extend(policy_rows)
(results / "workloads.csv").write_text("\n".join(rows) + "\n")
metadata["passed"] = True
metadata["workload_runs"] = 24
metadata["policy_states_per_policy"] = 1536
metadata["hand_start_checks_per_policy"] = 3
metadata["disposal_scenarios_per_policy"] = 7
(results / "validation.json").write_text(json.dumps(metadata, indent=2) + "\n")
print("Both policies passed official tests, 3 hand-start checks, 7 disposal scenarios and 1536 policy states each, and 24 workload runs.")
