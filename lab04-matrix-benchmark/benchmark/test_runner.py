import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

import runner

GOOD = ('matrix_size=65\nthreads=1\nchecksum=09284bcb8d0d3932\n'
        'elapsed_s=0.1\ncpu_s=0.09\nvoluntary_switches=0\ninvoluntary_switches=1\n')


class RunnerTests(unittest.TestCase):
    def test_parse(self):
        self.assertEqual(runner.parse_output(GOOD)['matrix_size'], 65)

    def test_bad_measurements(self):
        for text in (GOOD.replace('cpu_s=0.09\n', ''), GOOD + 'threads=1\n',
                     GOOD.replace('0.09', 'nan'), GOOD.replace('0.09', '-1'),
                     GOOD.replace('09284bcb8d0d3932', 'bad'), 'garbage',
                     GOOD.replace('threads=1', 'threads=x')):
            with self.subTest(text=text), self.assertRaises((KeyError, ValueError)):
                runner.parse_output(text)

    def test_config(self):
        c = json.loads((Path(__file__).parent / 'configs/m1-smoke.json').read_text())
        runner.validate_config(c)
        for key, value in [('workers', [0]), ('workers', [66]), ('matrix_sizes', []),
                           ('timeout_s', 0), ('repetitions', -1), ('expected_vcpus', 0)]:
            bad = copy.deepcopy(c)
            bad[key] = value
            with self.subTest(key=key), self.assertRaises(ValueError):
                runner.validate_config(bad)

    def test_validation(self):
        for size, workers, checksum in [(64, 1, None), (65, 2, None), (65, 1, '0'*16)]:
            r = {'status': 'ok', 'measurements': runner.parse_output(GOOD)}
            runner.check_result(r, size, workers, checksum)
            self.assertEqual(r['status'], 'invalid')

    def test_execution(self):
        with tempfile.TemporaryDirectory() as d:
            for code, status in [(f'print({GOOD!r})', 'ok'), ('import sys; sys.exit(3)', 'failed'),
                                 ('print("bad")', 'invalid'), ('import time; time.sleep(5)', 'timeout')]:
                r = runner.execute([sys.executable, '-c', code], .5, Path(d)/'run')
                self.assertEqual(r['status'], status)
                self.assertTrue((Path(d)/'run.stderr').exists())
            r = runner.execute([str(Path(d)/'absent')], 1, Path(d)/'missing')
            self.assertEqual(r['status'], 'launch_error')

    def test_unavailable_probe(self):
        self.assertEqual(runner.probe(['nonexistent-member5-counter-tool'])['status'], 'unavailable')

    def test_cpu_guard(self):
        c = json.loads((Path(__file__).parent / 'configs/m1-smoke.json').read_text())
        with patch.object(runner.platform, 'system', return_value='Linux'), \
             patch.object(runner.Path, 'exists', return_value=True), \
             patch.object(runner.Path, 'read_text', return_value='ID=ubuntu\n'), \
             patch.object(runner.os, 'cpu_count', return_value=2):
            with self.assertRaisesRegex(ValueError, 'Visible CPUs'):
                runner.run(c, 'must-not-be-created')

    def test_run_records_and_baseline_blocking(self):
        c = json.loads((Path(__file__).parent / 'configs/m1-smoke.json').read_text())
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)/'results'
            original_read = Path.read_text
            def read(path, *args, **kwargs):
                if path.as_posix() == '/etc/os-release':
                    return 'ID=ubuntu\n'
                return original_read(path, *args, **kwargs)
            with patch.object(runner.platform, 'system', return_value='Linux'), \
                 patch.object(runner.Path, 'exists', return_value=True), \
                 patch.object(runner.Path, 'read_text', read), \
                 patch.object(runner.os, 'cpu_count', return_value=1), \
                 patch.object(runner, 'identity', return_value={'path': 'fixture'}), \
                 patch.object(runner, 'environment', return_value={'test_fixture': True}), \
                 patch.object(runner, 'execute', return_value={'status': 'failed'}) as execute:
                self.assertEqual(runner.run(c, out), 1)
                self.assertEqual(execute.call_count, 1)
                records = [json.loads(x) for x in (out/'runs.jsonl').read_text().splitlines()]
                self.assertEqual(records[1]['status'], 'blocked')
                with self.assertRaises(FileExistsError):
                    runner.run(c, out)

    def test_complete_run_and_checksum_rejection(self):
        c = json.loads((Path(__file__).parent / 'configs/m1-smoke.json').read_text())
        c['workers'] = [1, 4]
        original_read = Path.read_text
        def read(path, *args, **kwargs):
            if path.as_posix() == '/etc/os-release':
                return 'ID=ubuntu\n'
            return original_read(path, *args, **kwargs)
        for mismatch in (False, True):
            def execute(command, timeout, prefix):
                measurements = runner.parse_output(GOOD)
                measurements['threads'] = int(command[-1])
                if mismatch and command[-1] == '4':
                    measurements['checksum'] = '0' * 16
                return {'status': 'ok', 'measurements': measurements}
            with tempfile.TemporaryDirectory() as d, \
                 patch.object(runner.platform, 'system', return_value='Linux'), \
                 patch.object(runner.Path, 'exists', return_value=True), \
                 patch.object(runner.Path, 'read_text', read), \
                 patch.object(runner.os, 'cpu_count', return_value=1), \
                 patch.object(runner, 'identity', return_value={'path': 'fixture'}), \
                 patch.object(runner, 'environment', return_value={'test_fixture': True}), \
                 patch.object(runner, 'execute', side_effect=execute):
                out = Path(d)/'results'
                self.assertEqual(runner.run(c, out), int(mismatch))
                records = [json.loads(x) for x in (out/'runs.jsonl').read_text().splitlines()]
                self.assertEqual(len(records), 3)
                self.assertEqual(records[-1]['status'], 'invalid' if mismatch else 'ok')


if __name__ == '__main__':
    unittest.main()
