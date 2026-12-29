# OST2PST development guide

OST2PST reads a stable offline mailbox and builds a new Unicode PST. Conversion runs
locally without Outlook, MAPI, an account or a network connection. It preserves
available cached bytes, including opaque OLE and compressed RTF. It cannot fetch
missing mail, synchronize changes or update an existing PST.

[1. Build](#build-and-packaging) · [2. Architecture](#architecture-and-integration) ·
[3. Reader](#reading-and-planning) · [4. Writer](#pst-writer) · [5. Limits](#resource-limits) ·
[6. Recovery](#staging-recovery-and-publication) · [7. CLI and GUI](#cli-and-wizard) ·
[8. Verification](#verification)

## Build and packaging

Use Windows x64, C++20 and the Visual Studio C++ tools. `scripts/dev.cmd` prefers
VS 2022 with CMake 3.22+ and also supports VS 2026 with its bundled CMake.
Set `VSCDEV_BAT` to override discovery. Use separate build directories per generator.
Tests require Python 3.8+.

To include the wizard and audit tools, run these commands from the repository root in Command Prompt.

```bat
scripts\dev.cmd cmake -S . -B build-dev -A x64 -DOST2PST_BUILD_GUI=ON ^
  -DOST2PST_STATIC_RUNTIME=ON -DOST2PST_BUILD_AUDIT_TOOLS=ON -DBUILD_TESTING=ON
scripts\dev.cmd cmake --build build-dev --config Release --parallel 4
scripts\dev.cmd ctest --test-dir build-dev -C Release --output-on-failure
```

- The default top-level build produces the CLI and `ostinfo`. `BUILD_TESTING=OFF`
  skips test registration. Rerun configuration after changing
  `tests/tools/generate_fixtures.py` to regenerate fixtures and expected JSON.
- For a release, align the executable version in `resources/gui/app.rc` with
  `store/AppxManifest.xml`. Follow the [portable ZIP](README.md#build-the-gui-from-source)
  and [Store MSIX](https://github.com/Hyper-Beast/OST2PST/blob/HEAD/store/README.md)
  instructions. Use the static runtime throughout the portable build and fresh package paths.
- Keep the [MIT license](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.txt)
  with distributions. The optional libpff exporter patch retains its upstream license.

## Architecture and integration

Follow `cli → msg → ltp → ndb → util`. The additional write path is
`msg → writer → ltp/ndb`. Keep shared interfaces in `include/ost2pst` and local
helpers in the owning `src` directory. Keep headers self-contained and avoid mutable
globals. Use `PascalCase` types, `snake_case` functions and variables, and `kName`
constants. See [AGENT.md](AGENT.md) for contributor rules.

| Layer | Responsibility |
| --- | --- |
| `util` | Bounded byte I/O, checksums, inflation, file identity, memory and temporary storage |
| `ndb` | Header, pages, blocks, allocation maps, block and node B-trees (BBT/NBT) |
| `ltp` | Heaps, data and subnode trees, property contexts (PC), table contexts (TC), NameID |
| `msg` | Folder ownership, message extraction, coverage, outcomes and content checks |
| `writer` | Encode parsed values, allocate the new store, stage records and publish files. Never open the source OST here. |
| `cli` | Parse options, coordinate conversion and archive operations, report errors and emit events |
| `gui` | Validate worker events, manage the child process and render the wizard |

Full conversion identifies the source, builds the manifest, reserves IDs and commits
one outcome per item. It then stages folders and store structures, releases source
indices, streams the candidate, reads it back and publishes the PST and reports.

### Embedding the converter

Use CMake `add_subdirectory`, link `OST2PST::Converter` and match the parent's MSVC
runtime. Call `ost2pst::cli::run_full` from a worker or `ost2pst::cli::run_converter`
from a CLI. The parent owns executables, UI and test registration. Run both projects'
tests before updating the dependency pin. The public ABI can change.

For an exclusive synchronous Windows output handle, flush it and suspend all access
while `util::FileReader::duplicate_output` owns its read-only duplicate. Both handles
share a seek position. Pass the reader, expected length and index budget to
`msg::verify_generated_pst`. Reconcile the census with the caller's item ledger,
release the reader and recheck the source before renaming. Preserve handle exclusivity.

### Multi-volume archives

The [archive API](include/ost2pst/archive.h) is library-only. The caller authorizes
sources and destinations and lends one stable reader per synchronous visit.

- Identify items by ordered source ordinal and original NID. Validate selections across
  all volumes before writing. Each duplicate needs a successfully converted retained
  item in the same volume with an identical nonempty fingerprint, even if it occurs later.
- Resume binds the ordered snapshots, plan, volume, destination, options and converter.
  A changed plan requires a new workspace.
- A non-null `measured` argument to `archive::write` requests size only. It may stage
  and verify a candidate. For sealed or completed results, return the validated size
  without publishing pending files or running cleanup. Pass `nullptr` to write.

## Reading and planning

### Format evidence and input profiles

Check [MS-PST](https://learn.microsoft.com/en-us/openspecs/office_file_formats/ms-pst/)
and the [libpff format notes](https://github.com/libyal/libpff/blob/main/documentation/Personal%20Folder%20File%20%28PFF%29%20format.asciidoc)
by structure and field name before changing a layout. Cite the relevant section or
heading beside the constant. Distinguish measured behavior from specification rules.
If neither source documents a finding, label it “inferred from one sample, not in
MS-PST or libpff notes”. Keep unknown fields unresolved until evidence supports a change.

| Unicode profile | Page | Allocation unit | Block trailer | Maximum data per block |
| --- | ---: | ---: | ---: | ---: |
| Version 23, input and output | 512 B | 64 B | 16 B | 8,176 B |
| Version 36, input only | 4,096 B | 512 B | 24 B | 65,512 B |

- On a stable handle, check the common header before Unicode fields. Reject ANSI,
  WIP version 37 and nonzero `bCryptMethod`. Validate CRCs, physical EOF and root page
  geometry against the version. `SM` and `SO` indicate content. Count blocks via the BBT.
- Decode fixed-width little-endian fields with bounded helpers. Check arithmetic,
  lengths, references and recursion before allocation or indexing. Clear only the
  reserved BID bit for BBT lookup. Preserve the internal-block bit.
- For 4K input see [ndb/layout.h](include/ost2pst/ndb/layout.h). The observed BBT
  field at +18 tracks uncompressed length. Keep +20 raw because its meaning remains
  unresolved. Follow the NDB compression decision and validate zlib data when flagged.
- Reject block size, ID, signature or CRC mismatches during conversion and mapped
  comparison. Diagnostics may inspect damaged bytes but must report the findings.
- Reuse `ltp::open_node`. A failed child, skipped BTH record, partial record or early
  stop invalidates the owning context. Carry `Status`/`Result<T>` through every layer,
  with field, value and absolute file offset where available. Distinguish inflated
  offsets from file offsets. Use `take()` for ownership transfer. `value()` returns a const reference.

### Mailbox and identity

1. Require complete indices and a validated NameID map. Use folder traversal and NBT
   parent IDs to build the hierarchy below `Imported OST` in the IPM subtree. Reject
   missing owners, cycles and content under excluded searches. Never infer roles by name.
2. Record coverage for every NBT entry. Distinguish source gaps, excluded searches,
   regenerated structures, unknown structures, unsupported content and corruption.
   Reserve folder, normal and folder-associated information (FAI) IDs in source-NID
   order before extraction. Failed items leave holes so later IDs remain stable.
3. Build a sorted, immutable registry of named properties from PC values and TC schemas,
   including empty tables. Key by GUID and numeric or string identity. Remap columns
   and cells together into `0x8000–0x8FFF` with zero-based ordinals. Only string names
   need the String Stream. `NAMEID_GUID_NONE` uses index zero and an empty GUID.
   Reject unresolved nonzero GUIDs and ambiguous source identities.
4. Regenerate store object **EntryIDs (D7)** with the destination provider UID and NID
   (MS-PST 2.4.3.2). Preserve provider-defined recipient address-book EntryIDs.

## PST writer

### Folder and message consistency

- Each folder PC and its hierarchy, contents and associated contents TCs share a
  `nidIndex`. Copy the child name, optional container class `0x3613001F`, replication
  flags `0x0E380003` and identity columns `0x0E300102`, `0x0E330014`, `0x0E340102`
  to the parent row. Compare the resolved values across PC and TC.
- Preserve hidden-count presence separately from zero. Carry nonzero
  `PidTagPstHiddenCount` and `PidTagPstHiddenUnread` only when all normal items and
  known read states survive, source totals match committed totals and signed bounds
  and count relationships hold. Refuse nonzero hidden counts on filtered populations.
- Synchronize message flags and size with the contents row. Derive attachment and
  associated flags from emitted objects and NID type, preserving other bits. Reserve
  a missing Integer32 size before measuring logical data blocks and descendants.
- Split sorted PC records into leaves of at most 3,580 bytes and index their first
  keys. Use HNIDs for every multi-valued TC type. A set cell-existence bit with
  zero non-inline HNID means present and empty. A clear bit means absent.

### Attachments and embedded messages

A present recipient or attachment table with zero `bidData` is unreadable. Require
a one-to-one match between local attachment row IDs and readable attachment subnodes.
Treat missing rows or unreadable tables as incomplete extraction. Emit supplied
columns even with zero rows. Apply the same rules inside embedded messages.

- Preserve property types and full strings. Copy row-only Unicode filenames and
  [MIME types](https://learn.microsoft.com/en-us/office/client-developer/outlook/mapi/pidtagattachmimetag-canonical-property)
  into the PC before sizing. Keep String8 bytes in their original type.
- Project matching PC fields into table columns, including size, method and rendering
  position. Exclude row bookkeeping and `0x3701`. Narrow a PC Boolean from four bytes
  to one in the TC. Preserve the type and zero HNID of present-empty attachment data.
- Include logical PC values at their typed widths in attachment size. Count an
  embedded message subtree or raw method-6 storage once in place of its eight-byte
  descriptor. These sizes reflect writer policy. Input values can differ.
- For OLE method 6, follow the source reference and preserve `0x3701000D` as
  [PtypObject](https://learn.microsoft.com/en-us/openspecs/office_file_formats/ms-pst/49457d57-820e-453d-bbc0-1d192a999814).
  Copy the [IStorage bytes](https://learn.microsoft.com/en-us/office/client-developer/outlook/mapi/pidtagattachdataobject-canonical-property)
  into a local `0x09` subnode. This type is inferred from one sample, not in MS-PST
  or libpff notes. Generic LTP subnodes can hide attachments in Outlook. Check
  `attachment.ole_nid`, storage length, logical size and projected rows recursively.

### Block sharing and Outlook compatibility

Default assembly checks CRC32 and then compares exact bytes. The sharing index
defaults to 524,288 entries. On saturation emit separate copies. Account for every
reference and allocate another block before the 16-bit reference count overflows.

The experimental `--outlook-compatibility` option changes placement and sharing.
Use a fresh destination to regenerate all items. Repeat the option on resume.

| Field | Experimental behavior |
| --- | --- |
| Conversation index `0x00710102` | Store both 2,048–3,580 byte projections in LTP subnodes and require matching data BIDs in that range. |
| Unicode attachment fields `0x3704`, `0x3707`, `0x370E` | Use early subnodes for 2,048–3,580 bytes. Require matching data BIDs for top-level projections of at least 2,048 bytes. |

This departs from the usual heap placement in MS-PST 2.3.3.3 and 2.3.4.4.2.
`StagedAssemblyOptions::metadata_only` restricts sharing to marked metadata leaves.
Exclude payloads and row matrices. A zero budget disables sharing. Within a message,
reuse up to 256 attachment XBLOCK roots with identical ordered leaf slots. Exclude
XXBLOCKs. Count child references once per stored XBLOCK and root references once per
SLENTRY. Missing required sharing can stop publication even when bytes match.

Compare projection presence, length and streamed SHA-256. SCANPST can warn on
identical long folder names, subjects or conversation indexes. Preserve the full
strings and investigate storage differences before drawing conclusions about length.

## Resource limits

### 5.1 Managed workspace

`util::Workspace` starts with 10% of available RAM, clamped to 256 MiB–2 GiB.
Detection failure selects 256 MiB. Scratch writes periodically reassess pressure.
Touched buffers can spill and the target can recover up to the initial ceiling.
Charge spools, table scratch, block descriptors, retained graphs and sharing lookups
to their owners. Release reservations with the owner.

Use exclusive delete-on-close scratch files in the work directory. Zero new space
on growth and propagate any I/O failure to later operations. Cache at most one
64 KiB page per spilled buffer and support uncached I/O. Keep sources alive through
staging and the journal alive while rows reference it.

### 5.2 Streaming and capacity

Stream payloads and page descriptors. Release reader state before assembly and
verification. Merge 4,096-key runs for large tables, emit one heap block at a time,
check HID capacity and preserve whole rows and zero padding at block boundaries.
Avoid retaining a mailbox-sized byte vector or an extra block layout in full mode.

### 5.3 Accounting boundaries

These implementation limits cover separate allocations. Measure peak process working
set separately. Input size alone cannot predict whether a mailbox fits.

| Component | Limit or rule |
| --- | --- |
| BBT/NBT | 8 GiB index budget in full conversion, 2 GiB for read-only diagnostics. Transfer the walker's sorted entries and reuse the census BBT. |
| Extraction | 512 MiB standalone default. Full mode uses the larger of 512 MiB and the workspace ceiling. Nested items share the allowance. |
| Store and tables | 32 million physical blocks including internal blocks, one million top-level nodes, one million rows per table. |
| Journal | Budget for items, folders and scaffold. Minimum 100,000 records, refuse above one million. |
| Private plans | One million objects or blocks per record, depth 64 and a 32-bit metadata length. |
| In-memory adapters | 32 MiB per metadata record, 1 GiB aggregate metadata and 512 MiB table accounting. Full mode streams these structures. |

Report resource exhaustion as unsupported with used, requested and allowed bytes.
Keep per-item failures distinct from global limits and output I/O errors.

## Staging, recovery and publication

The full converter uses `<output>.work`. The durable state lives in the manifest,
committed journal, publication records and completion receipt. Scratch buffers
can be discarded after their owners finish.

1. Validate the original destination leaf before Windows strips trailing
   spaces or dots. Pin the canonical existing parent. Initialize privately and publish
   the work directory on the same volume without replacement. Reject redirection,
   substituted files and unsafe hard links. Leave unknown files and abandoned
   initialization directories untouched.
2. Before changing recovery state, check source hash and size, profile,
   executable hash, normalized options and destination identities. Even a UI-only
   rebuild changes binary identity. Presentation flags stay out of durable options.
   Only compatibility mode adds `outlook_compatibility=metadata-v1`.
3. Flush payload data before writing and flushing its journal record.
   Count the terminal outcome only after commit. Roll back only the active uncommitted
   suffix. An I/O failure invalidates the session. If commit flush fails, recover
   before deciding whether the record is durable.
4. Bound reads to committed ranges. `OSTPLAN1` is private little-endian
   staging data. Unmarked records use v1. Only v2 uses the `1000001` marker before
   a marked leaf block count. Keep repeatable TC row IDs stable, remap local block
   slots at assembly and take `rgnid` only from the scaffold.
5. Reread the candidate and reconcile committed counts and content.
   Recheck source identity before sealing. Publish the PST, `.items.jsonl` and
   `.report.json` with collision checks. Record completion durably before shrinking
   journal and payload data. Resume must preserve sealed bytes, reject foreign
   artifacts and finish interrupted publication without duplicating items.

### Predecessor recovery

Embedded workers require an exact binary match. Standalone full conversion can also
accept the [audited executable hashes](src/cli/recovery_compatibility.h) via
`resume_ready`. Never match by version string. Preserve the original manifest,
digest binding, committed items and all other identity checks.

For a predecessor still building, validate replay and source folder summaries before
discarding only the folder and scaffold suffix. This lets parent rows pick up corrected
child hidden counts. `discard_suffix` flushes the shortened journal before truncating
and flushing the payload. Never regenerate sealed or published results.

## CLI and wizard

### Commands and outcomes

See [CLI usage](README.md#cli-usage) for syntax and report fields. Keep exit codes
consistent across callers. Use 0 for success, 1 for usage or operational failures,
2 for unsupported input or limits, and 3 for corruption, findings or incomplete output.
Preserve typed causes even when the diagnostic display limit is reached.

- Reject empty paths and conflicting actions. Preserve Unicode paths. Parse numbers
  fully and enforce each option's range. NIDs are nonzero 32-bit values in decimal
  or `0x` hexadecimal. Leading zeros alone stay decimal.
- `--dry-run` plans identity and coverage without payload census, destination probes
  or writes. `--verify` checks supported structures. A structurally valid blank store
  can still lack the NameID map required for conversion.
- `--folder` defaults to 64 messages. Require complete indices and strict block
  reads before replacing a destination, even with `--force`. Diagnostic subset and
  subtree walks may show partial results but must report index findings and exit 3.
- New full conversions refuse replacement and check for about 2.25 times source size
  plus 16 MiB before hashing. `--allow-low-space` overrides this check for fresh runs.
  Resume skips the estimate. A damaged item can yield an incomplete PST. An unreadable
  hierarchy, failed candidate verification or output I/O error stops publication.
- Schema 1 records invocation metrics before publication. Use locale-independent JSON.
  Throughput is null on resume or zero elapsed time. Preserve sealed reports. Compare
  content counters across runs separately from performance and whole-process timings.

### Native GUI maintenance

The GUI build opens the wizard when launched without arguments. Arguments select the CLI.
Keep Windows controls in `src/gui/wizard.cpp` and process handling in `process_host.cpp`.

- Launch the same absolute executable with `CreateProcessW`, Windows argument quoting,
  an inherited-handle allowlist and an owned kill-on-close job. Drain both pipes
  concurrently. Bound the diagnostic tail to 256 KiB and show truncation in Details.
- `src/cli/gui_events.cpp` emits flushed UTF-8 JSONL to stdout for `--events-json`
  full runs and resumes. Diagnostics go to stderr. Keep mail content out of events.
  `src/gui/protocol.cpp` enforces schema/protocol 1, one start and one terminal result,
  monotonic phases and counts, 1 MiB per event/report and 32 levels of nesting.
  Once known, the total stays fixed. The skipped count includes failed items.
  Reject invalid UTF-8, duplicate keys and integer overflow.
- Accept `complete/0` or `incomplete/3` only when the terminal event, worker exit
  and decoded disk report agree. A typed error followed by `failed/3` is a failure.
  A completed resume also emits a result. A valid terminal result wins over late Stop.
- Coalesce notifications without losing results. Stop affects only the owned worker
  and preserves recovery data. Wait for worker exit and both readers before closing
  or starting another run. Show percentages only for items with a known total.
- Edit `resources/gui/catalogs.json`, run `python scripts\generate_gui_strings.py`
  and repeat with `--check`. Keep placeholder parity. Use Windows UI language
  preferences, prefer explicit Chinese script and fall back to English. Switching
  languages preserves paths, run identity, progress and results. A new source resets
  the destination. The OpenMailStudio project and guide links open GitHub only on
  user action. Keep campaign IDs, user data, paths and session data out of links.

<a id="8-verification"></a>

## Verification

Start a fix with a failing synthetic regression. Run affected tests first, then the
full applicable suite from [section 1](#build-and-packaging). For example, to run
the GUI tests alone, use `scripts\dev.cmd ctest --test-dir build-dev -C Release -R gui_ --output-on-failure`.
Format touched C++ with `.clang-format`. Run `scripts/check_layers.sh` in Git Bash
with ripgrep and review `git diff --check`.

Reader and writer changes require independent content checks and a fresh Outlook
test. For writer changes also review the [writer checklist](#writer-checklist-gate-3).

Keep mail, local paths, credentials, private logs and comparison data out of Git.
Use `test::temp_path` from `tests/unit/test_scratch.h` for parallel-safe C++ scratch
files. Keep one local evidence set per revision, toolchain and input. Record skipped,
failed and unverified checks separately. Keep verification scripts fixed during a run.

| Change | Focused checks |
| --- | --- |
| Reader or CLI | `ndb_reader_test`, `ltp_findings_test`, `cli_read_only_test` and `truncation_cli_test`. A cut with a repaired header must remove referenced data to require failure. |
| Message or writer | `conversion_regressions_test`, `pst_consistency_test`, `attachment_metadata_test` and `outlook_compatibility_test`. Cover missing tables, empty schemas, nested objects and damaged neighbors. |
| Resources | `workspace_test`, `writer_tc_test`, `writer_item_plan_test`, `writer_staged_plan_test` and `writer_streaming_test`. Compare spilled and resident bytes. The optional `--100gib` run uses a counting sink. |
| Recovery and archives | `full_conversion_process_test`, `writer_staging_process_test`, `writer_publication_test` and `archive_interrupt`. Exercise crashes, disk-full failures and repeated resume. Run `writer_cli_test` before `tests/tools/verify_hidden_count_recovery.py` to generate its synthetic input. |
| Wizard | Review `build-dev/gui-evidence` for all locales at 100/150/200% DPI, high contrast, text fit and keyboard navigation. Test stop, resume, close and language changes. |

For worker instrumentation changes, use `scripts/verify_gui_equivalence.py` to
compare default and event-mode PST bytes and reports with an accepted reference.
Layout or catalog changes alone need no new Outlook run.

### External automated acceptance (Gate 1)

Freeze an authorized source copy and record its SHA-256.
Use the same snapshot for each revision. Reconcile folders, normal and FAI messages,
recipients, attachments, embedded items and coverage. Verify every reference and
compare PC values, TC schemas and cells, named identities and recursive payloads.

- `scripts/verify.sh` checks builds, empty stores and subsets. Set `OST2PST_SAMPLE`,
  `ORACLE`, `SUBSET_FOLDER` and `LIBPFF`. Use `STRICT=1` so missing prerequisites
  fail the run. The default subset checks require 50 messages and five attachments.
  Custom `CANDIDATE` and `SUBSET_CANDIDATE` paths need `OVERWRITE=1` for replacement.
  Never replace the source or blank oracle, including through aliases.
- `python scripts\verify_full.py --help` lists full comparison inputs. Use
  `verify_pst_refs`, `mapped_content_compare`, independent libpff reads and complete
  export tree comparisons. Keep the baseline and unmodified diagnostic logs from
  the same exporter. Investigate exporter errors individually.
- `-DOST2PST_EXTERNAL_GATE_TESTS=ON` adds failure injection for the verification
  script. It requires Git Bash, a separate libpff build and an in-tree build directory.
  A partial run or `NOT VERIFIED` result cannot establish acceptance.

### Outlook acceptance (Gate 2)

Keep the verified PST immutable. Record its hash and the Office version. Open only a
separate copy. Check folder counts, representative headers and bodies, attachments,
embedded messages and OLE objects. Restart and reopen. Investigate repair prompts,
missing or duplicated items and failures to open the root.

Scan separate closed copies before and after Outlook writes. Inspect the complete
SCANPST log even when the exit code looks familiar. Block reference warnings can
appear after write-back. Compare the original BBT with the graph reachable from the
new NBT. The cause remains unresolved.

For a synthetic first scan with English logs, use the local SCANPST path.

```bat
python tests\tools\scanpst_attachments.py --build build-dev --config Release --scanpst "C:\Program Files\Microsoft Office\root\Office16\SCANPST.EXE" --messages 3 --ole-attachment
```

Use `--messages 19 --outlook-compatibility` in place of the last two options to
exercise placement boundaries. Inspect rows on a closed copy with
`PstRowCheck.exe copy.pst HEX_ROW_ID` or
`PstRowCheck.exe copy.pst --attachment HEX_MESSAGE_NID HEX_ROW_ID`. Attachment row
IDs are local to the message. Exit 0 means the comparison ran. Read the differences.

### Writer checklist (Gate 3)

- Compare the scaffold with an immutable Outlook-created blank store. Check both
  header CRCs, `rgnid`, NameID, folder tables, receive and outgoing structures,
  templates, queues and explicit no-password state.
- Preserve AMap, PMap, FMap and FPMap during growth. B-tree traversal misses fixed
  pages. Match physical EOF, allocation bits and `cbAMapFree`. Keep periodic
  [FMap pages](https://learn.microsoft.com/en-us/openspecs/office_file_formats/ms-pst/9054ab04-2bc4-4e3d-a1af-f72cd46394a1)
  and checksums. The writer fills all 496 external slots with `0xFF`, including future
  growth. This fill is inferred from one sample, not in MS-PST or libpff notes.
  Readers use AMaps. Diagnose stale free-map values separately from reference counts.
- Check every `cRef`, block signature and CRC. Exclude padding from CRCs. Preserve
  8,176-byte nonfinal heap leaves and even heap offsets. Enforce exact generated
  occupancy and dense row matrices only for writer output. General read-only
  verification permits other reserved allocations and unused slots.
- Reconcile the source inventory, committed outcomes, reread objects and both
  reports. Verify failure propagation through the CLI and recovery after interruption.
