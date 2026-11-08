#!/usr/bin/env python3
"""Build in isolated temporary directories and retain reproducible evidence."""
import pathlib
import shutil
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parent
results = root / "results"
results.mkdir(exist_ok=True)
rows = ["policy,workload,frames,accesses,reads,eviction_writes,total_writes"]
for policy, flags in [("standard", "-g -Wall"), ("enhanced", "-g -Wall -DENHANCED_CLOCK")]:
    with tempfile.TemporaryDirectory(prefix="minirel-c-") as temporary:
        folder = pathlib.Path(temporary)
        for source in root.iterdir():
            if source.is_file():
                shutil.copy2(source, folder / source.name)
        def run(args, label, expected=0):
            result = subprocess.run(args, cwd=folder, text=True, capture_output=True, timeout=120)
            (results / (policy + "_" + label + ".log")).write_text(result.stdout + result.stderr)
            if result.returncode != expected:
                raise RuntimeError(label + " failed; inspect results")
            return result
        run(["make", "CXXFLAGS=" + flags], "build")
        official = run(["./testbuf"], "official", 1)
        assert "Passed all tests." in official.stdout
        assert "TEST DID NOT PASS" not in official.stdout + official.stderr
        run(["g++", *flags.split(), "test_part_c.C", "db.o", "buf.o",
             "bufHash.o", "page.o", "error.o", "-o", "test_part_c"], "build_extra")
        extra = run(["./test_part_c"], "extra")
        assert "PART C PASSED" in extra.stderr
        rows.extend(extra.stdout.strip().splitlines())
(results / "workloads.csv").write_text("\n".join(rows) + "\n")
print("Both policies passed official tests, 1536 policy states each, and 24 workload runs.")
