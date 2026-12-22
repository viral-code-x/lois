#!/usr/bin/env python3

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXE = Path(sys.argv[1] if len(sys.argv) > 1 else "build-oop-native/lois")

if not EXE.is_absolute():
    EXE = ROOT / EXE

EXE = EXE.resolve()

if not EXE.is_file():
    print(f"ERROR: LOIS executable not found: {EXE}")
    sys.exit(2)

passed = 0
failed = 0


def run_tests(directory, error_tests=False):
    global passed, failed

    for source in sorted(directory.glob("*.is")):
        sidecar = source.with_suffix(
            ".error" if error_tests else ".expected"
        )

        if not sidecar.is_file():
            print(f"INVALID TEST: missing {sidecar.name}")
            failed += 1
            continue

        expected = sidecar.read_text()

        try:
            result = subprocess.run(
                [str(EXE), str(source)],
                cwd=ROOT,
                capture_output=True,
                text=True,
                timeout=10
            )
        except subprocess.TimeoutExpired:
            print(f"TIMEOUT: {source.name}")
            failed += 1
            continue

        if error_tests:
            combined = result.stdout + result.stderr

            success = (
                result.returncode != 0
                and expected in combined
            )
        else:
            success = (
                result.returncode == 0
                and result.stdout == expected
                and result.stderr == ""
            )

        if success:
            print(f"PASS: {source.name}")
            passed += 1
        else:
            print(f"FAIL: {source.name}")
            failed += 1

            print(f"  Exit code: {result.returncode}")
            print(f"  Expected: {expected!r}")
            print(f"  stdout:   {result.stdout!r}")
            print(f"  stderr:   {result.stderr!r}")


print("========================================")
print("LOIS NATIVE OOP TEST SUITE")
print(f"Executable: {EXE}")
print("========================================")

print("\n--- OOP BEHAVIOR TESTS ---")
run_tests(ROOT / "tests/oop/cases")

print("\n--- OOP RUNTIME ERROR TESTS ---")
run_tests(ROOT / "tests/oop/errors", error_tests=True)

total = passed + failed

print("\n========================================")
print(f"PASSED: {passed}")
print(f"FAILED: {failed}")
print(f"TOTAL:  {total}")
print("========================================")

sys.exit(0 if failed == 0 else 1)
