# Development guide

This guide consolidates the converter's M1–M7 plan and stable development contracts. It is
intended for maintainers and their AI assistants. Read [AGENT.md](AGENT.md) first; no Trellis
runtime, archived task history or private mailbox is required to build the public source.
The user-facing scope, benchmark and license status are in [README.md](README.md).

### Building the converter as a library

OST2PST owns the util, ndb, ltp, msg, writer and conversion layers, the CLI parser
and the conversion event protocol. When included via CMake `add_subdirectory`,
it provides `OST2PST::Converter` and the individual static libraries. Executables,
the native wizard, audit tools and CTest registration belong to the top-level build.
Call `ost2pst::cli::run_full` from a worker or `run_converter` from a CLI.
Use the same MSVC runtime as the parent. Only the standalone build opts into the
audited predecessor list. An embedded worker requires an exact binary match.

Make fixes and add engine regressions here. Exercise the standalone tests and
the embedding application's integration tests before updating its submodule pin.
Viewer and Store code stays in the embedding application.

For an exclusive synchronous Windows publication handle, flush writes and suspend
all access while a `util::FileReader::duplicate_output` reader lives. It owns its
read-only duplicate and shares the seek position. Call `msg::verify_generated_pst`
on that reader with the expected byte count and an index budget. The returned
census has passed NDB allocation, LTP, block reference and table checks. Reconcile
items with the application ledger separately. Release the reader before renaming
the candidate and recheck the source snapshot. Never reopen a candidate by name
to bypass exclusivity.

Full conversion records an extra manifest option only for the experimental mode.
That mode uses `StagedAssemblyOptions::metadata_only`. The writer marks eligible
leaf LTP values at PC and TC construction. Only records containing markers use
private plan v2, which prefixes each marked leaf's block count with 1000001
(one above the v1 maximum). Unmarked plans retain v1. Payloads and row matrices
cannot enter the selective index. A zero sharing budget still disables all sharing.
This keeps the existing options and unshared repair path available to callers.

## 1. Goal and current scope

Build a new Unicode PST from an offline OST, using standalone C++20 code with no Outlook,
MAPI, account or network dependency. Outlook is an acceptance-test application, never a
conversion dependency. All planned CLI converter milestones are complete. The optional native
Windows conversion wizard is implemented as a separate frontend over the existing CLI worker.

Supported decoding covers unencoded Unicode 4K-profile input and Unicode 512-byte-page
structures; output uses the latter profile. ANSI, WIP and nonzero encoding are refused.
There is no source write-back, synchronization, incremental update of an existing PST,
protected-store decryption or recovery of data absent from the cache. Public API/ABI stability
is not promised. RTF/OLE interpretation is outside the reader scope: preserve available bytes.

## 2. Repository and build

| Path | Responsibility |
| --- | --- |
| `include/ost2pst/{util,ndb,ltp,msg,writer}` | Public C++ interfaces |
| `src/{util,ndb,ltp,msg,writer}` | Layer implementations and local internal helpers |
| `src/cli` | `ost2pst`, `ostinfo`, read-only modes and full orchestration |
| `src/gui` | Bounded protocol reducer, native process host, localization and wizard |
| `resources/gui` | Native manifest/icon and generated language catalogs |
| `tests/unit` | C++/Python regressions and process/recovery tests |
| `tests/tools/generate_fixtures.py` | Synthetic NDB fixtures and public MS-PST examples |
| `tests/tools` | Optional independent reference/content/API/export comparison tools |
| `scripts` | Toolchain, layer checks and verification runners |

Build for Windows x64 with Visual Studio 2022 C++ tools and CMake 3.22+ or with VS 2026
and its bundled CMake. Use `scripts/dev.cmd` to enter the toolchain. It uses `vswhere`,
prefers VS 2022 and accepts a `VSCDEV_BAT` override. Use a separate build directory per generator.
Default tests require Python 3.8+. Use `-DBUILD_TESTING=OFF` for application-only builds.
The programs use the standard C++ and Microsoft runtimes and Windows APIs.
No third-party format library is required. See README for commands.

Fixtures/golden JSON are generated in the CMake build tree at configuration. If fixture generator
code changes, rerun CMake configuration before building/testing. Test directories may be generated
outside the source checkout by setting `-B` to another directory. Public code contains no private
binary fixtures. Keep outputs, sidecars, exports and third-party checkouts ignored and local.
For C++ tests that need temporary files, use `test::temp_path` from `tests/unit/test_scratch.h`.
It reserves a separate directory per process so parallel builds can safely reuse fixture names.

## 3. Architecture and data flow

```text
cli -> msg -> ltp -> ndb -> util
        |      ^
        +-> writer -> ndb
```

| Layer | Owns | Boundary |
| --- | --- | --- |
| util | Explicit byte I/O, status/errors, CRC32, SHA-256, inflate, file identity, budgets/spools | No PST semantics |
| ndb | Header/root, page/block trailers, allocation maps, BBT/NBT and data-block reads | No properties/folder/message semantics |
| ltp | HN/BTH, data trees, PC/TC, subnode trees, Name-to-ID and supported queues | Exposes parsed values, not output bytes |
| msg | Mailbox ownership/manifest, item extraction, recipients/attachments, coverage/outcomes | Produces content plans; does not allocate file bytes |
| writer | HN/PC/TC emission, allocation, references, IDs, fresh store, staging and publication | Receives parsed values, never opens the source OST |
| cli | Options, action selection, progress, orchestration, typed exits and reports | No duplicated format arithmetic |

LTP still contains diagnostic folder walking in `ltp_read.cpp`; Messaging uses it alongside
NBT `nidParent` attribution. This is known architectural debt, not permission for an unrelated
refactor. Reuse `ltp::open_node` instead of reimplementing node/block classification.
`scripts/check_layers.sh` enforces include direction and selected layout citations.

Full conversion proceeds through stable source identity, bounded indices/NameID, mailbox manifest,
destination ID reservation, per-item extraction/commit, folder/scaffold plans, streaming assembly,
candidate reread, reports and publication. Source indices/folder values are released before
assembly and candidate reread. No complete mailbox or PST-sized byte vector is retained.

## 4. Milestones M1–M7

M0 established explicit decoding primitives, CRC/signature/layout checks, CMake and small regressions.
The following completed milestones remain maintenance boundaries rather than an open todo list.

