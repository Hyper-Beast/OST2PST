<a name="ost2pst"></a>

# OST2PST — Free OST to PST converter for Windows

> [!IMPORTANT]
> **OST2PST 1.3.1.0 is the final standalone release.** We will maintain the converter and develop new features in **[OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio)**. No further OST2PST updates are planned. The existing [downloads](#quick-start), [CLI instructions](#cli-usage) and source code remain available.
>
> **[Get OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio/releases/latest)** for free, open-source OST to PST conversion, direct OST and PST viewing, full-text search, bulk attachment extraction, PDF, EML and MSG export, and PST repair, splitting and merging. No Outlook installation or mailbox upload is required.

Convert a local Outlook `.ost` file to a new Unicode `.pst` with a Windows wizard or
the command line. **No Outlook installation, account sign-in or internet connection
is required.** OST2PST is [open source](LICENSE) and permanently free.
Full conversions have no trial quotas or per-folder message caps.

[English](#quick-start) · [简体中文](#zh-cn) · [繁體中文](#zh-tw) · [日本語](#ja-jp) · [한국어](#ko-kr) · [Deutsch](#de-de) · [Español](#es-es) · [Français](#fr-fr) · [Italiano](#it-it) · [Português (Brasil)](#pt-br)

[Website](https://ost2pst.kirin.work/) · [User guide](https://ost2pst.kirin.work/how-to-convert/) · [CLI](#cli-usage) · [Troubleshooting](#validation-and-troubleshooting) · [Release notes](https://github.com/Hyper-Beast/OST2PST/releases)

❤️ If OST2PST helped you, you can support ongoing work on OpenMailStudio through **[PayPal](https://paypal.me/KirinH93)** or **[Ko-fi](https://ko-fi.com/hyperbeast)**. Donations are optional.

<a name="download-and-use-the-gui"></a>

## Quick Start

| Download | Windows x64 | How to start |
| --- | --- | --- |
| **[Microsoft Store](https://apps.microsoft.com/detail/9PK80SGX7K82)** | Windows 10 version 1809 or later, Windows 11 | Open **OST2PST** from Start. |
| **[Portable ZIP](https://github.com/Hyper-Beast/OST2PST/releases/latest)** | Windows 10 version 1607 or later, Windows 11 | Under **Assets**, download the Windows x64 ZIP. Extract it and run `OST2PST.exe`. |

1. Close Outlook if it is running. Make a copy of the OST and keep the original unchanged.
2. Drop the copy into the wizard or select it with the file picker.
3. Choose a **new PST filename** in a folder you control and start the conversion.
4. Check the result and [reports](#exit-codes-and-reports) for skipped or failed items
   before relying on the PST.

### Can I convert an orphaned OST to PST without Outlook or my Exchange account?

Yes. Use the [wizard](#quick-start) or [command line](#cli-usage) on a local copy in a
[supported format](#features-and-scope). Only data already cached in the OST is available.
See the [offline conversion guide](https://ost2pst.kirin.work/without-outlook/).

### Is there a free export limit per folder?

No. The wizard and CLI both support full conversion without a license key or message quota.
Check [disk space](#wizard-settings-and-disk-space) before starting and review the
[conversion report](#exit-codes-and-reports) for missing or unreadable items.

![OST2PST wizard with the option to select or drop an OST file](https://raw.githubusercontent.com/Hyper-Beast/OST2PST/HEAD/docs/images/ost2pst-home-en.png)

### Wizard settings and disk space

- **Language** — The wizard follows Windows. Use **More → Language** to switch languages.
- **Disk space** — Allow roughly 2.25 times the OST size on the destination drive for
  temporary files and output. A 50 GiB OST may need about 112.5 GiB free. Actual usage varies.
- **Privacy** — Conversion reads the source without modifying it or sending mail to the
  developer. The PST, reports and recovery files can contain sensitive data. Check folder
  permissions and cloud sync settings. See the [privacy policy](PRIVACY.md).

### Resume an interrupted conversion

**Finish interrupted conversions before upgrading.** Keep the source copy and executable
unchanged. Leave the `<output>.work` directory beside the destination PST.
Choose **Resume** or run `--resume` with the same paths and conversion options.
The converter checks their identities before reusing committed items.

Delete recovery files only when you no longer need to resume. For the older
`writer.folder.hidden_counts` error, see [predecessor recovery](DEVELOPMENT.md#predecessor-recovery).

<a name="how-it-works"></a>

## Features and scope

| Area | What to expect |
| --- | --- |
| File formats | Reads unencoded Unicode OST files with 4 KiB pages and Unicode PST structures with 512-byte pages. Rejects ANSI, WIP version 37 and nonzero `bCryptMethod` values. |
| Mailbox contents | Preserves physical folders, messages, folder-associated items, recipients, attachments, embedded messages and available body and property data. Search definitions are excluded. |
| Special items | Copies stored contact and calendar properties. Recurrence behavior can vary in Outlook. OLE objects and compressed RTF are preserved as data without rendering. |
| Large files | Streams large values, adjusts memory use and moves temporary data to disk. Format, memory and disk limits still apply. |

OST2PST cannot decrypt protected mail or repair a damaged mailbox. A corrupt item
may be skipped. Damage to the folder hierarchy can stop conversion entirely.

## CLI usage

Run these examples in Command Prompt from the extracted ZIP directory. Create
the output directory first. Each example shows a separate action.

```bat
OST2PST.exe --dry-run "C:\Mail\source.ost"
OST2PST.exe "C:\Mail\source.ost" "C:\Export\mailbox.pst"
OST2PST.exe --verify "C:\Export\mailbox.pst"
```

If the conversion was interrupted, [resume](#resume-an-interrupted-conversion) it with
`OST2PST.exe --resume "C:\Mail\source.ost" "C:\Export\mailbox.pst"`.

| Option | Behavior |
| --- | --- |
| `--dry-run` | Checks the source and plans conversion without writing files. It skips payload checks and destination access tests. |
| `--verify` | Checks supported file structures without modifying the file. Content equivalence and Outlook compatibility need separate checks. |
| `--allow-low-space` | Overrides the disk space estimate for a new full conversion. Running out of space can still interrupt the job. |
| `--folder NID` | Exports one folder. Supply a decimal ID or a hexadecimal ID prefixed with `0x`. The default is 64 messages. Set `--max-messages N` to change it. |
| `--force` | Allows replacement only with `--empty` or `--folder`. Full conversion always requires a new destination. |

Run `OST2PST.exe --help` for all options or see the [command-line guide](https://ost2pst.kirin.work/command-line/).
The [source build](#build-from-source-and-test) also includes `ostinfo.exe` for read-only
diagnostics, such as `ostinfo.exe --inventory "C:\Mail\source.ost"`.

### Exit codes and reports

Full conversions write a summary to `<output>.report.json` and individual outcomes
to `<output>.items.jsonl`. A PST can exist even when the conversion is incomplete.

| Exit | Meaning |
| --- | --- |
| `0` | Complete conversion, successful planning or clean verification |
| `1` | Invalid arguments, I/O error or failure during staging, recovery or publication |
| `2` | Unsupported input format, encoding or processing limit |
| `3` | Corrupt or truncated input, verification findings or incomplete conversion |

In the summary, `performance.wall_seconds` excludes publication and cleanup.
Reports prepared during resume have `null` throughput. The `resources` object tracks
the managed workspace. Use `performance.peak_working_set_bytes` for process memory.

<a name="faq"></a>

## Validation and troubleshooting

**Missing mail or attachments?** Check the item report for skipped entries and the summary
for source gaps. If an earlier export hides OLE attachments or verification reports
`attachment.ole_nid`, convert the original OST copy again to a new PST with the latest release.

**Did a folder export stop?** Run `--verify` on the source copy. An incomplete index or a
damaged required block stops folder export before it replaces an existing file,
even with `--force`.

**Did Outlook or SCANPST report an error?** Keep an untouched export. Scan a separate,
closed copy without repair before opening it in Outlook. SCANPST can still report
block reference issues after Outlook writes to the file. The cause remains unresolved.

For help, see the [FAQ](https://ost2pst.kirin.work/faq/) or [open an issue](https://github.com/Hyper-Beast/OST2PST/issues).
Include the converter version, Outlook version and redacted error text.
**Never post mailbox files, reports, email addresses or private paths in a public issue.**

### Outlook compatibility mode

If Outlook cannot open or browse the PST correctly, or SCANPST reports structural
errors, try **Outlook compatibility mode (experimental)** on a fresh destination.
Keep the first PST for comparison.

- In the wizard, enable the option on the destination page. It resets after each run.
- In the CLI, add `--outlook-compatibility` to a full conversion and repeat it on resume.

This changes how large conversation indexes and attachment metadata are stored.
The output may be larger and other compatibility problems can occur. Test a copy.

## Measured results

Two earlier Windows x64 runs completed with no skipped or failed items. Times cover
the whole conversion process. Results depend on the mailbox, hardware and build.

| OST → PST | Items | Time | Peak working set |
| --- | ---: | ---: | ---: |
| 2.635 GB → 2.042 GB | 11,404 | 3 min 18 s | 93 MiB |
| 26.253 GB → 22.984 GB | 18,188 | 31 min 35 s | 427 MiB |

Independent libpff checks on the smaller sample found no byte differences across
70,284 exported files. The larger sample passed internal verification. Independent
content comparison and Outlook acceptance were not recorded for that run.

<a name="optional-ost-and-pst-viewer"></a>

## Should I use OST2PST or OpenMailStudio?

For new work, start with [OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio). It integrates the OST2PST conversion engine and receives future updates. If your scripts use the OST2PST command line, keep the standalone executable. Finish any interrupted conversion with the same executable and settings that started it.

| What you want to do | Where to start |
| --- | --- |
| Convert a supported OST to a new Unicode PST or select specific folders and messages | [OpenMailStudio conversion guide](https://github.com/Hyper-Beast/OpenMailStudio#how-do-i-convert-ost-to-pst-for-free) |
| Keep an existing OST2PST script, verify a PST from the command line or resume a standalone conversion | [OST2PST quick start](#quick-start) and [CLI examples](#cli-usage) |
| Read an orphaned OST, open an old PST backup, search several mailboxes or preview MSG and EML files without Outlook | [OpenMailStudio viewer and screenshots](https://github.com/Hyper-Beast/OpenMailStudio#readme) |
| Extract attachments in bulk, export messages as PDF, EML or MSG, convert selected OST folders, or check, repair, split or merge PST files | [OpenMailStudio user guide](https://github.com/Hyper-Beast/OpenMailStudio/blob/main/docs/usage.md) |

Both applications run offline on Windows. OpenMailStudio is free and open source, with no trial expiration, paid upgrades or export quotas. File format and resource limits apply. Neither application can retrieve messages that were never cached in an OST. The conversion measurements above are for OST2PST.

[Download OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio/releases/latest) · [Supported formats and limitations](https://github.com/Hyper-Beast/OpenMailStudio#what-outlook-file-formats-are-supported)

## Build from source and test

Use Windows x64, the Visual Studio C++ workload and Python 3.8+ for tests.
Use CMake 3.22+ with VS 2022 or the bundled CMake with VS 2026.
Run from the repository root in Command Prompt.

```bat
scripts\dev.cmd cmake -S . -B build -A x64
scripts\dev.cmd cmake --build build --config Release --parallel 4
scripts\dev.cmd ctest --test-dir build -C Release --output-on-failure
```

The default build places `ost2pst.exe` and `ostinfo.exe` in `build\Release`.
Public tests generate synthetic data. See [verification](DEVELOPMENT.md#verification)
for optional external checks.

### Build the GUI from source

Use a separate static-runtime build for the combined wizard and CLI.

```bat
scripts\dev.cmd cmake -S . -B build-gui -A x64 -DOST2PST_BUILD_GUI=ON -DOST2PST_STATIC_RUNTIME=ON
scripts\dev.cmd cmake --build build-gui --config Release --parallel 4
scripts\dev.cmd ctest --test-dir build-gui -C Release --output-on-failure
python scripts\package_gui.py --build-dir build-gui --output dist\OST2PST-Windows-x64
```

The packaging script requires a new folder and ZIP path. The portable executable
needs no separate .NET or Visual C++ runtime installation.
See [Store packaging](https://github.com/Hyper-Beast/OST2PST/blob/HEAD/store/README.md)
for MSIX builds.

## Dependencies, references and license

OST2PST uses C++20 and Windows APIs. The implementation draws on
[MS-PST](https://learn.microsoft.com/en-us/openspecs/office_file_formats/ms-pst/)
and the [libpff format notes](https://github.com/libyal/libpff/blob/main/documentation/Personal%20Folder%20File%20%28PFF%29%20format.asciidoc).
The converter runs without libpff.

Project code and documentation use the [MIT License](LICENSE). Third-party materials
retain their own licenses, including LGPL-3.0-or-later for the optional libpff exporter
patch. See [third-party notices](THIRD_PARTY_NOTICES.txt), the [development guide](DEVELOPMENT.md)
and [contributor instructions](AGENT.md).

## Guides in 10 languages

[English quick start](#quick-start)

<a name="zh-cn"></a>

### 简体中文 · 免费将 OST 转为 PST

> OST2PST 将不再更新。后续维护和新功能都集中在功能更丰富的 [OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio/blob/main/docs/i18n/README.zh-CN.md)。现有版本仍可免费下载和使用。

无需安装 Outlook 或登录原邮箱。如果 Outlook 正在运行，请先关闭它。将 OST 副本拖入向导，选择新的 PST 文件名。转换仅包含本地缓存的内容，完成后请查看报告，确认是否有跳过或失败的项目。

[下载](https://ost2pst.kirin.work/zh-cn/) · [转换教程](https://ost2pst.kirin.work/zh-cn/how-to-convert/)

<a name="zh-tw"></a>

### 繁體中文 · 免費將 OST 轉成 PST

> OST2PST 將不再更新。後續維護和新功能都會集中在功能更完整的 [OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio/blob/main/docs/i18n/README.zh-TW.md)。現有版本仍可免費下載使用。

無須安裝 Outlook 或登入原信箱。若 Outlook 正在執行，請先關閉。將 OST 副本拖曳到精靈中，為新的 PST 指定檔名。轉換僅包含本機快取的內容，完成後請查看報告，確認是否有略過或失敗的項目。

[下載](https://ost2pst.kirin.work/zh-tw/) · [轉換教學](https://ost2pst.kirin.work/zh-tw/how-to-convert/)

<a name="ja-jp"></a>

### 日本語 · OST を PST に無料で変換

> OST2PST の更新は終了しました。今後の保守と機能追加は、より多機能な [OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio/blob/main/docs/i18n/README.ja-JP.md) で行います。従来版は引き続き無料でダウンロードできます。

Outlook のインストールや元のアカウントへのログインは不要です。Outlook を閉じ、OST のコピーをウィザードにドラッグして、新しい PST のファイル名を指定します。変換できるのはローカルに保存された内容だけです。完了後、レポートでスキップされた項目や変換に失敗した項目を確認してください。

[ダウンロード](https://ost2pst.kirin.work/ja-jp/) · [変換手順](https://ost2pst.kirin.work/ja-jp/how-to-convert/)

<a name="ko-kr"></a>

### 한국어 · OST를 PST로 무료 변환하기

> OST2PST 업데이트가 종료되었습니다. 앞으로는 더 많은 기능을 제공하는 [OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio/blob/main/docs/i18n/README.ko-KR.md)에서 유지 관리와 기능 개발을 계속합니다. 기존 버전은 계속 무료로 다운로드할 수 있습니다.

Outlook을 설치하거나 기존 계정에 로그인할 필요가 없습니다. Outlook을 닫고 OST 복사본을 마법사로 끌어다 놓은 다음 새 PST 파일 이름을 지정하세요. 로컬에 저장된 내용만 변환됩니다. 완료되면 보고서에서 건너뛴 항목이나 실패한 항목을 확인하세요.

[다운로드](https://ost2pst.kirin.work/ko-kr/) · [변환 방법](https://ost2pst.kirin.work/ko-kr/how-to-convert/)

<a name="de-de"></a>

### Deutsch · OST kostenlos in PST umwandeln

> Für OST2PST sind keine weiteren Updates geplant. Wartung und neue Funktionen konzentrieren sich auf das umfangreichere [OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio/blob/main/docs/i18n/README.de-DE.md). OST2PST bleibt kostenlos verfügbar.

Sie benötigen weder Outlook noch Zugriff auf das ursprüngliche Konto. Schließen Sie Outlook,
ziehen Sie eine Kopie der OST-Datei in den Assistenten und wählen Sie einen neuen PST-Dateinamen.
Nur lokal gespeicherte Daten werden übernommen. Prüfen Sie den Bericht auf übersprungene
Elemente und Fehler.

[Download](https://ost2pst.kirin.work/de-de/) · [Anleitung](https://ost2pst.kirin.work/de-de/how-to-convert/)

<a name="es-es"></a>

### Español · Convertir OST a PST gratis

> OST2PST ya no recibirá actualizaciones. El mantenimiento y las nuevas funciones se centrarán en [OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio/blob/main/docs/i18n/README.es-ES.md), que ofrece más herramientas. OST2PST seguirá disponible gratis.

No necesitas instalar Outlook ni acceder a la cuenta original. Cierra Outlook, arrastra una
copia del OST al asistente y elige un nombre nuevo para el PST. Solo se convierten los datos
guardados en el equipo. Revisa el informe para ver si se omitieron elementos o hubo errores.

[Descargar](https://ost2pst.kirin.work/es-es/) · [Guía paso a paso](https://ost2pst.kirin.work/es-es/how-to-convert/)

<a name="fr-fr"></a>

### Français · Convertir gratuitement un fichier OST en PST

> OST2PST ne recevra plus de mises à jour. La maintenance et les nouvelles fonctionnalités se poursuivent dans [OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio/blob/main/docs/i18n/README.fr-FR.md), qui offre davantage d’outils. OST2PST reste disponible gratuitement.

Vous pouvez convertir vos données locales sans installer Outlook ni accéder au compte
d’origine. Fermez Outlook, faites glisser une copie du fichier OST dans l’assistant et
choisissez un nouveau nom pour le fichier PST. Consultez le rapport pour repérer les
éléments ignorés ou les erreurs de conversion.

[Télécharger](https://ost2pst.kirin.work/fr-fr/) · [Guide pas à pas](https://ost2pst.kirin.work/fr-fr/how-to-convert/)

<a name="it-it"></a>

### Italiano · Convertire OST in PST gratis

> OST2PST non riceverà altri aggiornamenti. La manutenzione e le nuove funzionalità si concentreranno su [OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio/blob/main/docs/i18n/README.it-IT.md), che offre più strumenti. OST2PST resterà disponibile gratuitamente.

Non serve installare Outlook né accedere all’account originale. Chiudi Outlook, trascina
una copia del file OST nella procedura guidata e scegli un nuovo nome per il file PST.
Vengono convertiti solo i dati salvati sul computer. Controlla il rapporto per individuare
eventuali elementi ignorati o errori.

[Scarica](https://ost2pst.kirin.work/it-it/) · [Guida passo passo](https://ost2pst.kirin.work/it-it/how-to-convert/)

<a name="pt-br"></a>

### Português (Brasil) · Converter OST em PST grátis

> O OST2PST não receberá mais atualizações. A manutenção e os novos recursos ficarão concentrados no [OpenMailStudio](https://github.com/Hyper-Beast/OpenMailStudio/blob/main/docs/i18n/README.pt-BR.md), que oferece mais ferramentas. O OST2PST continuará disponível gratuitamente.

Não é preciso instalar o Outlook nem entrar na conta original. Feche o Outlook, arraste
uma cópia do arquivo OST para o assistente e escolha um novo nome para o PST. Só os dados
salvos no computador são convertidos. Consulte o relatório para verificar se houve itens
ignorados ou erros.

[Baixar](https://ost2pst.kirin.work/pt-br/) · [Guia passo a passo](https://ost2pst.kirin.work/pt-br/how-to-convert/)
