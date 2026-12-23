import copy
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import numpy as np
import pandas as pd

import analyze
import runner
import plan


def config():
    c = json.loads((Path(__file__).parent/'configs/smoke.json').read_text())
    c['reference_machine_id'] = 'unit-test-only'
    c['cases'] = c['cases'][:1]
    return c


class SuiteTests(unittest.TestCase):
    def test_binary_identity_and_sanitizer_markers(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)/'binary'
            path.write_bytes(b'fixture __asan_init')
            self.assertTrue(runner.identity(path)['sanitizer_markers_detected'])
            path.write_bytes(b'fixture')
            self.assertFalse(runner.identity(path)['sanitizer_markers_detected'])

    def test_profiles(self):
        for path in (Path(__file__).parent/'configs').glob('*.json'):
            c = json.loads(path.read_text())
            if c['schema_version'] == 2:
                c['reference_machine_id'] = 'unit-test-only'
                runner.suite_config(c)

    def test_invalid_config(self):
        for key,value in [('expected_vcpus',0),('memory_budget_mib',0),('repetitions',0),('timeout_s',float('nan')),('affinity',[-1]),('reference_machine_id','SET_REFERENCE_MACHINE')]:
            c = config()
            c[key] = value
            with self.subTest(key=key), self.assertRaises(ValueError):
                runner.suite_config(c)
        c = config()
        c['cases'][0]['size'] = 10**12
        with self.assertRaisesRegex(ValueError,'memory budget'):
            runner.suite_config(c)

    def test_plan(self):
        c = config()
        c['warmups'] = 1
        c['repetitions'] = 3
        first = runner.suite_plan(c)
        self.assertEqual(first,runner.suite_plan(c))
        self.assertEqual(len(first),1+2*4)
        self.assertEqual(first[0][2],'correctness_baseline')
        self.assertEqual([x[2] for x in first[1:3]],['warmup','warmup'])

    def test_process_and_extension_parsing(self):
        common = 'workers=4\nchecksum=09284bcb8d0d3932\nelapsed_s=1\ncpu_s=2\nvoluntary_switches=1\ninvoluntary_switches=0\n'
        self.assertEqual(runner.parse_output('matrix_size=65\n'+common,'process')['threads'],4)
        self.assertEqual(runner.parse_output('elements=65\nrepetitions=1\niterations=4\nverified=1\n'+common,'extension')['elements'],65)
        with self.assertRaisesRegex(ValueError,'verification'):
            runner.parse_output('elements=65\nrepetitions=1\niterations=4\nverified=0\n'+common,'extension')

    def test_perf_unavailable(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)/'perf'
            path.write_text('<not supported>;;cycles;0;0\n42;;instructions;12;100.00\n')
            counters = runner.parse_perf(path)
            self.assertEqual(counters['cycles']['status'],'unavailable')
            self.assertEqual(counters['instructions']['value'],42)

    def test_resume_and_failed_recovery(self):
        c = config()
        reads = Path.read_text
        def read(path,*args,**kwargs):
            if path.as_posix() == '/etc/os-release':
                return 'ID=ubuntu\n'
            if path.as_posix() == '/proc/cpuinfo':
                return 'model name: test fixture\n'
            return reads(path,*args,**kwargs)
        failure = [True]
        calls = []
        def execute(command,timeout,prefix,adapter,memory):
            calls.append(command)
            Path(str(prefix)+'.stdout').write_text('elements=65\nworkers='+command[4]+'\nrepetitions=1\niterations=1\nworkload=triad\nbackend='+command[2]+'\nchain=dependent\nchecksum='+('0'*16)+'\nverified=1\nflops=130\nnominal_bytes=1560\nelapsed_s=0.01\ncpu_s=0.01\nvoluntary_switches=0\ninvoluntary_switches=0\n')
            Path(str(prefix)+'.stderr').write_text('')
            if failure[0] and command[2] != 'seq':
                return {'status':'failed','raw_prefix':str(prefix),'whole_program_wall_s':.01}
            return {'status':'ok','exit_code':0,'raw_prefix':str(prefix),'whole_program_wall_s':.01,
                    'measurements':{'elements':65,'threads':int(command[4]),'repetitions':1,'iterations':1,'workload':'triad','backend':command[2],'chain':'dependent','checksum':'0'*16,'verified':'1','flops':130.0,'nominal_bytes':1560.0,'elapsed_s':.01,'cpu_s':.01,'voluntary_switches':0,'involuntary_switches':0}}
        with tempfile.TemporaryDirectory() as d, \
             patch.object(runner.platform,'system',return_value='Linux'), \
             patch.object(runner.Path,'read_text',read), \
             patch.object(runner.os,'cpu_count',return_value=1), \
             patch.object(runner.os,'sched_getaffinity',create=True,return_value={0}), \
             patch.object(runner,'identity',return_value={'path':'fixture','sha256':'fixture'}), \
             patch.object(runner,'environment',return_value={'fixture':True}), \
             patch.object(runner,'execute',side_effect=execute):
            out = Path(d)/'results'
            self.assertEqual(runner.run_suite(c,out),1)
            failure[0] = False
            c['resume'] = True
            self.assertEqual(runner.run_suite(c,out),0)
            self.assertEqual(len(calls),5)
            self.assertEqual(runner.run_suite(c,out),0)
            self.assertEqual(len(calls),5)
            with (out/'runs.jsonl').open('ab') as stream:
                stream.write(b'{"unfinished":')
            self.assertEqual(runner.run_suite(c,out),0)
            self.assertTrue((out/'runs.jsonl').read_bytes().endswith(b'\n'))
            self.assertEqual(len(calls),5)
            c['seed'] += 1
            with self.assertRaisesRegex(ValueError,'Resume rejected'):
                runner.run_suite(c,out)

    def test_budget_exhaustion(self):
        c = config()
        reads = Path.read_text
        def read(path,*args,**kwargs):
            if path.as_posix() == '/etc/os-release':
                return 'ID=ubuntu\n'
            if path.as_posix() == '/proc/cpuinfo':
                return 'model name: fixture\n'
            return reads(path,*args,**kwargs)
        with tempfile.TemporaryDirectory() as d, \
             patch.object(runner.platform,'system',return_value='Linux'), \
             patch.object(runner.Path,'read_text',read), \
             patch.object(runner.os,'cpu_count',return_value=1), \
             patch.object(runner.os,'sched_getaffinity',create=True,return_value={0}), \
             patch.object(runner,'identity',return_value={'path':'fixture','sha256':'fixture'}), \
             patch.object(runner,'environment',return_value={}), \
             patch.object(runner.time,'monotonic',side_effect=[0,c['runtime_budget_s']+1]), \
             patch.object(runner,'execute') as execute:
            out=Path(d)/'budget'
            self.assertEqual(runner.run_suite(c,out),1)
            execute.assert_not_called()
            self.assertEqual(json.loads((out/'summary.json').read_text())['status'],'incomplete')

    def test_statistics_and_baselines(self):
        rows = []
        for backend in ('pthread','fork'):
            for workers,times in [(1,[2,4,6]),(2,[1,2,3])]:
                for rep,elapsed in enumerate(times):
                    rows.append(dict(machine='fixture',vcpus=2,affinity='null',binary='fixture',workload='matrix',size=65,backend=backend,iterations=1,chain='none',kernel_repetitions=1,workers=workers,elapsed_s=elapsed,cpu_s=2*elapsed,checksum='0'*16,flops=np.nan,nominal_bytes=np.nan,working_set_bytes=65**2*12,voluntary_switches=0,involuntary_switches=1,expected_repetitions=3,source='fixture',repetition=rep,profile='pilot'))
        result = analyze.statistics(pd.DataFrame(rows))
        parallel = result[result.workers == 2]
        self.assertTrue((parallel.speedup == 2).all())
        self.assertTrue((parallel.parallel_efficiency == 1).all())
        self.assertTrue((parallel.elapsed_iqr_s == 1).all())
        self.assertTrue((parallel.allocated_cpu_utilization_percent == 100).all())
        with tempfile.TemporaryDirectory() as d:
            charts = analyze.draw(result,Path(d))
            self.assertEqual(charts['speedup'],'generated')
            self.assertGreater((Path(d)/'speedup.png').stat().st_size,1000)
        incomplete = analyze.statistics(pd.DataFrame(rows[1:]))
        self.assertTrue(incomplete[(incomplete.backend=='pthread') & (incomplete.workers==2)].speedup.isna().all())

    def test_official_grid_validation(self):
        raw = pd.DataFrame([{'machine':'fixture','profile':'official','size':65,'checksum':'0'*16,'vcpus':1,'workers':1,'binary':'fixture','baseline_binary':'fixture','scope':'fixture','build':'fixture','cpu_model':'fixture','kernel':'fixture'}])
        self.assertEqual(analyze.validate_official(raw)[0]['status'],'incomplete_official_grid')
        other = raw.copy()
        other['size'] = 512
        with self.assertRaises(ValueError):
            analyze.validate_official(pd.concat([raw,other]))

    def test_runtime_estimate(self):
        c = config()
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            (root/'metadata.json').write_text(json.dumps({'config':c}))
            (root/'summary.json').write_text(json.dumps({'status':'complete'}))
            (root/'runs.jsonl').write_text(json.dumps({'task_id':'fixture','case':c['cases'][0],
                 'status':'ok','role':'measured','workers':1,'whole_program_wall_s':.01})+'\n')
            with self.assertRaises(ValueError):
                plan.estimate(c,root)

    def test_template_import(self):
        with tempfile.TemporaryDirectory() as d:
            analyze.import_template(Path(__file__).resolve().parents[1]/'results_template.csv',1536,'fixture',Path(d))
            frame = pd.read_csv(Path(d)/'imported_template.csv')
            self.assertTrue((frame.status == 'incomplete').all())
