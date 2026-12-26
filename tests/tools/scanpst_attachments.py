"""Optional Windows integration check on a disposable synthetic PST copy."""
import argparse
import filecmp
import pathlib
import shutil
import subprocess
import tempfile


def check_first_scan(log):
    raw = log.read_bytes()
    # Office builds can write UTF-16LE without a BOM. Only ASCII markers matter.
    encoding = "utf-16le" if b"\x00" in raw[:64] else "latin-1"
    text = raw.decode(encoding)
    scan, end, _ = text.partition("Finished Scanning")
    if not end or "Start Scanning" not in scan or "Attempting to walk all folders" not in scan:
        raise RuntimeError("Incomplete or unsupported SCANPST log. Inspect the log manually.")
    # Office also reports some failures without either punctuation marker.
    findings = [line.strip() for line in scan.splitlines()
                if line.lstrip().lower().startswith(("!!", "??", "failed to "))]
    if findings:
        raise RuntimeError("\n".join(findings))
    print("First SCANPST scan completed without warning markers.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=pathlib.Path, required=True,
                        help="CMake build directory with audit tools")
    parser.add_argument("--config", choices=("Debug", "Release", "RelWithDebInfo", "MinSizeRel"),
                        help="Configuration subdirectory for a multi-configuration build")
    parser.add_argument("--scanpst", type=pathlib.Path, required=True,
                        help="Microsoft SCANPST.EXE with English log output")
    parser.add_argument("--messages", type=int, default=19, choices=range(1, 10001),
                        metavar="COUNT", help="3 for ordinary metadata, 19 for all boundary cases")
    parser.add_argument("--outlook-compatibility", action="store_true")
    parser.add_argument("--ole-attachment", action="store_true", help="Exercise method-6 object data")
    args = parser.parse_args()
    build = args.build.resolve(strict=True)
    programs = build / (args.config or "")
    fixtures = build / "tests" / (args.config or "")
    scanner = args.scanpst.resolve(strict=True)
    folder = pathlib.Path(tempfile.mkdtemp(prefix="scanpst-attachments-", dir=build))
    print("Synthetic evidence directory", folder, flush=True)
    src = folder / "generated.pst"
    dst = folder / "converted.pst"
    copy = folder / "scan.pst"
    fixture = "--ole-attachment" if args.ole_attachment else "--attachment-metadata"
    subprocess.run([fixtures / "cli_fixture_builder.exe", src, fixture,
                    str(args.messages)], check=True, stdout=subprocess.DEVNULL)
    flags = ["--outlook-compatibility"] if args.outlook_compatibility else []
    subprocess.run([programs / "ost2pst.exe", *flags, src, dst], check=True)
    subprocess.run([programs / "ost2pst.exe", "--verify", dst], check=True)
    subprocess.run([programs / "verify_pst_refs.exe", dst], check=True)
    with (folder / "comparison.txt").open("wb") as report:
        subprocess.run([programs / "mapped_content_compare.exe", src, dst, folder],
                       check=True, stdout=report)
    shutil.copyfile(dst, copy)
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = subprocess.SW_HIDE
    # Ask for one scan only. Never pass the reference file or accept a mailbox path.
    run = subprocess.run([scanner, "-file", copy, "-log", "replace", "-backupfile",
                          folder / "scan.bak", "-force", "-silent", "-no", "repair", "-rescan", "0"],
                         startupinfo=startup, timeout=300)
    print("SCANPST exit code", run.returncode)
    if (folder / "scan.bak").exists() or not filecmp.cmp(copy, dst, shallow=False):
        raise RuntimeError("SCANPST changed the test copy")
    check_first_scan(copy.with_suffix(".log"))


if __name__ == "__main__":
    main()