| Milestone | Implementation | Required evidence when changing it |
| --- | --- | --- |
| M1: NDB reader | Header/root policy, profile-specific pages/blocks, BBT/NBT traversal, block CRCs/signatures and allocation diagnostics | Synthetic normal/corrupt/truncated reads, truthful findings; compare enumeration with an independent reader on fixed private inputs |
| M2: LTP reader | HN/HID, BTH, multi-block data trees, subnode trees, property/table contexts, Name-to-ID and supported internal structures | Boundary and malformed-context regressions, source-value/schema availability and explicit unsupported findings |
| M3: Messaging inventory | Folder ownership, normal/FAI items, recipients, attachments, embedded/opaque content, source-gap/outcome accounting | Whole-tree inventory and ownership reconciliation; distinguish missing cache content from decoder failure |
| M4: Empty PST writer | Fresh header/maps/trees, required store/folder/queue/template structures, PC/three-TC folders, IDs and NameID | Self-reader plus independent libpff, comparison with an immutable Outlook-generated blank oracle and actual Outlook open/restart |
| M5: Content writer | Folder/message PCs and TCs, recipient/attachment schemas, HN/data emission, named identity remapping, EntryIDs and body bytes | Representative subset (historical target: at least 50 messages/5 attachments), full schema/value/payload checks and Outlook content/attachment observations |
| M6: Full conversion | Stable mailbox manifest, transaction staging, bounded values/workspace, block sharing, resume, per-item isolation, internal reread and reporting | Full mapped content/reference/API/export comparisons; process interruption/recovery, resource measurement and Outlook acceptance |
| M7: CLI robustness | Dry-run, verification, shared header refusal policy, strict numbers, Unicode paths, typed exits and deterministic truncation corpus | Exact diagnostics, side-effect protection, full CLI callers, corpus with timeouts/no crash/no false success and retained compatibility |

The accepted M6 writer fixed a root-opening failure by preserving fixed allocation maps during
growth. Reader/libpff success alone had missed this defect. M7 changed CLI policy rather than writer
bytes. The original M7 local acceptance had 53 tests and twelve strict gate steps; the
CLI-only public build had 52 default tests, with the external gate meta-test opt-in. Original acceptance and benchmark
are historical evidence, not automatic acceptance of future revisions. The M7 synthetic truncation
corpus ran 4,727 diagnostic invocations without crashes, timeouts or silent success. The GUI-enabled
public build passed 57 tests, covering event/result agreement, real stop/resume and close interactions,
failure propagation, nine languages at 100/150/200% DPI and live language switching. Default/event
worker conversions on the frozen sample produced PST bytes identical to the accepted writer output.
Native visual automation on one Windows host cannot establish compatibility with every theme or OS.

## Native GUI maintenance

