"""Optional release recovery check using the synthetic writer_cli_test fixture.

Run writer_cli_test first, then supply its writer_cli_hidden_source.pst, the new
converter, full_conversion_process_test, and each archived released converter.
No mailbox or archived executable is bundled with the public tests.
"""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--converter", type=Path, required=True)
    parser.add_argument("--process-test", type=Path, required=True)
    parser.add_argument("--old-converter", type=Path, action="append", required=True)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--evidence", type=Path, required=True)
    args = parser.parse_args()
    args.evidence.mkdir(parents=True, exist_ok=False)
    source_hash = hashlib.sha256(args.source.read_bytes()).hexdigest()

    def run(exe, arguments, name, code):
        result = subprocess.run([str(exe.resolve()), *map(str, arguments)],
                                capture_output=True, timeout=60)
        (args.evidence / (name + ".log")).write_bytes(result.stdout + result.stderr)
        if result.returncode != code:
            raise AssertionError(f"{name}: exit {result.returncode}, expected {code}")
        return result

    baseline = (args.evidence / "fresh.pst").resolve()
    run(args.converter, [args.source.resolve(), baseline], "fresh", 0)
    expected = baseline.read_bytes()
    results = []
    for old in args.old_converter:
        old_hash = hashlib.sha256(old.read_bytes()).hexdigest()
        # Native process termination covers all four auxiliary discard boundaries.
        for point in [-1, 60, 61, 62, 63]:
            name = old_hash[:12] + "-" + str(point)
            output = (args.evidence / (name + ".pst")).resolve()
            failed = run(old, [args.source.resolve(), output], name + "-old", 2)
            assert b"writer.folder.hidden_counts" in failed.stdout + failed.stderr
            work = Path(str(output) + ".work")
            manifest = (work / "manifest.bin").read_bytes()
            # Retain the small failed journal/manifest evidence before regeneration.
            (args.evidence / (name + "-journal-before.bin")).write_bytes(
                (work / "journal.bin").read_bytes())
            (args.evidence / (name + "-manifest-before.bin")).write_bytes(manifest)
            if point >= 0:
                run(args.process_test,
                    ["--run", args.source.resolve(), output, point, "1"], name + "-crash", 77)
            flags = ["--events-json", "--resume"] if point == 63 else ["--resume"]
            resumed = run(args.converter, [*flags, args.source.resolve(), output],
                          name + "-resumed", 0)
            assert output.read_bytes() == expected, "repaired hierarchy must match fresh conversion"
            assert (work / "manifest.bin").read_bytes() == manifest
            report = json.loads(Path(str(output) + ".report.json").read_text())
            assert report["status"] == "complete"
            assert report["recovered_items"] == 2
            assert report["invocation_attempts"] == {"normal": 0, "fai": 0}
            if point == 63:
                events = [json.loads(line) for line in resumed.stdout.splitlines()]
                assert events[-1]["event"] == "result"
                assert events[-1]["status"] == "complete"
                assert events[-1]["report"] == report
            report_bytes = Path(str(output) + ".report.json").read_bytes()
            run(args.converter, ["--resume", args.source.resolve(), output], name + "-again", 0)
            assert Path(str(output) + ".report.json").read_bytes() == report_bytes
            results.append({"predecessor_sha256": old_hash, "discard_crash_point": point,
                            "exit_code": 0, "reextracted_items": 0,
                            "pst_matches_fresh": True, "manifest_unchanged": True})
    assert hashlib.sha256(args.source.read_bytes()).hexdigest() == source_hash
    (args.evidence / "result.json").write_text(json.dumps(results, indent=2) + "\n")
    print(f"PASS: {len(results)} predecessor recovery cases; zero item re-extraction")


if __name__ == "__main__":
    main()
