"""M7 public CLI contract using synthetic stores, never a private mailbox."""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import zlib

parser = argparse.ArgumentParser()
parser.add_argument('--ost2pst', required=True)
parser.add_argument('--ostinfo', required=True)
parser.add_argument('--workdir', default='.')
parser.add_argument('--fixture-builder')
args, unittest_args = parser.parse_known_args()
OST2PST = str(Path(args.ost2pst).resolve())
OSTINFO = str(Path(args.ostinfo).resolve())
BUILDER = str(Path(args.fixture_builder).resolve()) if args.fixture_builder else None
WORK = Path(args.workdir).resolve()
WORK.mkdir(parents=True, exist_ok=True)


class CliContract(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='m7-cli-', dir=WORK)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.source = self.root / 'source with spaces.pst'
        result = self.run_cli('--empty', self.source)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.original = self.source.read_bytes()

    def run_cli(self, *arguments, reader=False):
        return subprocess.run([OSTINFO if reader else OST2PST, *map(str, arguments)],
                              cwd=self.root, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True, errors='replace', timeout=10)

    def expect(self, result, code, *texts):
        self.assertEqual(result.returncode, code, result.stdout)
        for text in texts:
            self.assertIn(text, result.stdout)

    def snapshot(self):
        return {p.relative_to(self.root).as_posix(): p.read_bytes() if p.is_file() else None
                for p in self.root.rglob('*')}

    def test_read_only_modes_create_nothing(self):
        output = self.root / 'existing.pst'
        output.write_bytes(b'EXISTING USER DATA')
        before = self.snapshot()
        self.expect(self.run_cli('--verify', self.source), 0, 'VERIFY RESULT: clean')
        # A blank store has no initialized Name-to-ID map; full-mode planning refuses it too.
        self.expect(self.run_cli('--dry-run', self.source), 3, 'mailbox.name_map')
        self.assertEqual(self.snapshot(), before)
        if BUILDER is None:
            self.skipTest('positive planning requires the synthetic content builder')
        generated = subprocess.run([BUILDER, str(self.source)], capture_output=True,
                                   text=True, cwd=self.root, timeout=10)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        before = self.snapshot()
        self.expect(self.run_cli('--dry-run', self.source), 0, 'DRY-RUN RESULT: planned')
        self.expect(self.run_cli('--verify', self.source), 0, 'VERIFY RESULT: clean')
        self.expect(self.run_cli('--dry-run', self.source), 0, 'normal=1')
        self.expect(self.run_cli('--dry-run', self.source, output), 0, 'not checked')
        self.assertEqual(self.snapshot(), before)
        output.unlink()
        before = self.snapshot()
        self.expect(self.run_cli('--dry-run', self.source, output), 0)
        self.assertEqual(self.snapshot(), before)
        self.expect(self.run_cli('--dry-run', self.source, self.root/'absent'/'out.pst'), 0)
        self.assertEqual(self.snapshot(), before)

    def test_unicode_paths_are_readable_and_reported(self):
        if BUILDER is None:
            self.skipTest('planning requires the synthetic content builder')
        source = self.root/'邮件源.pst'
        made = subprocess.run([BUILDER, str(source)], capture_output=True, timeout=10)
        self.assertEqual(made.returncode, 0)
        destination = self.root/'未创建的目录'/'结果.pst'
        before = self.snapshot()
        run = subprocess.run([OST2PST, '--dry-run', str(source), str(destination)],
                             cwd=self.root, capture_output=True, timeout=10)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn(str(destination), run.stdout.decode('utf-8'))
        self.assertEqual(self.snapshot(), before)

    def test_unicode_writer_diagnostics_preserve_paths_and_reason(self):
        target = self.root / '邮件📨.pst'
        made = subprocess.run([OST2PST, '--empty', target], capture_output=True, timeout=10)
        self.assertEqual(made.returncode, 0)
        self.assertIn(f'wrote {target}', made.stdout.decode('utf-8'))
        before = self.snapshot()
        blocked = subprocess.run([OST2PST, '--empty', target], capture_output=True, timeout=10)
        self.assertEqual(blocked.returncode, 1)
        self.assertIn(f'{target} already exists', blocked.stderr.decode('utf-8'))
        self.assertEqual(self.snapshot(), before)

    def test_empty_arguments_do_not_shift_output_or_overwrite(self):
        target = self.root / 'protected.pst'
        for options in (['--empty', '--force', '', target],
                        ['--empty', '--force', target, ''],
                        ['--folder', '0x8022', '--force', self.source, '', target],
                        ['--verify', self.source, '']):
            with self.subTest(options=options):
                target.write_bytes(b'KEEP')
                before = self.snapshot()
                self.expect(self.run_cli(*options), 1)
                self.assertEqual(self.snapshot(), before)

    def test_reader_rejects_ambiguous_actions_and_unused_options(self):
        for options in (['--probe', '--subset', '0x8022'],
                        ['--subtree', '0x8022', '--inventory'],
                        ['--subset', '0x8022', '--subtree', '0x8022'],
                        ['--subset', '0x8022', '--subset', '0x8022'],
                        ['--ltp', '--nid', '0'], ['--probe', '--nid', '0x8022'],
                        ['--ltp', '--nid', '0x8022', '--nid', '0x8022'],
                        ['--ndb', '--no-payloads'], ['--probe', '--no-verify-blocks'],
                        ['--ltp', '--max-messages', '5'], ['--ndb', '--max-block-verify', '4'],
                        ['--inventory', '--no-amap'], ['--probe', '--no-samples'],
                        ['--subtree', '0x8022', '--max-embedded-depth', '2']):
            with self.subTest(options=options):
                self.expect(self.run_cli(*options, self.source, reader=True), 1, 'ostinfo -')

    @unittest.skipUnless(BUILDER, 'requires the synthetic content builder')
    def test_folder_selection_requires_a_folder_and_accepts_padded_decimal(self):
        subprocess.run([BUILDER, self.source, '--complete', '3'], check=True,
                       capture_output=True, timeout=10)
        target = self.root / 'folder.pst'
        before = self.snapshot()
        self.expect(self.run_cli('--subset', '0x200024', self.source, reader=True),
                    1, 'no normal folder')
        self.expect(self.run_cli('--folder', '0x200024', self.source, target),
                    1, 'no normal folder')
        for command in (['--ltp', '--nid'], ['--subset'], ['--subtree']):
            with self.subTest(command=command):
                self.expect(self.run_cli(*command, '0xff82', self.source, reader=True),
                            1, '0xFF82')
        self.assertEqual(self.snapshot(), before)
        padded = f'{0x8082:08d}'
        self.expect(self.run_cli('--max-messages', '3', self.source, '--subset', padded,
                                 reader=True), 0, '3 messages read')
        self.expect(self.run_cli('--folder', padded, self.source, target), 0, '3 written')
        self.expect(self.run_cli('--ltp', self.source, '--nid', '0X8082', reader=True), 0)

    def test_platform_refusal_names_actual_field_and_byte(self):
        for offset, field in ((14, 'bPlatformCreate'), (15, 'bPlatformAccess')):
            data = bytearray(self.original)
            data[offset] = 0xFE
            self.source.write_bytes(data)
            for reader, mode in ((False, '--verify'), (True, '--probe')):
                self.expect(self.run_cli(mode, self.source, reader=reader), 2,
                            f'HEADER.{field}', f'offset=0x{offset:08X}', 'value=0xFE')

    def test_short_ansi_and_wip_refuse_exact_version(self):
        # [MS-PST] 2.2.2.1: version is in the shared first 12 bytes, before layout differs.
        for version in (14, 15, 37):
            with self.subTest(version=version):
                value = bytearray(self.original[:12])
                struct.pack_into('<H', value, 10, version)
                self.source.write_bytes(value)
                for arguments, reader in [(['--verify'], False), (['--probe'], True)]:
                    self.expect(self.run_cli(*arguments, self.source, reader=reader), 2,
                                'HEADER.wVer', f'value=0x{version:X}')
                target = self.root / 'absent.pst'
                self.expect(self.run_cli(self.source, target), 2, 'HEADER.wVer')
                self.assertFalse(target.exists())
                self.assertFalse(list(self.root.glob('*.ost2pst*')))

    def test_encoding_policy_names_exact_byte(self):
        # [MS-PST] 2.2.2.1 HEADER.bCryptMethod @ 0x201.
        for value in (1, 2, 0x10, 0xFF):
            with self.subTest(value=value):
                data = bytearray(self.original)
                data[0x201] = value
                self.source.write_bytes(data)
                self.expect(self.run_cli('--verify', self.source), 2,
                            'HEADER.bCryptMethod', f'value=0x{value:X}')

    def test_truncation_does_not_overwrite(self):
        output = self.root / 'protected.pst'
        output.write_bytes(b'KEEP')
        self.source.write_bytes(self.original[:-1])
        before = self.snapshot()
        for options in (['--verify'], ['--dry-run'], ['--folder', '0x8022', '--force']):
            argv = [*options, self.source]
            if '--folder' in options:
                argv.append(output)
            self.expect(self.run_cli(*argv), 3, 'ROOT.ibFileEof', 'truncated')
        self.expect(self.run_cli(self.source, self.root/'new.pst'), 3, 'ROOT.ibFileEof')
        self.assertEqual(self.snapshot(), before)

    def test_client_marker_is_independent_of_page_geometry(self):
        if BUILDER is None:
            self.skipTest('positive planning requires the synthetic content builder')
        subprocess.run([BUILDER, str(self.source)], check=True, capture_output=True)
        data = bytearray(self.source.read_bytes())
        for version in (23, 36):
            data[8:10] = b'SO'
            struct.pack_into('<H', data, 10, version)
            for offset, length in ((4, 471), (524, 516)):
                struct.pack_into('<I', data, offset, zlib.crc32(data[8:8+length], 0xffffffff) ^ 0xffffffff)
            self.source.write_bytes(data)
            for mode in ('--dry-run', '--verify'):
                with self.subTest(version=version, mode=mode):
                    if version == 23:
                        self.expect(self.run_cli(mode, self.source), 0,
                                    'DRY-RUN RESULT: planned' if mode == '--dry-run' else 'VERIFY RESULT: clean')
                    else:
                        self.expect(self.run_cli(mode, self.source), 3, 'HEADER.wVer', '512-byte pages')
        protected = self.root / 'protected.pst'
        protected.write_bytes(b'KEEP')
        before = self.snapshot()
        for mode in ('--ndb', '--ltp', '--inventory'):
            with self.subTest(reader=mode):
                self.expect(self.run_cli(mode, self.source, reader=True),
                            3, 'HEADER.wVer', '512-byte pages')
        for options in (['--folder', '0x8082', '--force', self.source, protected],
                        [self.source, self.root / 'wrong-version.pst']):
            with self.subTest(options=options):
                self.expect(self.run_cli(*options), 3, 'HEADER.wVer', '512-byte pages')
        self.assertEqual(self.snapshot(), before)

    @unittest.skipUnless(BUILDER, 'requires the synthetic content builder')
    def test_folder_corruption_is_an_input_failure_even_after_item_staging(self):
        subprocess.run([BUILDER, self.source, '--complete', '3'],
                       check=True, capture_output=True, timeout=10)
        data = bytearray(self.source.read_bytes())
        # The folder PC follows the hierarchy copy of the display name in this fixture.
        data[data.rindex('M7 synthetic corpus'.encode('utf-16-le'))] ^= 1
        self.source.write_bytes(data)
        target = self.root / 'unpublished.pst'
        for flags in ([], ['--resume']):
            with self.subTest(flags=flags):
                result = subprocess.run([OST2PST, '--events-json', *flags, self.source, target],
                                        cwd=self.root, capture_output=True, timeout=10)
                self.assertEqual(result.returncode, 3, result.stderr)
                events = [json.loads(line) for line in result.stdout.splitlines() if line]
                self.assertEqual(events[-1]['status'], 'failed')
                self.assertEqual(events[-1]['exit_code'], 3)
                error = events[-2]
                self.assertEqual(error['event'], 'error')
                self.assertEqual(error['scope'], 'input')
                self.assertEqual(error['field'], 'BLOCKTRAILER.dwCRC')
                self.assertGreater(error['offset'], 0)
                self.assertFalse(target.exists())
                self.assertFalse(Path(str(target) + '.report.json').exists())
                self.assertEqual(self.source.read_bytes(), data)

    @unittest.skipUnless(BUILDER, 'requires the synthetic content builder')
    def test_corrupt_blocks_cannot_be_reported_as_clean_or_republished(self):
        # Preserve all field lengths and references. Only the physical block check can
        # distinguish this content from valid mail. The other two messages are intact.
        made = subprocess.run([BUILDER, self.source, '--complete', '3'],
                              check=True, capture_output=True, timeout=10)
        blocks = json.loads(made.stdout)['blocks']
        original = self.source.read_bytes()
        protected = self.root / 'protected.pst'
        protected.write_bytes(b'KEEP')
        for name, marker in (('subject', 'Synthetic GUI item'.encode('utf-16-le')),
                             ('body', b'A\x00' * 64), ('attachment', b'Z' * 64)):
            data = bytearray(original)
            at = next(b['ib'] for b in blocks if marker in data[b['ib']:b['ib'] + b['cb']])
            data[data.index(marker, at)] ^= 1
            self.source.write_bytes(data)
            before = self.snapshot()
            with self.subTest(damage=name, reader='inventory'):
                self.expect(self.run_cli('--inventory', '--no-scan-blocks', self.source,
                                         reader=True), 3, 'BLOCKTRAILER.dwCRC')
            for mode, nid in (('--subset', '0x8082'), ('--subtree', '0x200024')):
                with self.subTest(damage=name, reader=mode):
                    self.expect(self.run_cli(mode, nid, self.source, reader=True),
                                3, 'BLOCKTRAILER.dwCRC', 'RESULT: findings present')
                    self.expect(self.run_cli(mode, nid, '--max-failures', '0', self.source,
                                             reader=True), 3, 'RESULT: findings present')
            with self.subTest(damage=name, mode='folder'):
                self.expect(self.run_cli('--folder', '0x8082', '--force', self.source, protected),
                            3, 'BLOCKTRAILER.dwCRC')
                self.assertEqual(self.snapshot(), before)
            with self.subTest(damage=name, mode='full'):
                output = self.root / (name + '.pst')
                self.expect(self.run_cli(self.source, output), 3, 'CONVERSION RESULT: incomplete')
                summary = json.loads(Path(str(output) + '.report.json').read_bytes())
                self.assertEqual(summary['converted_normal'], 2)
                self.assertEqual(summary['skipped_corrupt'], 1)
                outcomes = [json.loads(line) for line in
                            Path(str(output) + '.items.jsonl').read_bytes().splitlines()]
                bad = next(x for x in outcomes if x.get('source_nid') == 0x200024)
                self.assertEqual(bad['status'], 'skipped-corrupt')
                self.assertIn('BLOCKTRAILER.dwCRC', str(bad['diagnostics']))
                self.expect(self.run_cli('--verify', output), 0, 'VERIFY RESULT: clean')
                self.expect(self.run_cli('--resume', self.source, output), 3, 'recovered=3')
                self.assertEqual(self.source.read_bytes(), data)

    def test_dense_index_above_old_256_mib_budget(self):
        if BUILDER is None:
            self.skipTest('dense index requires the synthetic builder')
        subprocess.run([BUILDER, str(self.source), '--dense-index'], check=True, timeout=60)
        for mode, result in (('--verify', 'VERIFY RESULT: clean'), ('--dry-run', 'DRY-RUN RESULT: planned')):
            with self.subTest(mode=mode):
                run = subprocess.run([OST2PST, mode, str(self.source)], cwd=self.root,
                                     capture_output=True, text=True, timeout=60)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn(result, run.stdout)

    def test_low_space_override_only_applies_to_fresh_full_conversion(self):
        target = self.root / 'out.pst'
        before = self.snapshot()
        for other in (['--verify'], ['--dry-run'], ['--resume'], ['--empty'], ['--folder', '0x8022']):
            self.expect(self.run_cli('--allow-low-space', *other, self.source, target), 1,
                        'new full conversion only')
        self.assertEqual(self.snapshot(), before)

    def test_bad_header_crc_reports_corruption(self):
        data = bytearray(self.original)
        data[4] ^= 1
        self.source.write_bytes(data)
        self.expect(self.run_cli('--verify', self.source), 3, 'HEADER.dwCRCPartial')
        self.expect(self.run_cli('--probe', self.source, reader=True), 3, 'HEADER.dwCRCPartial')

    def test_bad_bbt_does_not_masquerade_as_unsupported_format(self):
        data = bytearray(self.original)
        # [MS-PST] 2.2.2.5: ROOT BREFBBT.ib is @ 0x0F0 in the Unicode header.
        root_ib = struct.unpack_from('<Q', data, 0x0F0)[0]
        data[root_ib] ^= 1
        self.source.write_bytes(data)
        output = self.root/'out.pst'
        before = self.snapshot()
        for reader, argv in ((False, ['--verify', self.source]),
                             (False, ['--folder', '0x8022', self.source, output]),
                             (False, [self.source, output]),
                             (True, ['--probe', self.source]),
                             (True, ['--ltp', self.source]),
                             (True, ['--inventory', self.source])):
            self.expect(self.run_cli(*argv, reader=reader), 3, 'BTPAGE.pageTrailer')
        self.assertEqual(self.snapshot(), before)

    @unittest.skipUnless(BUILDER, 'requires the synthetic content builder')
    def test_folder_refuses_partial_index_before_overwrite(self):
        made = subprocess.run([BUILDER, self.source, '--complete', '32'],
                              check=True, capture_output=True, timeout=10)
        output = self.root / 'protected.pst'
        self.expect(self.run_cli('--folder', '0x8082', self.source, output),
                    0, '32 written', 'CONVERSION RESULT: complete')
        for mode in ('--subset', '--subtree'):
            self.expect(self.run_cli(mode, '0x8082', self.source, reader=True), 0, 'RESULT: clean')
        data = bytearray(self.source.read_bytes())
        # The fourth leaf of this generated fixture contains normal messages.
        page = json.loads(made.stdout)['nbt'] + 4 * 512
        self.assertIn(struct.pack('<Q', 0x200044), data[page:page+512])
        data[page:page+512] = bytes(512)
        self.source.write_bytes(data)
        before = self.snapshot()
        self.expect(self.run_cli('--folder', '0x8082', '--force', self.source, output),
                    3, 'mailbox.index')
        for mode in ('--subset', '--subtree'):
            with self.subTest(mode=mode):
                self.expect(self.run_cli(mode, '0x8082', self.source, reader=True),
                            3, 'mailbox.index', 'RESULT: findings present')
        for command in (['--ltp', '--nid'], ['--subtree']):
            with self.subTest(command=command):
                self.expect(self.run_cli(*command, '0x200044', self.source, reader=True),
                            3, 'RESULT: findings present')
        self.assertEqual(self.snapshot(), before)

    def test_full_manifest_failure_is_input_error_without_staging(self):
        before = self.snapshot()
        self.expect(self.run_cli(self.source, self.root/'out.pst'), 3, 'mailbox.name_map')
        self.assertEqual(self.snapshot(), before)

    def test_read_only_flag_conflicts_are_usage_errors(self):
        for options in (['--verify', '--dry-run'], ['--verify', '--empty'],
                        ['--dry-run', '--resume'], ['--dry-run', '--force'],
                        ['--verify', '--folder', '0x8022'],
                        ['--dry-run', '--max-messages', '8']):
            with self.subTest(options=options):
                before = self.snapshot()
                self.expect(self.run_cli(*options, self.source), 1)
                self.assertEqual(self.snapshot(), before)
        self.expect(self.run_cli('--verify', self.source, 'extra.pst'), 1)
        self.expect(self.run_cli('--empty', self.source, 'extra.pst'), 1)

    def test_numeric_options_require_entire_unsigned_token(self):
        output = self.root / 'should-not-exist.pst'
        for value in ('-1', '+1', '8junk', '18446744073709551616',
                      ' 1', '\t1', '\r1', '\n1', '\v1', '\f1'):
            with self.subTest(value=value):
                before = self.snapshot()
                self.expect(self.run_cli('--folder', '0x8022', '--max-messages', value,
                                         self.source, output), 1)
                self.expect(self.run_cli('--folder', '0x8022junk', self.source, output), 1)
                self.expect(self.run_cli('--inventory', '--max-messages', value,
                                         self.source, reader=True), 1)
                self.assertEqual(self.snapshot(), before)

    def test_missing_input_is_io(self):
        for mode in ('--dry-run', '--verify'):
            self.expect(self.run_cli(mode, 'absent.ost'), 1, 'FileReader.open')


if __name__ == '__main__':
    unittest.main(argv=[__file__, *unittest_args])
