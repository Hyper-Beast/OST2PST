<a name="ost2pst"></a>

# Free OST to PST Converter for Windows — OST2PST

**Convert OST to PST without Outlook** using the Windows wizard or command line.
OST2PST is [open source](LICENSE) and works offline. It reads your local `.ost` file
and creates a new Unicode `.pst`. You don't need MAPI, an email account or an internet connection.

**OST2PST is free forever.** Convert as many files as you need, with no per-folder message limits.

[English](#quick-start) · [简体中文](#zh-cn) · [繁體中文](#zh-tw) · [日本語](#ja-jp) · [한국어](#ko-kr) · [Deutsch](#de-de) · [Español](#es-es) · [Français](#fr-fr) · [Italiano](#it-it) · [Português (Brasil)](#pt-br)

[Official Website](https://ost2pst.kirin.work/) · [User Guide](https://ost2pst.kirin.work/how-to-convert/) · [Command Line](https://ost2pst.kirin.work/command-line/) · [FAQ](https://ost2pst.kirin.work/faq/)

<a name="download-and-use-the-gui"></a>

## Quick Start

| Download | Windows x64 | Open the wizard |
| --- | --- | --- |
| **[Microsoft Store](https://apps.microsoft.com/detail/9PK80SGX7K82)** | Windows 10 1809 or later, Windows 11 | Launch **OST2PST** from Start. |
| **[Portable ZIP](https://github.com/Hyper-Beast/OST2PST/releases/latest)** | Windows 10 1607 or later, Windows 11 | Extract the ZIP and double-click `OST2PST.exe`. |

1. Close Outlook and make a copy of the OST file.
2. Drag the copy into the wizard and choose a new PST filename.
3. Start the conversion and check the report for skipped or failed items.

**Lost access to the original account?** You can [convert an orphaned OST without Outlook](https://ost2pst.kirin.work/without-outlook/)
if the [file format is supported](#features-and-scope). Only locally cached mail and attachments are available.

![OST2PST in English: select or drop an OST file to start the conversion wizard](https://raw.githubusercontent.com/Hyper-Beast/OST2PST/HEAD/docs/images/ost2pst-home-en.png)

## Free OST and PST viewer · MailArchive Pro 2.0

**Read and search all available mail for free, with no limits.** Open the original OST
or the PST you just created. You can start reading without converting anything or installing Outlook.
[MailArchive Pro](https://mailarchivepro.kirin.work/) is an optional Windows app from the same developer.

[Get it free on Microsoft Store](https://apps.microsoft.com/detail/9NF5LJNFHJBG?cid=ost2pst_github) · [Preview the viewer](https://raw.githubusercontent.com/Hyper-Beast/OST2PST/HEAD/docs/images/mailarchive-pro-preview-en.png) · [Compare editions](https://mailarchivepro.kirin.work/pricing/)

| MailArchive Pro feature | Free edition |
| --- | --- |
| Read and search OST, PST, MSG and EML files | **Free, unlimited** |
| Convert OST to PST, check, [repair](https://mailarchivepro.kirin.work/free-pst-repair/), [split and merge PSTs](https://mailarchivepro.kirin.work/free-pst-tools/) on the desktop | **Free, unlimited** |
| Search multiple mailboxes together | 2 at a time |
| Export messages to MSG, EML or PDF | 20 messages |
| Open or save attachments | 20 operations combined |
| Ask AI to search mail or run other metered tools | 50 operations. One question can trigger several operations. |

One lifetime purchase removes these limits. Existing lifetime unlocks stay valid after upgrading.
OST2PST works independently and converts entire supported mailboxes for free.

### Ask AI to find the answer in an attachment

Connect **Codex, Claude Desktop or DeepSeek Harness** to MailArchive Pro's
[19 local MCP tools](https://mailarchivepro.kirin.work/ai-mcp/#ai-tools).
In this example, none of the subjects mentions a fiber tester. A follow-up question
finds the price in a PDF and identifies the email it came from.

[![AI finds three parts inquiries, then cites the PDF containing the fiber tester price](https://raw.githubusercontent.com/Hyper-Beast/OST2PST/HEAD/docs/images/mailarchive-pro-ai-en.gif)](https://mailarchivepro.kirin.work/ai-mcp/#ai-demo)

MailArchive Pro processes mail locally. Your AI client may send results or message content
to its provider. Data retention and training use depend on its terms and your settings.

## Features and scope

- Converts actual folders, normal messages, folder-associated items (FAI), recipients,
  attachments and embedded messages, preserving available property/body/attachment bytes.
- Streams large values and shares output blocks only after an exact byte comparison.
  The workspace adapts to available RAM and spills large tables to disk.
- Supports unencoded Unicode OST files with 4 KiB pages and Unicode PST structures with
  512-byte pages. It rejects ANSI, WIP version 37 and nonzero `bCryptMethod` values.

Only locally cached content is available. OST2PST omits search definitions and preserves
opaque OLE and compressed RTF values without rendering them. Reports distinguish unknown
structures, gaps in the source and skipped items.

### Wizard settings and disk space

- **Language** — the wizard follows Windows and falls back to English. Choose **More → Language**
  to switch between English, Simplified or Traditional Chinese, Japanese, French, Italian,
  Spanish, German, Korean and Brazilian Portuguese.
- **Space** — before indexing, the wizard estimates space for temporary files and the new PST.
  For a **50 GiB** OST it suggests about **112.5 GiB free**. Compression, unused pages and
  duplicate blocks affect actual usage. If space is low, choose another drive or confirm to continue.
- **Stop and Resume** — Stop keeps the recovery files. Resume reuses them without repeating
  the space estimate. Keep the same OST, destination and converter version.

## Build from source and test

Use Windows x64, Visual Studio 2022 **Desktop development with C++** (C++20) and CMake 3.22+.
For Visual Studio 2026, use its bundled CMake with the Visual Studio 18 generator.
Tests require Python 3.8+. To skip them, configure with `-DBUILD_TESTING=OFF`.
`scripts/dev.cmd` finds Visual Studio or Build Tools via `vswhere`, preferring 2022 when both
versions are installed. Set `VSCDEV_BAT` for a custom installation.

```bat
scripts\dev.cmd cmake -S . -B build -A x64
scripts\dev.cmd cmake --build build --config Release --parallel 4
scripts\dev.cmd ctest --test-dir build -C Release --output-on-failure
```

The default build produces `ost2pst.exe` and `ostinfo.exe` in `build\Release`.
Install the x64 Visual C++ Redistributable if needed.

Public tests generate synthetic mailboxes in the build directory. Only the optional
[external tests](DEVELOPMENT.md#8-verification) with `-DOST2PST_EXTERNAL_GATE_TESTS=ON`
require Git Bash and a separate libpff build.

### Build the GUI from source

For a portable native wizard, configure a separate static-runtime build:

```bat
scripts\dev.cmd cmake -S . -B build-gui -A x64 -DOST2PST_BUILD_GUI=ON -DOST2PST_STATIC_RUNTIME=ON
scripts\dev.cmd cmake --build build-gui --config Release --parallel 4
scripts\dev.cmd ctest --test-dir build-gui -C Release --output-on-failure
python scripts\package_gui.py --build-dir build-gui --output dist\OST2PST-Windows-x64
```

The packaging script puts `OST2PST.exe`, documentation and licenses in the ZIP and refuses
to overwrite an existing folder or archive. The executable runs both the wizard and CLI
without a separate .NET or VC++ runtime installation. The wizard starts the same executable
in a background process for conversion. Its DPI APIs require Windows 10 1607 or later.
Native testing used Windows 11 x64. See the [Store MSIX build instructions](https://github.com/Hyper-Beast/OST2PST/blob/HEAD/store/README.md).

## Changes in 1.3.0.0

- Fixed an issue that could hide OLE attachments in Outlook. If an earlier export
  is missing these attachments, convert the original OST copy to a new PST.
- Improved checks for damaged source blocks, attachment references and attachment
  sizes. Folder export stops before replacing a destination when a required block
  fails validation.
- Fixed archive deduplication and resume handling, wizard completion messages,
  high-DPI layout and command-line handling of Unicode paths.

SCANPST can still report block reference findings after Outlook writes to a PST.
Keep the original OST and test a separate copy of the output. Finish interrupted
conversions with the original executable, paths and options before upgrading.

## Changes in 1.2.9.0

Folder conversion now stops before writing if a damaged mailbox index could hide
messages, even with `--force`. The `ostinfo --subset` and `--subtree` diagnostics
also flag incomplete indexes. If you previously exported a folder from a damaged
file, check the source copy with `--verify` before relying on that export.

For applications using the archive library, measuring a resumed volume no longer
publishes the PST or its reports.

Finish interrupted conversions with the original executable, paths and options before upgrading.

## Changes in 1.2.8.0

The wizard now highlights the optional free OST and PST viewer in all ten languages.
The link on the left opens the MailArchive Pro website. The link on the right opens
Microsoft Store. The conversion engine and command-line options are unchanged.

Finish interrupted conversions with the original executable, paths and options before upgrading.

## Changes in 1.2.7.0

This release preserves repeated parts of a message or attachment stream during conversion.
It checks nested block lengths before copying data and verifies the PST through the same
file handle used to write it. It also fixes reopening output paths at a Windows drive root.

Finish interrupted conversions with the original executable before upgrading. Keep the source
copy and the destination work directory together with the original options.

## Outlook compatibility mode

Try **Outlook compatibility mode (experimental)** only if Outlook cannot open or browse the
PST correctly or SCANPST reports structural errors. Keep the OST and first PST, then choose
a fresh destination.

- **Wizard** — enable the option on the destination page and confirm. It resets after each run.
- **CLI** — add `--outlook-compatibility` to a full conversion and repeat it with `--resume`.
  The report records `outlook_compatibility`.

This changes storage for large conversation indexes and projected Unicode attachment names
and MIME types. It can introduce other compatibility issues and increase file size because
ordinary payload blocks are written separately. Test a copy before relying on the result.

## CLI usage

Use an unchanged OST copy and an existing output directory. Quote paths containing spaces.
Full conversion requires a new destination and rejects `--force`. The examples use the
source build. With the portable ZIP, use `OST2PST.exe` directly. The separate `ostinfo.exe`
utility provides read-only diagnostics.

```bat
build\Release\ost2pst.exe "C:\Mail\source.ost" "C:\Export\mailbox.pst"
build\Release\ost2pst.exe --resume "C:\Mail\source.ost" "C:\Export\mailbox.pst"
build\Release\ost2pst.exe --dry-run "C:\Mail\source.ost"
build\Release\ost2pst.exe --verify "C:\Export\mailbox.pst"
build\Release\ostinfo.exe --inventory "C:\Mail\source.ost"
```

Run `OST2PST.exe --help` for all options, including empty-store generation and folder selection.
For a new full conversion, `--allow-low-space` lets you proceed despite the
[disk space warning](#wizard-settings-and-disk-space).

Use `--force` only with `--empty` or `--folder`. For folder selection, supply a normal
folder ID in decimal or with a hexadecimal `0x` prefix. Leading zeros alone still mean
decimal. The folder export defaults to 64 messages. Use `--max-messages` to set a
different positive limit. Choose one diagnostic action per `ostinfo` invocation.

If a source block fails its integrity check, folder export stops before replacing the
destination. Full conversion can skip a damaged message and publish the readable ones
with an incomplete report. Damage that prevents reading the folder hierarchy stops
publication. Use `--verify` to check blocks outside the selected content.

### Exit codes and reports

Check the exit code and report even if a PST exists. The file may be incomplete.

| Exit | Meaning |
| --- | --- |
| 0 | Complete conversion, clean verification or successful planning |
| 1 | Invalid usage, OS/file I/O or output/staging/recovery operation failure |
| 2 | Unsupported input format/encoding or explicit processing limit |
| 3 | Corrupt/truncated input, verification findings or incomplete conversion |

Both the wizard and CLI save per-item outcomes in `<output>.items.jsonl` and a summary
in `<output>.report.json`. The summary's `performance` object contains these fields.

| Field | Meaning |
| --- | --- |
| `wall_seconds` | Seconds in this invocation up to report preparation, after internal verification |
| `peak_working_set_bytes` | Peak resident memory of the converter process up to that point; `null` if measurement fails |
| `throughput_bytes_per_second` | Source OST bytes divided by `wall_seconds`; divide by 1,000,000 for MB/s |
| `resumed` | Whether this report was prepared during a resumed invocation |
| `scope` | `current_invocation_before_publication` |

Report time covers hashing, indexing, conversion, assembly and internal verification.
Whole invocation time also includes the final report flush, publication and cleanup.
On resume, measurements cover only the invocation preparing the report, so throughput is
`null`. Previously sealed reports retain their original measurements.

The report's `resources` object records `memory_limit_bytes`, `peak_managed_bytes` and
`scratch_spilled_bytes` for the managed workspace. The memory limit applies only to that
workspace. Spilled bytes accumulate across processing passes and can exceed peak disk usage.

### Resume an interrupted conversion

Keep `<output>.work` and run `--resume` with the same source, executable, paths and options.
The converter verifies their identities before reusing committed items.

<details>
<summary>Recovery from the folder count error in 1.1.1.0 and 1.1.2.0</summary>

`writer.folder.hidden_counts` in releases 1.1.1.0/1.1.2.0 could stop a conversion after all
items were committed. Full conversion now preserves existing nonzero folder hidden counts
when every normal item in that folder is retained with a known read state, and the source
total/unread counts match the committed population. It copies those values into the parent
hierarchy too. Changed populations or inconsistent counts are still refused; no hidden-item
classifier is guessed and no count is silently cleared.

For this error, the wizard and CLI also accept recovery data from the exact distributed
1.1.1.0 portable and 1.1.2.0 portable/Store executables, identified by SHA-256.
No other predecessor builds qualify. Recovery keeps the original manifest and all other
identity and file checks. It skips item extraction but still hashes the source, validates
the journal, rebuilds generated folder metadata and assembles and verifies the PST.

</details>

### Validation and troubleshooting

`--dry-run` checks structures and plans mailbox identities/coverage. It creates no files, does
not check every payload and does not test destination access. `--verify` checks supported
structures. For Unicode 512-byte PST files it also checks allocation against indexed blocks
and pages, the free-byte total, block reference counts and the normal and associated contents
rows against message IDs, parents, flags, projected sizes and conversation indexes
when that column exists. It compares hierarchy rows
with child folder properties such as names, classes and counts. For top-level messages it
checks attachment row IDs, projected Unicode filenames and MIME types, and the known
incompatible OLE storage reference produced by older builds. Full conversion also checks
the fresh layout and attachment metadata before publication. These checks do not compare all
source content or prove Outlook compatibility.

If verification reports `attachment.ole_nid`, convert the original OST again with this build
and a new output path. The OLE storage fix applies in both conversion modes.
For other Outlook errors, see [Outlook compatibility mode](#outlook-compatibility-mode).
Run SCANPST on a local copy of the new PST without repair before opening it in Outlook.
Keep the scan log, aggregate report and exact Outlook error separate. Redact private paths
and identifiers before sharing diagnostics.

## How it works

The reader is implemented in this project with reference to Microsoft's [MS-PST] specification
and [libyal/libpff](https://github.com/libyal/libpff), especially Joachim Metz's
[PFF format notes](https://github.com/libyal/libpff/blob/main/documentation/Personal%20Folder%20File%20(PFF)%20format.asciidoc)
for Unicode 4 KiB-page OST structures. Selected libpff/libfmapi source constants and behavior
were also consulted, with citations beside the relevant implementation. Thanks to Joachim Metz
and the libyal contributors for these references. Unknown fields in the notes remain unknown.

The reader decodes NDB pages/blocks and B-trees, then LTP heaps, property/table
contexts and named properties. The messaging layer constructs a mailbox manifest, assigns
stable destination identities and extracts each item. A transactional staging journal supports
recovery. The writer assembles a fresh PST, regenerates store-local references and allocation
maps, rereads the candidate and publishes outcomes. The dependency direction is
`CLI → Messaging → LTP → NDB → Utilities`, with Messaging also using the writer.

## Measured results

These measurements apply to the tested files and builds. See [Exit codes and reports](#exit-codes-and-reports)
for the difference between report time and whole invocation time.

### 2.635 GB OST

The first run used an unchanged, unencoded Unicode OST and writer revision `352157c`
(M6, Windows x64, MSVC 14.41 Release). The user supplied the hardware details after the run.
Timing excludes external verification.

| Measurement | Result |
| --- | ---: |
| Machine | AMD Ryzen 8845HS · 32 GB RAM · SSD |
| Input OST | 2,635,407,360 bytes (2.635 GB / 2.454 GiB) |
| Output PST, before Outlook opened it | 2,042,045,440 bytes (2.042 GB / 1.902 GiB) |
| Output/input ratio | 77.485% (22.515% smaller) |
| Whole conversion process | 197.928 s (3 min 17.928 s) |
| Throughput, input size / elapsed time | 13.315 MB/s (12.698 MiB/s) |
| Peak process working set | 97,513,472 bytes (93.0 MiB) |
| Actual folders / normal messages / FAI | 65 / 11,259 / 145 |
| Embedded messages / recipients / attachment objects | 150 / 54,904 / 18,946 |
| Available attachment payload | 1,942,542,046 bytes |
| Skipped or failed items | 0 |

Complete mapped comparisons and independent libpff API/export checks found zero byte
differences across 70,284 exported files and 2,639,753,214 compared bytes.

The adaptive-workspace retest completed all 11,404 items on the same input. PST size was
unchanged. Attachment, embedded message and recipient counts matched across the source,
committed items and reread PST. Hardware was unrecorded, so the timings cannot establish
a controlled speed comparison.

| Measurement | Adaptive-workspace retest |
| --- | ---: |
| Report time, before publication | 131.061 s |
| Report throughput | 20.108 MB/s |
| Whole invocation time | 158.614 s (2 min 38.614 s) |
| Whole invocation throughput | 16.615 MB/s |
| Peak process working set | 70,205,440 bytes (66.95 MiB) |
| Peak managed workspace | 45,877,776 bytes (43.75 MiB) |
| Scratch spilled bytes | 0 |

The retest passed internal verification. It did not repeat external content or Outlook checks
or exercise disk spill for larger tables.

### 26.253 GB OST

This run used a different mailbox snapshot from an earlier run on the same machine.
The report records `complete`, exit code `0` and internal verification `passed`.

| Measurement | Result |
| --- | ---: |
| Machine | Intel Core Ultra 5 235U · 16 GB RAM · SSD |
| Input OST | 26,252,746,752 bytes (26.253 GB / 24.450 GiB) |
| Output PST | 22,983,689,216 bytes (22.984 GB / 21.405 GiB) |
| Output/input ratio | 87.548% (12.452% smaller) |
| Actual folders / normal messages / FAI | 108 / 17,946 / 242 |
| Completed items | 18,188 / 18,188 |
| Embedded messages / recipients / attachment objects | 1,084 / 85,734 / 32,854 |
| Available attachment payload | 23,243,330,793 bytes |
| Skipped or failed items | 0 |
| Report time, before publication | 1,532.269 s (25 min 32.269 s) |
| Report throughput | 17.133 MB/s (16.340 MiB/s) |
| Whole invocation time | 1,895.122 s (31 min 35.122 s) |
| Whole invocation throughput | 13.853 MB/s (13.211 MiB/s) |
| Peak process working set | 447,881,216 bytes (427.13 MiB) |

Source, committed and output-verified object/attachment-byte counts agree in this report.
Independent content comparison and Outlook acceptance for this sample have not been recorded.

### Other observations

- A user reported a successful run with similar elapsed time on an Intel Core i5-1245U
  with 32 GB RAM and an SSD. No aggregate report was available to verify the measurements.
- In one spot check on **Microsoft 365 Outlook MSO 2609, Build 16.0.20430.20032, 64-bit**,
  formatting looked correct, attachments opened and the PST reopened after restarting Outlook.
  Other SCANPST diagnostics remain unresolved.

## Dependencies, references and license

OST2PST's own code and documentation are licensed under the [MIT License](LICENSE), allowing
use, modification and redistribution, including commercial use, with the copyright and permission
notice retained. Third-party materials retain their respective licenses; the optional libpff exporter
patch is LGPL-3.0-or-later and is not relicensed under MIT.

The core uses the C++ standard library and Windows APIs. It does not link libpff, libpst, pstsdk
or third-party zlib. Its CRC32, SHA-256 and RFC1950/1951 inflate implementations are in-tree.
Independent verification used a separate libpff installation. Its source headers specify
LGPL 3 or later and its format notes use GNU FDL 1.3 or later. The exporter patch retains
upstream notices. Full upstream libraries and reference documents are excluded.

See [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt) for component licenses and sources.
Contributors should start with [AGENT.md](AGENT.md) and [DEVELOPMENT.md](DEVELOPMENT.md).

## FAQ

<a name="is-ost2pst-permanently-free-are-there-any-conversion-or-email-limits"></a>

### Is there a free OST to PST converter with no email limits?

**Yes. OST2PST is permanently free.** You can export all supported messages in your OST
without installing Outlook. There are no trial quotas, per-folder message limits or caps
on the number of conversions. The source code is [MIT-licensed](LICENSE).

Format compatibility, available disk space and implementation resource limits still apply.
Free and unlimited conversion does not mean every file size or damaged file is guaranteed to work.

### Can I convert an orphaned OST file without Outlook, Exchange or the original account?

Yes, if the file uses a supported format and contains the data you need. OST2PST reads the
local OST directly, without Outlook, MAPI, an Exchange server connection or the original
mail account login. This includes an orphaned OST left after an account or profile is removed.

Only locally cached content can be converted. Mail that was never downloaded, or exists
only on the server, cannot be recovered from that OST.

### Does OST2PST support modern Unicode OST files from Outlook and Microsoft 365?

OST2PST supports the unencoded Unicode 4 KiB-page OST profile described in
[Features and scope](#features-and-scope), and writes a new Unicode PST.
This is the Hyper-Beast C++20 project; ANSI OST input is not supported.

Compatibility depends on the file's actual format and encoding, not just whether it came
from Outlook 2013, 2016, 2019, 2021 or Microsoft 365. Those product names are not a promise
that every OST variant is supported. See [Measured results](#measured-results) for recorded
tests and their limits.

### What does conversion preserve: folders, emails, attachments, contacts and calendars?

OST2PST converts actual folders, normal messages, folder-associated items, recipients,
attachments and embedded messages, preserving available property and body data.
Contacts, calendar entries and recurrence data are handled as stored mailbox properties;
this is not a guarantee that every item type or recurring appointment has been independently
validated in every Outlook version.

Content that was never cached cannot be recreated. Search definitions are excluded,
and output store identities and internal structures are regenerated.
Check the conversion result and reports for unsupported content, source gaps or skipped items.

### Can OST2PST decrypt encrypted OST files or repair a corrupt mailbox?

OST input with a nonzero encoding/encryption field (`bCryptMethod`) is currently refused.
OST2PST does not provide S/MIME decryption or rights-management unlocking.

It is a converter, not a general mailbox repair tool. Damaged or unsupported structures can
cause an incomplete result or a refusal. Keep an unchanged source copy and review the reports;
the existence of an output PST alone does not establish a successful conversion.

### Can OST2PST convert large OST files, such as 20 GB or 50 GB?

A recorded run converted a **26.25 GB OST into a 22.98 GB PST in about 31 minutes 35 seconds**
on an Intel Core Ultra 5 235U with 16 GB RAM and an SSD. It reported zero skipped or failed
items and passed internal verification; independent content comparison and Outlook acceptance
were not recorded for that sample. See [Measured results](#measured-results).

That is evidence for one file, not a guarantee for every 20 GB, 50 GB or larger mailbox.
Allow space for the output, temporary workspace and recovery data.
If interrupted, use **Resume** in the wizard or `--resume` with the same source, destination
and converter version.

### Does OST2PST upload confidential email or modify the original OST?

No. Conversion runs locally, reads the source without modifying it, and requires no internet
connection or account. OST2PST has no analytics or advertising SDK and does not send mailbox
data, file paths, reports or usage events to the developer.

The wizard shows a local MailArchive Pro card. Select the name to visit the website
or the Store link to open Microsoft Store. External links open only on request.
The Pro Store links use fixed campaign IDs so Microsoft can report referrals
from the wizard and this README. The links contain no mailbox data or file paths.
Outputs, reports and recovery files may contain sensitive data, so save them in a location
you control. See the [privacy policy](PRIVACY.md).

### How do I download and convert an OST without building from source?

Install [OST2PST from Microsoft Store](https://apps.microsoft.com/detail/9PK80SGX7K82),
or open the [latest GitHub Release](https://github.com/Hyper-Beast/OST2PST/releases/latest)
and download the Windows x64 ZIP from **Assets**, rather than either **Source code** archive.

Extract the ZIP and double-click `OST2PST.exe`. Select your OST, choose a new PST destination,
then start conversion and review the result. The portable release needs no separate .NET or
VC++ runtime installation. For automation, the same executable supports command-line use:
run `OST2PST.exe --help`. See [Download and use the GUI](#download-and-use-the-gui)
for Windows requirements.

### Do I need MailArchive Pro to convert all my emails? Can I preview mail in OST2PST?

**No. OST2PST converts all supported messages on its own.** Its wizard and CLI do not
include a preview pane. To read or search messages offline, see the
[MailArchive Pro website](https://mailarchivepro.kirin.work/).

## Guides in 10 languages

[English quick start](#quick-start) · [How to convert OST to PST for free](https://ost2pst.kirin.work/how-to-convert/) · [Convert without Outlook](https://ost2pst.kirin.work/without-outlook/)

<a name="zh-cn"></a>

### 简体中文 · 免费 OST 转 PST 工具，无需安装 Outlook

OST2PST 是一款适用于 Windows 的免费开源 OST 转 PST 工具。转换全程离线，无需登录原邮箱或上传文件，转换次数和每个文件夹的邮件数量都不限。

即使原账号已停用，也可以导出受支持的 OST 文件中已缓存的邮件和附件。只保存在服务器上的内容无法从 OST 恢复。

如果 Outlook 正在运行，请先关闭它。将 OST 副本拖入向导，选择一个新的 PST 文件名。转换完成后，查看报告中是否有跳过或失败的项目。

[官网下载](https://ost2pst.kirin.work/zh-cn/) · [转换教程](https://ost2pst.kirin.work/zh-cn/how-to-convert/) · [没有 Outlook 或原账号怎么办？](https://ost2pst.kirin.work/zh-cn/without-outlook/)

**[免费 OST / PST 邮件查看器 · MailArchive Pro 2.0](https://mailarchivepro.kirin.work/zh-cn/)**

无需安装 Outlook，也不用先转换。直接打开原始 OST 或转换后的 PST，查看和搜索全部可读邮件，免费，无任何限制。在桌面端将 OST 转为 PST，或检查、修复、拆分与合并 PST，均免费，无任何限制。

用 Codex、Claude Desktop 或 DeepSeek Harness 查找本机邮件、对比报价、整理附件。你可以随时取消任务。[观看 AI 查邮件演示](https://mailarchivepro.kirin.work/zh-cn/ai-mcp/#ai-demo)

免费版可同时查询 2 个邮箱，导出 20 封邮件，打开和保存附件共 20 次，另含 50 次计入额度的 AI 操作。一次买断即可解除上述免费版额度和联合查询数量限制，无需订阅。已购买永久解锁的用户更新后继续有效。

MailArchive Pro 在本机处理邮件，不会自行上传邮件或附件。AI 客户端可能将邮件内容发送给服务商。数据是否用于训练取决于服务条款和你的隐私设置。

[价格](https://mailarchivepro.kirin.work/zh-cn/pricing/) · [Microsoft Store](https://apps.microsoft.com/detail/9NF5LJNFHJBG?cid=ost2pst_github)

<a name="zh-tw"></a>

### 繁體中文 · 如何免費將 OST 轉成 PST

OST2PST 是適用於 Windows 的免費開放原始碼工具。無須安裝 Outlook、登入信箱或上傳檔案，就能離線將 OST 轉成 PST。不限轉換次數，也不限每個資料夾的郵件數量。

即使原帳號已停用，仍可匯出支援格式的 OST 檔案中已快取的郵件和附件。僅存於伺服器的內容無法從 OST 復原。

請先關閉 Outlook，將 OST 副本拖曳到精靈中，為新的 PST 指定檔名。完成後，請查看報告，確認是否有略過或轉換失敗的項目。

[官網下載](https://ost2pst.kirin.work/zh-tw/) · [轉換教學](https://ost2pst.kirin.work/zh-tw/how-to-convert/) · [未安裝 Outlook 時如何轉換？](https://ost2pst.kirin.work/zh-tw/without-outlook/)

**[免費 OST / PST 郵件檢視器 · MailArchive Pro 2.0](https://mailarchivepro.kirin.work/zh-tw/)**

無須安裝 Outlook，也不用先轉檔。直接開啟原始 OST 或轉換後的 PST，免費檢視及搜尋所有可讀郵件，無任何限制。在桌面版將 OST 轉為 PST，或檢查、修復、分割與合併 PST，均免費，無任何限制。

使用 Codex、Claude Desktop 或 DeepSeek Harness 搜尋本機郵件、比較報價、整理附件。你可以隨時取消工作。[觀看 AI 搜尋郵件示範](https://mailarchivepro.kirin.work/zh-tw/ai-mcp/#ai-demo)

免費版可同時搜尋 2 個信箱、匯出 20 封郵件、開啟與儲存附件共 20 次，另含 50 次計入額度的 AI 操作。一次買斷即可解除上述免費版額度和搜尋信箱數量限制，無須訂閱。已購買永久解鎖的使用者更新後繼續有效。

MailArchive Pro 在本機處理郵件，不會自行上傳郵件或附件。AI 用戶端可能將郵件內容傳送給服務供應商。資料是否用於訓練取決於服務條款和你的隱私設定。

[價格](https://mailarchivepro.kirin.work/zh-tw/pricing/) · [Microsoft Store](https://apps.microsoft.com/detail/9NF5LJNFHJBG?cid=ost2pst_github)

<a name="ja-jp"></a>

### 日本語 · Outlook なしで OST を PST に無料で変換する方法

OST2PST は Windows 用の無料のオープンソース変換ツールです。メールアカウントへのログインやファイルのアップロードは不要です。オフラインで変換でき、変換回数やフォルダーごとのメール件数に制限はありません。

元のアカウントが使えなくても、対応形式の OST に保存されているメールと添付ファイルを書き出せます。サーバーにしかないデータは復元できません。

Outlook を起動している場合は終了します。OST のコピーをウィザードにドラッグし、新しい PST のファイル名を指定します。変換後にレポートを開き、スキップされた項目や変換に失敗した項目がないか確認してください。

[ダウンロード](https://ost2pst.kirin.work/ja-jp/) · [変換手順](https://ost2pst.kirin.work/ja-jp/how-to-convert/) · [Outlook がない場合](https://ost2pst.kirin.work/ja-jp/without-outlook/)

**[無料の OST・PST メールビューアー · MailArchive Pro 2.0](https://mailarchivepro.kirin.work/ja-jp/)**

Outlook も事前の変換も不要です。元の OST や変換後の PST にある読み取り可能なメールをすべて無料・無制限で閲覧、検索できます。デスクトップでの OST から PST への変換や PST の検査、修復、分割、結合も無料・無制限です。

Codex、Claude Desktop、DeepSeek Harness でローカルのメールを検索し、見積もりを比較したり、添付ファイルを整理したりできます。処理はいつでもキャンセルできます。[AI でメールを探すデモを見る](https://mailarchivepro.kirin.work/ja-jp/ai-mcp/#ai-demo)

無料版では最大 2 個のメールボックスを同時に検索できます。メールの書き出しは 20 通、添付ファイルを開く操作と保存は合計 20 回、回数にカウントされる AI 操作は 50 回までです。買い切りで利用回数と同時検索数の制限を解除できます。定期購入は不要で、購入済みのライセンスは更新後も有効です。

MailArchive Pro はメールを端末内で処理し、メールや添付ファイルをアップロードしません。AI クライアントがメールの内容をサービス提供者に送信する場合があります。学習への利用は規約とプライバシー設定によります。

[料金](https://mailarchivepro.kirin.work/ja-jp/pricing/) · [Microsoft Store](https://apps.microsoft.com/detail/9NF5LJNFHJBG?cid=ost2pst_github)

<a name="ko-kr"></a>

### 한국어 · Outlook 없이 OST 파일을 PST로 무료 변환하는 방법

OST2PST는 Windows용 무료 오픈 소스 OST 변환기입니다. 메일 계정에 로그인하거나 파일을 업로드할 필요 없이 오프라인에서 변환할 수 있습니다. 변환 횟수와 폴더별 메일 수에 제한이 없습니다.

기존 계정에 접근할 수 없어도 지원되는 OST 파일에 저장된 메일과 첨부 파일을 내보낼 수 있습니다. 서버에만 있는 데이터는 복구할 수 없습니다.

Outlook이 실행 중이면 종료하세요. OST 파일의 복사본을 변환 마법사로 끌어다 놓고 새 PST 파일 이름을 지정하세요. 변환 후 보고서에서 건너뛴 항목이나 변환에 실패한 항목을 확인하세요.

[다운로드](https://ost2pst.kirin.work/ko-kr/) · [변환 방법](https://ost2pst.kirin.work/ko-kr/how-to-convert/) · [Outlook 없이 변환하기](https://ost2pst.kirin.work/ko-kr/without-outlook/)

**[무료 OST 및 PST 메일 뷰어 · MailArchive Pro 2.0](https://mailarchivepro.kirin.work/ko-kr/)**

Outlook 설치나 사전 변환 없이 원본 OST 또는 변환된 PST에서 읽을 수 있는 모든 메일을 무료로 제한 없이 열람하고 검색하세요. 데스크톱에서 OST를 PST로 변환하거나 PST를 검사, 복구, 분할, 병합하는 기능도 무료이며 제한이 없습니다.

Codex, Claude Desktop 또는 DeepSeek Harness로 로컬 메일을 찾고 견적을 비교하며 첨부 파일을 정리하세요. 작업은 언제든 취소할 수 있습니다. [AI 메일 검색 데모 보기](https://mailarchivepro.kirin.work/ko-kr/ai-mcp/#ai-demo)

무료 버전에서는 사서함 2개를 동시에 검색하고 메일 20개를 내보낼 수 있습니다. 첨부 파일 열기와 저장은 합계 20회, 횟수에 포함되는 AI 작업은 50회까지 가능합니다. 한 번 구매하면 사용량 및 동시 검색 제한이 해제됩니다. 구독이 필요 없으며 기존 영구 구매는 업데이트 후에도 유효합니다.

MailArchive Pro는 메일을 로컬에서 처리하며 메일이나 첨부 파일을 업로드하지 않습니다. AI 클라이언트가 메일 내용을 서비스 제공업체로 전송할 수 있습니다. 학습에 사용되는지는 약관 및 개인정보 설정에 따라 다릅니다.

[가격](https://mailarchivepro.kirin.work/ko-kr/pricing/) · [Microsoft Store](https://apps.microsoft.com/detail/9NF5LJNFHJBG?cid=ost2pst_github)

<a name="de-de"></a>

### Deutsch · OST kostenlos und ohne Outlook in PST umwandeln

OST2PST ist ein kostenloser Open-Source-Konverter für Windows. Er arbeitet offline, ohne Anmeldung oder Datei-Upload. Die Anzahl der Konvertierungen und der Nachrichten pro Ordner ist unbegrenzt.

Auch ohne Zugriff auf das ursprüngliche Konto können Sie lokal gespeicherte E-Mails und Anhänge aus einer unterstützten OST-Datei exportieren. Inhalte, die nur auf dem Server liegen, lassen sich daraus nicht wiederherstellen.

Schließen Sie Outlook, falls es läuft. Ziehen Sie eine Kopie der OST-Datei in den Assistenten und wählen Sie einen neuen PST-Dateinamen. Prüfen Sie anschließend im Bericht, welche Elemente übersprungen wurden oder Fehler verursacht haben.

[Download](https://ost2pst.kirin.work/de-de/) · [Schritt-für-Schritt-Anleitung](https://ost2pst.kirin.work/de-de/how-to-convert/) · [Konvertieren ohne Outlook](https://ost2pst.kirin.work/de-de/without-outlook/)

**[Kostenloser OST- und PST-Viewer · MailArchive Pro 2.0](https://mailarchivepro.kirin.work/de-de/)**

Öffnen Sie die ursprüngliche OST oder die konvertierte PST ohne Outlook. Sie können alle lesbaren E-Mails kostenlos und unbegrenzt lesen und durchsuchen, auch ohne vorherige Konvertierung. Auch die Umwandlung von OST in PST sowie das Prüfen, Reparieren, Teilen und Zusammenführen von PST-Dateien sind auf dem Desktop kostenlos und unbegrenzt.

Mit Codex, Claude Desktop oder DeepSeek Harness finden Sie lokale E-Mails, vergleichen Angebote und ordnen Anhänge. Aufträge lassen sich jederzeit abbrechen. [KI-Suche im Beispiel ansehen](https://mailarchivepro.kirin.work/de-de/ai-mcp/#ai-demo)

Kostenlos sind die gleichzeitige Suche in 2 Postfächern, der Export von 20 E-Mails, insgesamt 20 Vorgänge zum Öffnen oder Speichern von Anhängen und 50 gezählte KI-Aktionen. Ein einmaliger Kauf hebt diese Nutzungs- und Suchlimits dauerhaft auf. Es gibt kein Abo. Bestehende Käufe bleiben nach dem Update gültig.

MailArchive Pro verarbeitet E-Mails lokal und lädt keine Nachrichten oder Anhänge hoch. Ihr KI-Client kann E-Mail-Inhalte an den Anbieter senden. Ob dieser sie zum Training nutzen darf, hängt von den Bedingungen und Ihren Datenschutzeinstellungen ab.

[Preise](https://mailarchivepro.kirin.work/de-de/pricing/) · [Microsoft Store](https://apps.microsoft.com/detail/9NF5LJNFHJBG?cid=ost2pst_github)

<a name="es-es"></a>

### Español · Cómo convertir OST a PST gratis y sin Outlook

OST2PST es un conversor gratuito y de código abierto para Windows. Funciona sin conexión, sin iniciar sesión ni subir archivos. No hay límites de conversiones ni de mensajes por carpeta.

Aunque ya no tengas acceso a la cuenta original, puedes exportar los correos y adjuntos guardados en un archivo OST compatible. El archivo no permite recuperar datos que solo estén en el servidor.

Cierra Outlook si está abierto. Arrastra una copia del OST al asistente y elige un nombre nuevo para el PST. Al terminar, revisa el informe para ver si se omitió algún elemento o hubo errores.

[Descargar](https://ost2pst.kirin.work/es-es/) · [Guía paso a paso](https://ost2pst.kirin.work/es-es/how-to-convert/) · [Convertir sin Outlook](https://ost2pst.kirin.work/es-es/without-outlook/)

**[Visor de OST y PST gratuito · MailArchive Pro 2.0](https://mailarchivepro.kirin.work/es-es/)**

Abre el OST original o el PST convertido sin Outlook ni conversiones previas. Lee y busca todos los mensajes disponibles gratis y sin límites. La conversión de OST a PST y las funciones de comprobación, reparación, división y combinación de PST en el escritorio también son gratuitas y sin límites.

Usa Codex, Claude Desktop o DeepSeek Harness para buscar correos locales, comparar presupuestos y organizar adjuntos. Puedes cancelar las tareas en cualquier momento. [Ver cómo la IA busca correos](https://mailarchivepro.kirin.work/es-es/ai-mcp/#ai-demo)

La versión gratuita permite buscar en 2 buzones a la vez, exportar 20 mensajes, abrir o guardar adjuntos 20 veces en total y realizar 50 operaciones de IA sujetas al límite. Un pago único elimina estos límites de uso y búsqueda, sin suscripción. Las compras anteriores siguen vigentes después de actualizar.

MailArchive Pro procesa el correo en tu equipo y no sube mensajes ni adjuntos a Internet. Tu cliente de IA puede enviar correos al proveedor. Su uso para entrenamiento depende de las condiciones del servicio y de tu configuración de privacidad.

[Precios](https://mailarchivepro.kirin.work/es-es/pricing/) · [Microsoft Store](https://apps.microsoft.com/detail/9NF5LJNFHJBG?cid=ost2pst_github)

<a name="fr-fr"></a>

### Français · Convertir gratuitement un fichier OST en PST sans Outlook

OST2PST est un convertisseur libre et gratuit pour Windows. Il fonctionne hors ligne, sans connexion à un compte ni envoi de fichiers. Le nombre de conversions et le nombre de messages par dossier sont illimités.

Même si vous avez perdu l’accès au compte d’origine, vous pouvez exporter les messages et les pièces jointes enregistrés dans un fichier OST compatible. Les données présentes uniquement sur le serveur ne sont pas récupérables depuis ce fichier.

Fermez Outlook s’il est ouvert. Faites glisser une copie du fichier OST dans l’assistant et donnez un nom au nouveau fichier PST. Consultez ensuite le rapport pour repérer les éléments ignorés ou les erreurs de conversion.

[Télécharger](https://ost2pst.kirin.work/fr-fr/) · [Guide pas à pas](https://ost2pst.kirin.work/fr-fr/how-to-convert/) · [Convertir sans Outlook](https://ost2pst.kirin.work/fr-fr/without-outlook/)

**[Visionneuse OST et PST gratuite · MailArchive Pro 2.0](https://mailarchivepro.kirin.work/fr-fr/)**

Ouvrez le fichier OST d’origine ou le PST obtenu sans Outlook ni conversion préalable. Consultez et recherchez tous les messages lisibles gratuitement et sans limite. Sur ordinateur, la conversion OST en PST ainsi que la vérification, la réparation, le fractionnement et la fusion de PST sont aussi gratuits et illimités.

Avec Codex, Claude Desktop ou DeepSeek Harness, retrouvez des e-mails locaux, comparez des devis et classez vos pièces jointes. Vous pouvez annuler une tâche à tout moment. [Voir la recherche par IA en action](https://mailarchivepro.kirin.work/fr-fr/ai-mcp/#ai-demo)

La version gratuite permet de rechercher dans 2 boîtes à la fois, d’exporter 20 messages, d’ouvrir ou d’enregistrer des pièces jointes 20 fois au total et d’effectuer 50 opérations d’IA décomptées. Un achat unique lève ces limites d’utilisation et de recherche, sans abonnement. Votre achat à vie reste valable après la mise à jour.

MailArchive Pro traite vos messages sur votre PC et ne transfère ni e-mails ni pièces jointes en ligne. Votre client d’IA peut transmettre le contenu des messages au fournisseur. Son utilisation pour l’entraînement dépend des conditions du service et de vos paramètres de confidentialité.

[Tarifs](https://mailarchivepro.kirin.work/fr-fr/pricing/) · [Microsoft Store](https://apps.microsoft.com/detail/9NF5LJNFHJBG?cid=ost2pst_github)

<a name="it-it"></a>

### Italiano · Come convertire OST in PST gratis senza Outlook

OST2PST è un convertitore gratuito e open source per Windows. Funziona offline, senza accedere a un account o caricare file online. Non ci sono limiti al numero di conversioni o di messaggi per cartella.

Anche se non hai più accesso all’account originale, puoi esportare i messaggi e gli allegati salvati in un file OST compatibile. I dati presenti solo sul server non sono recuperabili dal file.

Chiudi Outlook se è aperto. Trascina una copia del file OST nella procedura guidata e scegli un nome per il nuovo file PST. Al termine, controlla il rapporto per individuare eventuali elementi ignorati o errori di conversione.

[Scarica](https://ost2pst.kirin.work/it-it/) · [Guida passo passo](https://ost2pst.kirin.work/it-it/how-to-convert/) · [Convertire senza Outlook](https://ost2pst.kirin.work/it-it/without-outlook/)

**[Lettore OST e PST gratuito · MailArchive Pro 2.0](https://mailarchivepro.kirin.work/it-it/)**

Apri l’OST originale o il PST convertito senza Outlook né conversioni preliminari. Leggi e cerca tutti i messaggi accessibili gratuitamente e senza limiti. Sul desktop anche la conversione da OST a PST e le funzioni di verifica, riparazione, divisione e unione dei PST sono gratuite e illimitate.

Con Codex, Claude Desktop o DeepSeek Harness puoi cercare email locali, confrontare preventivi e ordinare gli allegati. Puoi annullare le attività in qualsiasi momento. [Guarda la ricerca con IA in azione](https://mailarchivepro.kirin.work/it-it/ai-mcp/#ai-demo)

La versione gratuita consente di cercare in 2 caselle insieme, esportare 20 messaggi, aprire o salvare allegati 20 volte in totale ed eseguire 50 operazioni di IA conteggiate. Un acquisto unico rimuove questi limiti di utilizzo e ricerca, senza abbonamento. Gli acquisti permanenti precedenti restano validi dopo l’aggiornamento.

MailArchive Pro elabora la posta sul PC e non carica messaggi o allegati online. Il client di IA può inviare i messaggi al fornitore. Il loro uso per l’addestramento dipende dalle condizioni del servizio e dalle impostazioni sulla privacy.

[Prezzi](https://mailarchivepro.kirin.work/it-it/pricing/) · [Microsoft Store](https://apps.microsoft.com/detail/9NF5LJNFHJBG?cid=ost2pst_github)

<a name="pt-br"></a>

### Português (Brasil) · Como converter OST em PST grátis sem o Outlook

O OST2PST é um conversor gratuito e de código aberto para Windows. Ele funciona offline, sem precisar entrar na conta de e-mail ou enviar arquivos pela internet. Não há limite de conversões nem de mensagens por pasta.

Mesmo sem acesso à conta original, você pode exportar as mensagens e os anexos salvos em um arquivo OST compatível. Não é possível recuperar pelo OST os dados que estão apenas no servidor.

Feche o Outlook se estiver aberto. Arraste uma cópia do OST para o assistente e escolha um nome para o novo arquivo PST. Ao terminar, consulte o relatório para identificar itens ignorados ou falhas na conversão.

[Baixar](https://ost2pst.kirin.work/pt-br/) · [Guia passo a passo](https://ost2pst.kirin.work/pt-br/how-to-convert/) · [Converter sem o Outlook](https://ost2pst.kirin.work/pt-br/without-outlook/)

**[Visualizador gratuito de OST e PST · MailArchive Pro 2.0](https://mailarchivepro.kirin.work/pt-br/)**

Abra o OST original ou o PST convertido sem Outlook nem conversão prévia. Leia e pesquise todas as mensagens disponíveis de graça e sem limites. No computador, a conversão de OST para PST e as funções de verificar, reparar, dividir e mesclar arquivos PST também são gratuitas e ilimitadas.

Use o Codex, o Claude Desktop ou o DeepSeek Harness para encontrar e-mails locais, comparar orçamentos e organizar anexos. Você pode cancelar tarefas a qualquer momento. [Veja a pesquisa com IA em ação](https://mailarchivepro.kirin.work/pt-br/ai-mcp/#ai-demo)

A versão gratuita permite pesquisar em 2 caixas de correio ao mesmo tempo, exportar 20 mensagens, abrir ou salvar anexos 20 vezes no total e realizar 50 operações de IA contabilizadas. Uma compra única remove esses limites de uso e pesquisa, sem assinatura. Compras vitalícias anteriores continuam válidas após a atualização.

O MailArchive Pro processa os e-mails no seu computador e não envia mensagens nem anexos para a internet. Seu cliente de IA pode enviar mensagens ao provedor. O uso para treinamento depende dos termos do serviço e das suas configurações de privacidade.

[Preços](https://mailarchivepro.kirin.work/pt-br/pricing/) · [Microsoft Store](https://apps.microsoft.com/detail/9NF5LJNFHJBG?cid=ost2pst_github)
