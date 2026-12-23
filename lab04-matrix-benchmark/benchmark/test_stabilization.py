import copy
import json
from pathlib import Path
import shutil
import tempfile
import unittest
from unittest.mock import patch

import analyze
import plan
import runner


def fixture(root, profile='pilot'):
    c=json.loads((Path(__file__).parent/'configs/smoke.json').read_text())
    c.update(profile=profile,reference_machine_id='fixture',expected_vcpus=2,expected_effective_affinity=[0,1],repetitions=3)
    c['cases']=c['cases'][:1]
    c['cases'][0]['workers']=[1,4]
    meta={'schema_version':2,'config':c,'runtime_context':{'machine':'fixture','visible_vcpus':2,'effective_affinity':[0,1],'kernel':'fixture'},
          'binaries':{'extension:binary':{'sha256':'binary'},'extension:baseline_binary':{'sha256':'binary'}},
          'measurement_scope':'computation','environment':{'cpu_model':'fixture','compiler':{'status':'fixture'}}}
    (root/'raw').mkdir(parents=True)
    records=[]
    for case,workers,role,rep in runner.suite_plan(c):
        task=f"{case['id']}-{workers}-{role}-{rep}"
        prefix='raw/'+task
        backend='seq' if role=='correctness_baseline' else case['backend']
        output=f'elements=65\nworkers={workers}\nrepetitions=1\niterations=1\nworkload=triad\nbackend={backend}\nchain=dependent\nchecksum=0000000000000000\nverified=1\nelapsed_s=1\ncpu_s=1\nvoluntary_switches=0\ninvoluntary_switches=0\nflops=130\nnominal_bytes=1560\n'
        (root/(prefix+'.stdout')).write_text(output)
        (root/(prefix+'.stderr')).write_text('')
        records.append({'task_id':task,'case':case,'workers':workers,'role':role,'repetition':rep,'attempt':0,
                        'status':'ok','exit_code':0,'raw_prefix':prefix,'whole_program_wall_s':1.2,
                        'measurements':runner.parse_output(output,'extension')})
    (root/'metadata.json').write_text(json.dumps(meta))
    (root/'summary.json').write_text(json.dumps({'status':'complete'}))
    write_records(root,records)
    return c,meta,records


def write_records(root,records):
    (root/'runs.jsonl').write_text(''.join(json.dumps(r)+'\n' for r in records))


class StabilizationTests(unittest.TestCase):
    def test_prerequisite_cpu_affinity_and_identity(self):
        with tempfile.TemporaryDirectory() as d:
            c,meta,records=fixture(Path(d))
            context=meta['runtime_context']
            runner.compatible_prerequisite(meta,c,meta['binaries'],context,'pilot')
            for key,value in [('visible_vcpus',4),('effective_affinity',[0]),('kernel','other')]:
                changed=dict(context,**{key:value})
                with self.subTest(key=key),self.assertRaises(ValueError):
                    runner.compatible_prerequisite(meta,c,meta['binaries'],changed,'pilot')
            changed=copy.deepcopy(meta['binaries'])
            changed['extension:binary']['sha256']='other'
            with self.assertRaisesRegex(ValueError,'binary identity'):
                runner.compatible_prerequisite(meta,c,changed,context,'pilot')

    def test_missing_raw_invalid_task_and_checksum(self):
        for failure in ('raw','task','checksum','repetition','measurement','partial'):
            with self.subTest(failure=failure),tempfile.TemporaryDirectory() as d:
                root=Path(d)
                c,meta,records=fixture(root)
                r=records[-1]
                if failure=='raw':
                    (root/(r['raw_prefix']+'.stdout')).unlink()
                elif failure=='task':
                    r['task_id']='invalid-task'
                elif failure=='checksum':
                    path=root/(r['raw_prefix']+'.stdout')
                    path.write_text(path.read_text().replace('0000000000000000','1111111111111111'))
                    r['measurements']=runner.parse_output(path.read_text(),'extension')
                elif failure=='repetition':
                    r['repetition']=99
                elif failure=='measurement':
                    r['measurements']['elapsed_s']=2
                else:
                    records.pop()
                write_records(root,records)
                valid,issues=runner.validated_records(root,meta)
                self.assertLess(len(valid),len(runner.suite_plan(c)))
                self.assertTrue(issues)

    def test_portable_results_and_analysis(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)/'first'
            c,meta,records=fixture(root)
            moved=Path(d)/'moved'
            shutil.move(str(root),moved)
            rows,failures,provenance=analyze.load_results([moved])
            self.assertEqual(len(rows),6)
            self.assertTrue(failures.empty)
            self.assertTrue(all(not Path(r['raw_prefix']).is_absolute() for r in records))

    def test_pilot_estimates_and_rejections(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            c,meta,records=fixture(root)
            with patch.object(runner,'identity',return_value={'sha256':'binary'}):
                result=plan.estimate(c,root)
                self.assertGreater(result[0]['predicted_case_s'],0)
                c['expected_vcpus']=4
                with self.assertRaisesRegex(ValueError,'CPU allocation'):
                    plan.estimate(c,root)

    def test_common_baseline_intensity_and_recommendation(self):
        with tempfile.TemporaryDirectory() as d:
            c,meta,records=fixture(Path(d))
            rows,failures,_=analyze.load_results([Path(d)])
            sequential=rows[rows.workers==1].copy()
            sequential['backend']='seq'
            sequential['case_id']='sequential-fixture'
            sequential['elapsed_s']=2
            import pandas as pd
            result=analyze.statistics(pd.concat([rows,sequential]))
            self.assertTrue((result[result.backend=='pthread'].common_sequential_speedup==2).all())
            self.assertAlmostEqual(result.iloc[0].nominal_arithmetic_intensity_flop_byte,130/1560)
            result.loc[result.workers==1,'elapsed_median_s']=1.04
            result.loc[result.workers==4,'elapsed_median_s']=1
            recommendation=analyze.recommendations(result)
            pthread=recommendation[recommendation.backend=='pthread'].iloc[0]
            self.assertEqual(pthread.fastest_measured_workers,4)
            self.assertEqual(pthread.minimum_workers_within_tolerance,1)

    def test_official_binary_mismatch(self):
        import pandas as pd
        rows=[]
        for cpu,binary in [(1,'first'),(2,'second')]:
            rows.append(dict(machine='fixture',profile='official',size=65,checksum='0'*16,vcpus=cpu,workers=1,
                             binary=binary,baseline_binary='seq',scope='computation',build='same',cpu_model='same'))
        with self.assertRaisesRegex(ValueError,'binary'):
            analyze.validate_official(pd.DataFrame(rows))

    def test_process_pilot(self):
        c=json.loads((Path(__file__).parent/'configs/pilot-process.json').read_text())
        c['reference_machine_id']='fixture'
        runner.suite_config(c)
        self.assertEqual(c['profile'],'pilot')
        self.assertTrue(any(c['adapters'][case['adapter']]['kind']=='process' and case['size']==65 for case in c['cases']))

    def test_memory_limit_preflight(self):
        with tempfile.TemporaryDirectory() as d:
            c,meta,records=fixture(Path(d))
            with patch.object(runner,'memory_availability',return_value={'usable_bytes':1024}):
                with self.assertRaisesRegex(ValueError,'available/cgroup'):
                    runner.resource_preflight(c)