Build with `OST2PST_BUILD_GUI=ON` on Windows. Use `OST2PST_STATIC_RUNTIME=ON` consistently across
all MSVC targets for the portable package. Generated resources are checked in; application-only
builds need neither Python nor a GUI framework. `scripts/package_gui.py` refuses existing outputs
and packages the standalone `OST2PST.exe` with project documentation and license files. License and
third-party notices are embedded in its resources. No arguments opens the wizard; arguments run
the converter CLI using the normal console subsystem, including redirected streams and exit codes.
The Windows 11 24H2 console allocation policy avoids creating a console on Explorer launch;
the wizard detaches on older systems, which can briefly show a console. Updating the combined
executable changes recovery's binary identity, including when only the UI changed. Exact audited
predecessors are an explicit exception, as described in section 6; this is not version-string matching.
For the separately packaged Store desktop app, see [the MSIX release guide on GitHub](https://github.com/Hyper-Beast/OST2PST/blob/HEAD/store/README.md).

`src/gui/protocol.*` owns dependency-free JSON parsing, locale matching, quoting and the typed
session reducer. `process_host.*` owns subprocesses/pipes and `wizard.*` renders snapshots.
`src/cli/gui_events.*` emits opt-in `--events-json` full-mode/resume events. No format or writer
layer imports Windows view types, and no format or durable staging schema changed for the GUI.

Event v1 uses flushed UTF-8 JSONL stdout; human diagnostics use stderr. Every event has schema 1.
Start declares protocol 1. Progress carries phase (identity/index/items/folders/assembly/verification/
publication/published), nullable total and terminal/normal/fai/skipped counters. Skipped includes
failed item outcomes. Only the items phase has a percentage. Typed error events carry input/operation
scope, kind, field, offset, value and detail. Complete/0 or incomplete/3 results embed the exact
published aggregate report. An input/verification failure with exit 3 is failed, not incomplete.
Completed resume must also emit a terminal result. Presentation flags do not enter durable options.

The parser rejects invalid UTF-8/JSON, duplicate keys, integer overflow and invalid surrogate pairs;
limits are 1 MiB per event/report and 32 nested containers. The reducer checks phase/count monotonicity,
count sums, denominator and exactly one start/terminal. A complete/incomplete GUI verdict requires
matching terminal event, actual worker exit and decoded on-disk report. A PST file alone, truncated
stream or stale/missing report never proves success. Avoid exposing mail subjects/body/names/payloads
in progress events. Original diagnostics remain available in a read-only Details dialog.

The native progress control initializes its range once and changes marquee style/timer only when
its mode changes. Item snapshots update the position only when it changes; language refreshes must
not restart the animation or reset the range. Unknown-length phases still use activity, not an
invented overall percentage, and terminal results stop the animation.

Launch passes the running module's absolute path from GetModuleFileNameW to CreateProcessW.
The child runs the same executable with `--events-json`, tested Windows argv quoting and
inherited-handle allowlisting. There is no worker file to find or extract.
Drain stdout/stderr concurrently. Retain only the newest 256 KiB diagnostic tail with a visible
truncation indication. At most one pending posted notification coalesces snapshots; errors/results
remain retained. Workers live in an owned kill-on-close job, with no shell/PATH lookup. Stop only
terminates the owned worker, retains recovery data and waits for exit plus both readers before
another run. A finished terminal success wins a late Stop. Close confirmation must drain the worker.

Ten embedded catalogs cover English, Simplified/Traditional Chinese, Japanese, French, Italian,
Spanish, German, Korean and Brazilian Portuguese. At startup resolve ordered Windows preferred UI languages, not region
or date settings; explicit Chinese script wins over region, and unsupported/failed detection falls
back to English. More → Language lists autonyms and marks the current language. Switching immediately relocalizes
the current page and validation without resetting entered paths, the active run, counts or result.
Selection is process-local. Edit `resources/gui/catalogs.json`, run `scripts/generate_gui_strings.py`,
then `--check`. Preserve key/placeholder parity. Do not hand-edit generated `strings.h`.

The four native pages use system UI fonts for the selected language, standard file dialogs, keyboard traversal, a per-monitor DPI
manifest, scaled fonts/reflow and Windows high-contrast colors. Result actions share one footer
baseline. Existing outputs/reports are protected and reserved destination filenames are rejected.
Keep implementation diagnostics behind Details; the main conversion flow uses formal short labels.
The source page accepts a single dropped file or a file selected through the native dialog.
Only the destination page has an editable path. Changing the source resets the destination.
The More menu offers language selection and the GitHub link on every page. All four pages
show the same localized MailArchive Pro card above the action footer. Two native links open
the product website and Microsoft Store separately on activation. Use fixed Store campaign
IDs (`ost2pst_app` in the wizard and `ost2pst_github` in the README). Never include paths,
mailbox data, session identifiers or user identifiers in external links.

Run `ctest -R gui_ --output-on-failure` after GUI changes. Protocol tests cover adversarial parsing,
result reconciliation and real worker complete/incomplete/failure/resume paths. Native tests use
synthetic sources, actual dialogs/controls, stop/resume/close races, failure injection, spaced/Unicode
portable paths, unrelated CWD and all supported languages at 100/150/200% DPI. They save rendered captures
and verify bounds, localized button fit, language switching and aligned result actions. The palette
test seam exercises system-color code without changing the user's Windows theme. Review captures;
automated checks do not prove every OS theme or human usability preference.

When full-entry instrumentation changes, `scripts/verify_gui_equivalence.py` can run default and
event modes on an authorized immutable source and compare PST bytes/reports against a separate
accepted authority. Supply both identities explicitly. Keep private inputs and logs outside commits.
No new Outlook operation is required for catalog/layout-only changes. Direct author review is not
independent code review. Runtime imports/package sizes must be measured from the actual build.

## 5. Format and coding contracts

### Evidence and profile selection

Use Microsoft's [MS-PST] and libpff's format notes (links in THIRD_PARTY_NOTICES). Obtain the
documents locally before research, search a structure/field/heading and read its window. The
libpff 4K notes contain Unknown/TODO fields; do not convert them into confirmed constants.
Documented contracts, one-sample observations and hypotheses are distinct.

Select layout by validated profile: 512-byte pages/64-byte block allocation for output Unicode
PST; 4096-byte pages/512-byte allocation for supported 4K input. Do not transplant offsets or
infer block populations from `bidNextB`. Do not infer output requirements from OST behavior.
Actual Outlook output/oracle observations support writer compatibility policy, not universal
reader restrictions. Fixed-map placement beyond normative details retains its single-sample
inference provenance in `store.cpp` and the audit script.

Before claiming “not in MS-PST”, “OST-only” or a measured layout constant, search both references
by structure/field aliases and cite the section found. If silent, label it explicitly as inferred
from one sample. Stop on impossible references, invented count units, heuristics to choose a field
meaning or three failed attempts. Preserve a minimal case; suspect the decoder before the file.

### C++ and errors

- Decode every little-endian field explicitly through bounded byte helpers. Never overlay a file
  buffer with a C++ struct using `reinterpret_cast`; padding/endianness are not format contracts.
- Use fixed-width integers for format fields. Check lengths, addition/multiplication overflow,
  recursion, references and allocation capacity before indexing or allocating.
- Corrupt/unsupported data returns `Status`/`Result<T>` with absolute offset, record/field and
  actual value when known. Never turn a failed child into a clean parent or suppress a finding.
- Use `Result<T>::take()` for ownership transfer. `value()` returns const; `std::move` can copy.
- Types `PascalCase`, functions/variables `snake_case`, constants `kName`, files `snake_case`.
  `#pragma once`, explicit includes, no mutable globals or `using namespace std` in public headers.
- Comments explain reasons and reference opened sources. Format touched C++ with `.clang-format`.
  Build with `/W4 /permissive- /Zc:__cplusplus /utf-8`; keep changes within their owning layer.

### Content and identity

For freshly emitted items the message PC and its contents row share the final message
flags and size. The attachment and associated bits follow the emitted objects and NID
type (MS-PST 2.4.5–6, MS-OXCMSG 2.2.1.6, libpff mapi.h). Preserve other bits.
Reserve a missing Integer32 message size before measuring the logical bytes of its
external data blocks and descendants. Attachment size includes logical PC values with
typed widths for inline fields, even when payload data is missing or empty. Count a
rebuilt embedded message's subtree or the raw method-6 object bytes once in place
of the eight-byte object descriptor. Project size, method, rendering position,
short filename and any other matching column present in the Attachment Table schema
from the object PC (excluding row bookkeeping and `0x3701`, narrowing `PtypBoolean`
from four PC bytes to one TC byte).
Preserve Unicode filenames and MIME types found only in the source row by copying
them into the PC before measuring it. Keep a present empty cell distinct from
a missing cell. Retain existing PC property types and never reinterpret String8
bytes as Unicode. The MIME tag is documented in Microsoft's
[PidTagAttachMimeTag reference](https://learn.microsoft.com/en-us/office/client-developer/outlook/mapi/pidtagattachmimetag-canonical-property).
These size calculations are writer policies
measured with SCANPST 16.0.20625.20206 on synthetic fixtures. They do not establish
universal size constraints for input OST or PST files.

The two-item fixture in `pst_consistency_test.py` originally produced an attachment
size of 0 and a message size of 131072. Repair of a disposable copy produced 12038
and 36630. With the attachment size and flags corrected alone, the old message size
still triggered a contents row mismatch. With both sizes updated, scanning a fresh
copy produced no findings. The test also alters structural fields and recomputes
CRCs so success cannot depend on catching a checksum error. The process test
injects an AMap fault after assembly and checks refusal, absence of published output
and a successful subsequent resume.

Pre-publication validation additionally checks exact page and block occupancy for the
writer's layout, dense row matrices and extracted attachment metadata. Read-only PST
verification permits other reserved allocations and unused matrix slots. Neither path
implements SCANPST's private recovery operations or establishes Outlook acceptance.

Hierarchy rows copy optional Unicode container class (`0x3613001F`), Integer32
replication flags (`0x0E380003`) and replication identity columns (`0x0E300102`,
`0x0E330014`, `0x0E340102`) from child folders (MS-PST 2.4.4.3–4). Verification
resolves the separate PC and TC value references and compares the copied fields for
normal child folders. The `--metadata 8` synthetic fixture covers these fields, missing
message size, standalone row filenames, stale long filenames and extra attachment
columns (`0x370E001F`, `0x7FFE000B`), plus nested, empty and missing payloads. SCANPST
16.0.20625.20206 reported no findings during the scan phase on the converted fixture.
Changing only the folder name to 1024 UTF-16 code units (`--long-folder 8`) produced
a hierarchy row warning in that scan even with byte-identical names. Verification
compares both full names, including the final code unit. The cause of the SCANPST
warning remains open.
With `--metadata 10`, the extra 1024 and 5000 UTF-16 code unit subjects exercise
a separate contents row warning (SCANPST repaired the 5000-unit TC subnode by sharing
the PC subnode's `bidData` without truncating either copy). Preserve the full source
strings. This observation does not establish a PST length limit or justify truncating
the originals.

### OLE attachment storage

For method 6, keep `0x3701000D` as a PtypObject and copy its storage bytes without
rendering them. [MS-PST 2.3.3.5](https://learn.microsoft.com/en-us/openspecs/office_file_formats/ms-pst/49457d57-820e-453d-bbc0-1d192a999814)
defines the heap descriptor. Microsoft's [PidTagAttachDataObject](https://learn.microsoft.com/en-us/office/client-developer/outlook/mapi/pidtagattachdataobject-canonical-property)
describes the IStorage interface. A new local subnode of type `0x09` carries
the opaque data. This type is inferred from one sample, not in MS-PST or libpff notes.
It is a writer policy. Source extraction still follows the stored reference.

Outlook 16.0.20625.20254 wrote two such subnodes for synthetic IStorage objects
with 256-byte and 10,240-byte streams. The full storage lengths were 2,560 and
11,776 bytes. In each case PR_ATTACH_SIZE also counted 32 bytes of PC metadata.
With a generic LTP subnode, Outlook omitted the affected attachment from its collection
and SCANPST reported invalid NIDType 31 and mismatched rows. Read-only PST verification
reports that storage type as `attachment.ole_nid`. Pre-publication verification checks
the generated type, payload length, logical size and row projections recursively.

### Attachment consistency and storage experiment

For top-level messages, `--verify` and pre-publication verification walk the
Attachment Table RowIndex and match each local row ID to an attachment subnode
(MS-PST 2.4.6.1.3). When their Unicode columns exist, compare short and long
filenames and MIME types using presence, length and streamed SHA-256. A PC with
a different string type is left alone. Pre-publication extraction additionally
checks metadata recursively, including the reverse row-to-PC presence check.

The default writer follows the documented heap placement. The runtime
`--outlook-compatibility` option uses early LTP subnodes
for projected Unicode attachment fields 0x3704, 0x3707 and 0x370E from 2048
through 3580 bytes. This deliberately departs from MS-PST 2.3.3.3 and
2.3.4.4.2. It is disabled by default.
The experiment also reuses XBLOCKs for identical ordered physical leaf slots
of attachment and attachment-table LTP subnodes within a top-level message.
One stored XBLOCK contributes its child references once. Each SLENTRY adds a
reference to that root (MS-PST 2.2.2.7.7.3.1). The cache retains up to 256
roots per message and excludes XXBLOCKs. Pre-publication checks require matching
data BIDs for these top-level projections of 2048 bytes or more. Missing
sharing, including cache exhaustion, can therefore stop experimental conversion.

Use a fresh output path. For a build with audit tools, run the optional
integration test with an installed SCANPST that writes English logs.

```bat
python tests\tools\scanpst_attachments.py --build build --scanpst "C:\Program Files\Microsoft Office\root\Office16\SCANPST.EXE" --messages 3
python tests\tools\scanpst_attachments.py --build build --config Release --scanpst "C:\Program Files\Microsoft Office\root\Office16\SCANPST.EXE" --messages 3 --ole-attachment
```

Use `--config Release` for the Release configuration of a Visual Studio build.
The script generates synthetic data, requests one scan without repair on a
disposable copy, checks that the file did not change, and retains its log.
The log is essential because clean and affected copies can return the same exit code.
Three messages test ordinary MIME data. Use `--messages 19 --outlook-compatibility` for
length boundaries, duplicate attachments and shared prefixes with unequal tails.
SCANPST 16.0.20625.20232 warned on the default 19-message fixture despite equal
values. The experimental 19-message output passed its first scan. Synthetic
results do not establish the cause of an individual customer's warning.

### Conversation index compatibility experiment

The synthetic `--conversation 9` input exercises PidTagConversationIndex
(`0x00710102`, MS-PST 2.4.4.5.1) with 22-byte headers and five-byte response
levels. Before publication the verifier compares presence, length and streamed
SHA-256 of the two projections. Read-only verification also compares these values
when the column is present. Neither operation is a complete Outlook check.

The default writer follows MS-PST 2.3.3.3 and 2.3.4.4.2 for values through 3580
bytes. On synthetic data, SCANPST 16.0.20625.20206 reported contents table
mismatches for equal, separately allocated 2052, 2712 and 3577 byte indexes,
including after repair. A 2047-byte control was clean. A 3582-byte case was
flagged with independent blocks and clean when the same data block was shared.

The same runtime option changes heap placement for 2048–3580 byte conversation
indexes. Both projections use LTP subnodes. Only explicitly marked metadata
enters the bounded exact-byte comparison cache. The reference limit is unchanged.
Pre-publication checks require matching data BIDs in this range. An exhausted
cache can therefore stop publication. Use a fresh conversion and a new destination.
Do not truncate either copy.

With `OST2PST_BUILD_AUDIT_TOOLS=ON`, use `PstRowCheck.exe copy.pst HEX_ROW_ID [HEX_ROW_ID ...]`
on a closed copy of the PST corresponding to a SCANPST log. The tool reports PC
property tags, byte lengths, storage form, subnode counts, parent folder metadata and
PC-vs-TC tag/length/value mismatches for normal messages, FAI messages and normal
folders. It prints selected numeric flags, sizes and counts. It reads the file
locally without printing mail text, repairing files or contacting a server.

For a SCANPST attachment warning, use
`PstRowCheck.exe copy.pst --attachment HEX_MESSAGE_NID HEX_ROW_ID`.
Resolve the row ID within that message only (MS-PST 2.4.6.1.3). This mode
checks the row ID, counts, template columns and corresponding PC metadata.
It skips attachment data (0x3701) and reports lengths and comparison outcomes
without printing values or fingerprints. Exit 0 means the comparison ran.
Read the differences, missing tags and structural flags separately. Matching
metadata does not establish that an attachment is valid in Outlook.

An existing committed item plan predating the metadata changes keeps its original
item bytes on resume. A new output path is needed to regenerate every item.

- Manifest creation requires complete indices and a validated NameID map; it does not inspect
  every payload. Source-NID order fixes folder/normal/FAI output IDs before extraction. Failed
  items leave reserved holes; later items must not be renumbered.
- Source root becomes `Imported OST` below the output IPM subtree. Actual parents are retained;
  missing owners/cycles/content beneath excluded searches fail planning. Never infer roles by name.
- Named properties are GUID + numeric/string identity, not source NPID numbers. Deduplicate/sort
  the immutable registry and register both PC values and TC schemas, including empty tables.
  Preserve ordinary types; remap named columns/cells together. Dynamic output range is inclusive
  `0x8000..0x8FFF` (4096 identities); ordinal starts at zero (MS-PST 2.4.2.2, 2.4.7).
- Numeric named properties do not require a String Stream lookup; string identities do. GUID
  availability is checked separately. NAMEID_GUID_NONE is the explicit no-GUID property set:
  its index is zero, bytes are empty, and guid_resolved remains false. Accept it consistently in
  manifest planning, PC values and TC schemas/cells; an unresolved nonzero GUID index still fails.
  Duplicate/unresolved source identities fail honestly.
- Regenerate PST object EntryIDs using the destination provider identity. Recipient address-book
  EntryIDs are provider-defined source values and must be preserved rather than synthesized from row IDs.
- Every source NBT entry gets a coverage record. Search exclusion, regenerated scaffold, unknown
  internal structures and content are explicit. Recognizing a template does not prove equivalence.
- CEB-set non-inline HNID zero is a present empty value; unset CEB is absence. Preserve that distinction.
- All multi-valued TC types use an HNID, including arrays of fixed-size numeric values
  (MS-PST 2.3.4.4.2). Apply the same rule in extraction, column layout and empty-cell emission.
  Present-empty Attachment PC property 0x3701 retains its type and HNID zero; it must not disappear
  merely because there are no payload bytes.
- A tolerant BTH walk is not proof of complete extraction: skipped records, trailing partial records
  or an early stop invalidate the owning PC/TC. Carry the reason into the item diagnostic and
  terminal outcome; resource ceilings remain unsupported, malformed content remains corrupt.
- PC writers split sorted records into leaves of at most 3580 bytes and index their first keys
  (MS-PST 2.3.2.2/2.3.2.3, 2.6.2.1.2). Property count alone must not force one oversized allocation.
- Terminal outcomes are unique and committed; source/committed/verified populations reconcile.
  Source omissions, unsupported content, corrupt data and deliberate exclusions stay separate.
  Available body/attachment/recursive object bytes are compared, not replaced by guessed content.
- A present Recipient/Attachment Table with bidData zero is unreadable, not absent. Attachment
  rows must name unique Attachment-type subnodes, and every enumerated Attachment object must
  have a readable row. Missing/short/unreadable tables cannot establish an empty attachment
  population. Retain object diagnostics and mark the item corrupt/incomplete rather than converting
  a message after silently dropping its attachments.
- Allocate and emit an Attachment Table whenever the content request supplies columns, even with
  zero rows/objects. Preserve named identities through emission, assembly and reread, including in
  embedded messages. Compare schemas, not just row/object counts.

Maintenance regressions for unreadable/missing Attachment Tables, valid no-GUID named properties
and zero-row Attachment Table schemas cover item preparation, embedded-message reread, and
default/event full conversion with a corrupt neighboring item. The historical M6 benchmark and
Outlook observation in README predate these fixes. The later large-mailbox run completed with
internal verification, but independent private-mailbox content comparison and renewed Outlook
acceptance remain unrecorded. Source review was by the implementing assistant.

### Bounded processing

Engineering ceilings are not format layout constants or allocator/RSS guarantees. Full conversion
selects a shared managed workspace from 10% of available physical RAM at startup, clamped to
256 MiB..2 GiB (256 MiB on detection failure). Cooperative pressure checks, at most once per second
on scratch writes, reduce the target when available RAM falls. A touched resident buffer then
spills; the target can recover up to the original ceiling. Inactive buffers are not asynchronously
evicted. These settings do not change persistent conversion identity or output geometry.

`util::Workspace` owns the shared pool. `SpillBuffer` pages, payload/property spools, table scratch,
encoded record metadata, aggregate block references and writer block descriptors use it. Folder
summaries/row-reference vectors and retained assembly graphs hold conservative reservations until
their owning states are released. Deduplication lookup memory is reserved too: its capacity is
reduced to fit, or its lookup is discarded under graph pressure; exact unshared output remains
valid. Releasing an allocation/source owner returns its lease, rather than treating all bytes ever
processed as still resident.

Scratch contents spill to exclusive delete-on-close files under the owned work directory. A
spilled buffer uses at most one 64 KiB page cache if an allowance is available; zero-cache I/O is
supported. Growth explicitly zeroes scratch file extensions. All reads/writes are checked, failures
are sticky, and no error may turn into successful zero data. Sources keep scratch alive until
staging has read them. Scratch files are not recovery authorities: only committed journal records
are replayed. Existing flush/transaction ordering, source/binary binding and output protection stay
in force. Low-memory operation trades extra temporary disk space and I/O for smaller resident caches.

This is a managed-workspace allowance, **not a cap on process RSS**. Source/candidate BBT/NBT,
manifest/outcome bookkeeping, transient parsed item graphs, allocator overhead, layout maps/pages,
and fixed I/O/sort windows have separate bounds. In particular, source/candidate index accounting
still caps at 8 GiB; item/folder extraction uses cumulative metadata accounting with conservative
copy multipliers, at `max(512 MiB, selected workspace ceiling)`, capped at 2 GiB in automatic mode.
Nested items share that extraction allowance. Very complex parsed content or retained graphs can
still be refused as unsupported rather than growing memory without bounds. Read-only diagnostics
use a separate 2 GiB accounting ceiling for `ost2pst --dry-run` and `--verify`. Do not describe any of these numbers as a strict
whole-process memory guarantee.

Output retains 32 million physical blocks (including generated internal blocks), one million
top-level nodes and private-record objects/blocks, and recursive depth 64. Full conversion derives
the journal record allowance from the manifest's items + folders + scaffold, with a 100,000 minimum
and one-million maximum; it no longer always refuses at 100,000 records. Streaming record encoding
and bounded-window decoding replace the 32 MiB resident-record/1 GiB aggregate-encoded-metadata
refusals in full mode. The unchanged private framing still has a DWORD metadata length. Contents
row values are returned as bounded journal-backed sources, so the journal must outlive those rows.
Legacy in-memory adapters keep their 32 MiB/1 GiB accounting limits. Collection, framing, recursion,
source completeness and format checks remain enforced. A resource refusal must propagate as
unsupported/incomplete, never corruption or success.
The manifest bounds its NBT copy/destination mapping to one million entries. It reuses the census
BBT, whose memory was already budgeted by the reader; it must not impose the former second 128 MiB
BBT ceiling. This does not remove the source/candidate index workspace limit.
Full-mode table construction uses paged cell/row-key arrays, 4096-key sorted runs with merge passes,
scratch-backed heap allocations and a streamed row matrix. Heap block images are emitted one at a
time; matrix output retains whole-row block geometry and zero padding. The one-million-row ceiling
remains. Unicode HID block-index capacity is checked before allocating another heap block; spill
must never introduce HID wraparound. Legacy table adapters retain the 512 MiB cumulative accounting
ceiling. `writer.tc.workspace` refers to that accounting, not a corrupt source offset or RSS.
`writer_tc_test` compares every emitted heap block and matrix byte against a resident reference
under a 1 MiB shared cache, exercises external-sort boundaries and processes ~143 MiB of heap values
which exceed the former 512 MiB copy accounting. It also retains the 69,621-row and explicit refusal
regressions. `writer_streaming_test` compares complete PST bytes across descriptor paging boundaries.
`writer_staged_plan_test` streams/rereads a 40 MiB row value through metadata windows no larger than
8192 bytes; `workspace_test` covers shared limits, pressure shrink, ownership, zero-cache I/O and
sticky read/write/resize failures. Full-process tests include a 64 KiB allowance plus the existing
crash, flush, disk-full, candidate-read and idempotent-resume checks.

The standalone extraction default remains 512 MiB; full mode selects the bounded allowance above.
Explicit smaller budgets still refuse without an item plan. Diagnostics retain used/limit/requested
bytes. The limit does not guarantee every possible item fits. No partial extraction is retried and
content checks are not relaxed.
`writer_item_plan_test` generates nested messages with 3,000 recipients and 16 fixed-value columns,
and 300 recipients with 16 heap-backed 2 KiB columns. Both reproduce the old limit, succeed under
the new default, and stage the same content digest as unspooled reference extraction. Existing
tiny-budget, I/O-failure and neighboring-item isolation tests remain applicable.

Aggregate budgets target 100 GiB-class inputs: 100 GiB of full 8176-byte payload blocks needs about
13.2 million external blocks, with additional capacity for partial blocks, heaps, tables and generated
trees. File size alone cannot guarantee that block/node/metadata budgets fit. The ceilings do not
preallocate memory; large stores may require several GiB of RAM. Writer block descriptors are at most
40 bytes each and staged references use 24 bytes on x64. Full mode pages these descriptors; the
writer also uses one fixed 4096-record working window. Its optional returned block-layout vector is
omitted in full mode, and BBT leaf keys are supplied on demand. Legacy adapters retain their layout
metadata for diagnostics/tests. Only generated internal blocks own byte vectors. Payloads remain streamed.
This capacity model is not real-mailbox or Outlook acceptance at 100 GiB.

Assembly shares raw external blocks using CRC32 followed by exact bytes; CRC alone is insufficient.
The default sharing index holds up to 524,288 entries; saturation emits unshared copies without
data loss. Each logical reference remains represented; allocate another physical block before
uint16 reference capacity is exhausted. Deterministic ordering preserves recovery behavior.
Historical sample budget was <900 seconds and <1,000,000,000 bytes peak working set, measured for
the whole conversion. Passing it does not establish arbitrary large-store capacity.

`writer_staged_plan_test` exercises more than one million distinct physical blocks through both
unshared and saturated-sharing assembly. `writer_streaming_test --100gib` is an explicit, heavier
capacity check: it generates and checksums 100 GiB of synthetic payload through the real writer,
using a counting sink rather than allocating a 100 GiB disk file. It checks final 64-bit offsets,
trailer/CRC/EOF and flush, but does not reopen a complete PST or exercise Outlook. Record measured
time/peak memory separately from real-mailbox throughput; never advertise it as a conversion benchmark.
The 100 GiB counting-sink run for this capacity fix passed with 13,132,851 external blocks,
13,145,749 total blocks and a modeled EOF of 111,634,523,136 bytes: 192.375 seconds and
1,490,092,032 bytes peak working set on the local Windows x64 Release build. The public suite
passed 57/57. These numbers exclude source parsing, staging, disk payload I/O and complete-file
reread. A subsequent real-mailbox report confirmed successful conversion of 26,119,315,456 source
bytes into a 22,903,186,432-byte PST on an Intel Core Ultra 5 235U / 16 GB RAM / SSD machine:
18,145 items completed, no skipped/failed items, and internal verification passed. Source, committed
and output-verified counters agree. This successful run's elapsed time and peak memory were not
saved in the supplied reports; the GUI Details log is memory-only and was closed. Independent
content comparison and Outlook acceptance for this sample remain unrecorded. The earlier 2.635 GB
benchmark machine was identified by the user as AMD Ryzen 8845HS / 32 GB RAM / SSD. Do not
substitute failed-run or counting-sink timings for real conversion time. A later run on the same
235U machine used a different source snapshot of 26,252,746,752 bytes and produced a
22,983,689,216-byte PST. Its aggregate report records complete/0, internal verification passed,
18,188/18,188 converted items, zero skipped/failed items, and identical source/committed/output-
verified populations. The per-report timer was 1,532.2688041 seconds at 17,133,251.477647834
source bytes/s; the whole-invocation diagnostic timer was 1,895.122 seconds. Peak working set was
447,881,216 bytes. The two timers cover different scopes and the source snapshots are not identical.
Independent content comparison and Outlook acceptance for this later run remain unrecorded.

A subsequent Intel Core i5-1245U / 32 GB RAM / SSD report for a 6,421,520,384-byte input returned
incomplete/3: 9,226 converted items, two skipped unsupported, no failed items, and internal
verification passed for a 4,289,012,736-byte output. The skipped items hit `data_tree.workspace`
and `subset.cell_workspace` during extraction; increasing aggregate assembly/index capacity does
not change per-item budgets. Their source populations are unknown, so preserved attachment-byte
totals cannot establish full content preservation. Report time was 384.6360514 seconds before
publication; whole-invocation diagnostic time was 448.493 seconds, with peak working set
121,708,544 bytes in both records. The subsequent capacity fix is covered by synthetic regressions
above. The user reports a later run on this i5-1245U machine finished without errors in roughly the
same time. Its aggregate report has not yet been supplied, so do not assign the earlier partial
run's PST size, counts, exact timing or memory peak to that successful retest. Content comparison
and Outlook acceptance for the retest remain unrecorded.

## 6. Staging, recovery and publication

Aggregate report schema 1 adds an optional `performance` object. `wall_seconds` uses the steady
clock from full-conversion entry to report preparation after internal verification; it excludes
final report flush/publication/cleanup. `peak_working_set_bytes` samples Windows process peak
working set at the same boundary (null if unavailable). `throughput_bytes_per_second` is source
size / elapsed seconds for fresh runs, null for resumed runs or a zero interval. `resumed` records
the invocation mode and `scope` is `current_invocation_before_publication`. Numeric JSON uses the
classic locale. Measurements are captured before sealing, never patched into a published file;
ready/completed resume preserves original report bytes and metrics. Interrupted attempts are not
added to later durations. GUI event reports carry the same object as the disk report. Equivalence
checks omit performance when comparing separate invocations, but retain all content counters.

The full converter creates `<output>.work` using a completely initialized private temporary
directory and same-volume no-replace publication. Validate the original output leaf before Windows
normalization removes trailing dots/spaces. Resolve and pin the canonical existing parent.
Work-directory redirection, replaced files and inappropriate hard links are refused.

Identity binds stable source hash/size, profile, converter binary hash and normalized options plus
destination/file identities. Validate all identities before recovery truncation. Unknown additional
files and abandoned initialization directories remain untouched. Checksums detect damage, not
hostile authenticated state changes.

Full-mode recovery has an exact SHA-256 allowlist in `src/cli/recovery_compatibility.h` for the
distributed 1.1.1.0 portable and 1.1.2.0 portable/Store executable bytes. These share full-v1
options, journal v1, OSTPLAN1 and outcome metadata v1. Library resume is strict by default;
only `resume_ready` with the explicit caller policy permits these binary identities. Every
other identity field must still match before any recovery mutation. Never rewrite the original
manifest or its binding. Unknown/rebuilt executables remain refused.

Nonzero `PidTagPstHiddenCount`/`PidTagPstHiddenUnread` are retained, rather than reclassified,
only when the complete normal population and known read states are preserved and the source
PC's total/unread counts equal the committed totals. Validate signed count bounds and hidden
count relationships. MS-PST 2.4.4.4.1 defines the hierarchy values; 2.5.3.1 subtracts them from
the total/unread values. Neither it nor libpff's folder/sub-messages notes provides a universal
hidden-item classifier. Preserve presence separately from zero and copy values into parent rows.
Filtered/inconsistent populations with nonzero counts remain an explicit refusal.

Before assembling a building predecessor workspace, validate replay and source folder summaries,
then discard only the regenerated folder/scaffold suffix. Older committed parents may contain
zero hidden counts for a child whose PC later caused the refusal. `discard_suffix` flushes the
shortened journal before truncating/flushing its payload suffix; item records and their bytes
are untouched. A crash at any boundary leaves a recoverable item prefix. Poison the session on
any I/O failure. Sealed/published results are never regenerated.

Regression coverage includes nonzero folder PC/hierarchy round trips, changed population/count
refusals, predecessor identity mismatches before mutation, discard I/O/power-loss tests and real
process termination at all four discard boundaries. The optional
`tests/tools/verify_hidden_count_recovery.py` uses `writer_cli_test`'s synthetic
`writer_cli_hidden_source.pst` and archived executables supplied explicitly. Both saved releases
passed five cases each (direct resume and four discard crashes): zero re-extracted items,
unchanged manifests, byte-identical PSTs to a fresh conversion and idempotent completed resume.
This is synthetic recovery evidence; independent private-mailbox content and Outlook acceptance
for this change have not been performed. No customer mailbox is required for these regressions.

Journal data flush precedes record write/flush. Only a successful commit adds a terminal outcome.
Rollback removes the active uncommitted suffix; a failed I/O poisons the session and requires
recovery. Never roll back possibly committed data after a failed commit flush. Reads are bounded
to each committed record; assembly read errors propagate.

`OSTPLAN1` encodes explicit little-endian private plan metadata/local block slots and recursive
nodes; it is an application schema, not an OST/PST format. Only the scaffold supplies `rgnid`.
Repeatable TC row sources keep stable IDs across passes. Output assembly remaps logical references
and streams payloads from committed ranges. Publication keeps collision checks and reports/receipts
consistent across interruptions; completion resume must not duplicate items or accept foreign files.
Relevant interfaces: `staging_workspace.h`, `staging_journal.h`, `staged_plan.h`, `publication.h`.

## 7. CLI contract

Read-only preflight uses a stable handle: common header prefix/policy → CRC/EOF → NDB → LTP.
ANSI/WIP must be identified from the common prefix before reading Unicode-only fields. Physical
EOF must agree with the header. SM/SO is a content marker, not a page size. Preflight compares
the validated root page geometry to the known Unicode format version (23 or 36).
In each diagnostic pass, the block index takes ownership of the
walker's contiguous entries without retaining a second copy. The 2 GiB accounting limit is charged
on demand, including the allocation bitmap for the NDB pass. A fresh full conversion checks the
destination volume for about 2.25 times the source size plus 16 MiB before hashing. The estimate
is advisory in the wizard; the CLI requires an explicit override to proceed below it. Resume skips
this initial estimate; all staging and publication I/O errors still propagate.

Dry-run disables payload census and uses full-mode mailbox identity/coverage planning; output is
optional/display-only. It writes no reports, directories or spools and tests no destination access.
An uninitialized minimal blank NameID map can verify structurally but fail full-mode planning.
Verification reports supported structural/context checks, unsupported structures and findings;
it does not prove original content equivalence or Outlook acceptance.

Folder conversion shares the full converter's index completeness check. A partial
NBT can omit messages even when every remaining item reads successfully. Refuse
before replacing any destination. The subset and subtree diagnostics can still
show readable entries but must report index findings and exit 3.

Conversion and mapped content comparison use strict block reads. A trailer size,
identifier, signature or CRC mismatch prevents the block from entering a conversion.
Keep typed failures independent of the display limit. A failed item read can produce
a skipped item, while an unreadable folder prevents publication even on resume.
Diagnostic scans may inspect damaged bytes but must preserve findings in the verdict.

Read-only modes reject conversion flags before opening inputs. Numeric options start with an
ASCII digit, parse fully, fit the destination range and obey option-specific zero rules.
NIDs are nonzero 32-bit values in decimal or `0x` hexadecimal. Padded decimal tokens stay decimal.
Reject empty file arguments and conflicting diagnostic actions. Preserve Unicode path display.
Usage, I/O, output and recovery failures exit 1. Unsupported input and explicit limits
exit 2. Corruption, findings and incomplete conversion exit 3. Source-phase provenance must reach
the CLI rather than guessing error classes from field names. An output's existence is not success.

<a id="verification"></a>
### Shared archive library in 1.2.7.0

The standalone wizard and CLI continue to use whole-mailbox conversion. Applications
linking `OST2PST::Converter` can use the additional [archive API](include/ost2pst/archive.h).
The caller owns the source catalog, selection policy, user authorization and destination
confirmation. It lends one stable reader at a time through a synchronous visitor.
The engine inspects ordered snapshots, records source-local identities, maps selected
items into volumes and verifies each output. Metadata lists can share one spillable
workspace. Selection sets and process memory must be measured separately.

Before writing a volume, reconcile selected IDs across all volumes with the source
metadata. Each duplicate must reference a retained item in the same volume, with a
matching nonempty fingerprint. The retained item may occur later in the same source
or in a later source. Both source ordinals and item IDs participate in the lookup.

Resume requires the ordered input identities and matching plan, volume, destination,
options and converter identity. Do not reuse a journal after changing the plan.
The `archive_interrupt` regression exercises interruption and recovery with disk-backed
metadata. The library adds no archive switches to the standalone executable.

Passing a non-null `measured` pointer to `archive::write` requests a size check.
This can build and verify a staged candidate. On recovery it returns the size of
the validated sealed or completed PST without publishing any remaining artifacts
or running completion cleanup. Pass a null pointer for an actual write.

## 8. Verification

### Public regressions

Build/test commands are in README. Default CTest covers all application/layer/process tests and
the synthetic truncation corpus without private samples or libpff. Generate a minimal failing test
before a bug fix, run affected tests after it and run the full applicable batch at completion.
The corpus tests original header prefixes, structural boundaries and deterministic seeded cuts
with per-process timeouts and diagnostic exit codes. A repaired-header cut must actually remove
referenced data; removing only free tail cannot be required to fail a structure check.

Run layer checks with Git Bash/ripgrep, format changed code and use `git diff --check`. Never
edit scripts during a running verification. Freeze scripts before batch commands. Retain one
authoritative log per command/revision/input locally; avoid copied dumps and repeat full scans
only when changed code, failure or new evidence makes prior results insufficient.

### External automated acceptance (Gate 1)

Reader/writer changes require independent evidence on a frozen authorized private input:

1. Reconcile complete folder/item/FAI/recipient/attachment/embedded populations and coverage.
2. Verify headers, all page/block CRCs/signatures, EOF, maps and every stored reference.
3. Compare actual source/output PCs, TCs (including zero-row schemas), named identities and
   recursive original values/payloads. Counts alone do not prove preservation.
4. Read through independent libpff APIs and compare complete exported trees/bytes. Exporter
   diagnostics are not silently ignored. The retained optional upstream exporter patch addresses
   a specifically observed unfilled-member-buffer read; do not broadly allowlist errors.
5. Measure whole-process time/peak working set separately from external comparison time; compare
   old/new executables on the same snapshot if the live mailbox changed.

`scripts/verify.sh` runs legacy build/self/empty/subset/external gates. `STRICT=1` fails missing
prerequisites as NOT VERIFIED; default nonstrict mode may finish with missing evidence and must
not be called complete acceptance. Inputs are supplied using `OST2PST_SAMPLE`, `ORACLE`,
`LIBPFF`, `SUBSET_FOLDER`, `BUILD`, `CONFIG` and `LOGDIR`. `LIBPFF` expects separately built
Windows libraries/tools under `third_party/libpff/vs2022/Release/x64` by default; the API probe
compile uses upstream headers in that checkout. Blank oracle and mailbox stay read-only.
The script owns its default outputs `$BUILD/m4-empty.pst` and `$BUILD/m5-subset.pst`.
Replacing an existing custom `CANDIDATE` or `SUBSET_CANDIDATE` requires `OVERWRITE=1`.
This flag never permits replacing the sample or oracle through an alias. A build configured
with `BUILD_TESTING=OFF` leaves the unit test result at NOT VERIFIED.

The Bash meta-test is opt-in via `OST2PST_EXTERNAL_GATE_TESTS=ON`, requires libpff/Git Bash and
uses a build directory under the source checkout. It creates logs/synthetic outputs under `build`.
It injects compile/early-exit/tree-count/prerequisite/collision faults into real gate runs.
Only those injected nested runs omit the repeated truncation corpus and explicitly record unit
scope NOT VERIFIED; the outer CTest and normal strict acceptance retain the full corpus.

`scripts/verify_full.py --help` lists the explicit full-gate input/tool options. Public standalone
tools are `tests/tools/verify_pst_refs.cpp`, `mapped_content_compare.cpp`,
`libpff_fai_compare.py` and `compare_export_trees.py`. Configure with
`-DOST2PST_BUILD_AUDIT_TOOLS=ON` to build `verify_pst_refs.exe` and `mapped_content_compare.exe`
against matching project libraries. The libpff API probe uses its own headers/libs.
The full gate also requires a source export baseline and its unmodified diagnostic log, created
with the same independently built exporter. No such private baseline or external binary is bundled.
Apply the optional exporter patch from the checkout root with
`git apply tests/tools/libpff-export-member-read.patch` after obtaining the matching upstream
source under `third_party/libpff`; upstream drift must be resolved rather than applying it blindly.
Some unchanged diagnostic literals name the original `docs/reference` extracts; obtain the
corresponding documents using THIRD_PARTY_NOTICES links instead of expecting bundled full texts.

### Outlook acceptance (Gate 2)

Test a separate copy of the verified candidate in Outlook and record pre-open hash, exact version,
folder tree/counts, representative sender/recipients/date/body, opening attachments, embedded/OLE
cases and restart/reopen. Outlook may rewrite the copy. Never open the immutable authority.
No repair prompt, duplicate/orphan content or root-opening failure is acceptable. SCANPST output
must be assessed rather than declared harmless without evidence. Local tests do not replace this
gate. Existing one-version acceptance does not automatically cover changed writer code.

### Free maps after Outlook writes

Keep the authoritative allocation bits and `cbAMapFree` in sync with the physical file.
[MS-PST 2.2.2.7.5](https://learn.microsoft.com/en-us/openspecs/office_file_formats/ms-pst/9054ab04-2bc4-4e3d-a1af-f72cd46394a1)
requires the periodic FMap pages and their checksums.
[MS-PST 2.6.1](https://learn.microsoft.com/en-us/openspecs/office_file_formats/ms-pst/9d2083cf-fd37-4a0d-b61a-d2ef10a89a04)
recommends leaving those pages unchanged after creation. The writer initializes all
496 external FMap slots to `0xFF`, including slots covering future growth. This external
fill is inferred from one sample, not in MS-PST or libpff notes. It matches an Outlook
16.0.20625.20254 store created with synthetic attachments. Readers still use the AMaps.

A PST that stored the final longest free runs and zeroed its unused FMap tail passed
its initial scan. Outlook subsequently changed AMaps and allocated new regions while
leaving every FMap unchanged. The stale bytes matched the offsets and both values in
every SCANPST `csFree` diagnostic. Test a fresh, closed copy both before and after
Outlook writes. Keep block reference findings separate and check them against the
original BBT and the graph reachable from the new NBT.

### Writer trap checklist (Gate 3)

- Both header CRC ranges, `rgnid` seeds, NameID registration and TC named-column/cell remapping.
- Required store/folder/receive/outgoing/template/queue structures; each folder's PC + three TCs
  share nidIndex. Reconcile against an Outlook-generated blank, not a mutated template.
- Allocation growth preserves AMap/PMap/FMap/FPMap, including deprecated fixed maps; BBT/NBT
  traversal alone does not visit them (MS-PST 2.2.2.7.5/6, 2.6.1.1.2).
- EOF backs advertised free regions, every stored reference resolves and cRef matches all uses.
- Output blocks use 64-byte footprints; CRC excludes padding. Tested output HN policy keeps
  nonfinal leaves at 8176 raw bytes and validates even heap offsets without fabricating allocations.
- Separate object and recipient EntryIDs, presence vs absence, Row Matrix boundaries, named-table
  schemas even when empty, required summary counts and explicit no-password store state.
- Interruption/recovery boundaries, durable outcomes, foreign-output refusal and corrupt-neighbor
  isolation continue to pass at CLI level; output I/O failure aborts instead of becoming an item skip.

## 9. Development workflow and extension points

Scope each change, identify its layer and smallest reproduction, obtain references before format
changes, implement, run targeted checks, then full applicable gates. Review actual diff and failure
propagation. Record exact revision/tool/input identity in private evidence and report what was not
verified. Direct author review and independent code review are distinct; neither substitutes for
Outlook observations. Keep logical commits and update these contracts with proven stable findings.

For a GUI, reuse CLI/core behavior and structured outcomes; leave format decoding out of UI code.
For broader input support, add profile-specific source-backed decode/refusal regressions before
changing dispatch. For capacity increases, test budgets/overflow/recovery and measure real whole
runs; do not infer large-store support from a small sample. For writer changes, renew Gates 1–3.
Use a separate local evidence area and respect the project's currently unspecified license.
