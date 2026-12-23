import argparse
import json
from pathlib import Path
import statistics

import runner


def estimate(config, pilot):
    meta = json.loads((pilot/'metadata.json').read_text())
    context = {'machine':config['reference_machine_id'],'visible_vcpus':config['expected_vcpus'],
               'effective_affinity':config.get('affinity') if config.get('affinity') is not None else config.get('expected_effective_affinity'),
               'kernel':meta.get('runtime_context',{}).get('kernel')}
    if context['effective_affinity'] is None:
        if not hasattr(runner.os,'sched_getaffinity'):
            raise ValueError('Offline planning requires expected_effective_affinity; null affinity does not prove equivalence')
        context['effective_affinity'] = sorted(runner.os.sched_getaffinity(0))
    context['effective_affinity'] = sorted(context['effective_affinity'])
    binaries = {name+':'+key:runner.identity(adapter[key]) for name,adapter in config['adapters'].items() for key in ('binary','baseline_binary')}
    runner.compatible_prerequisite(meta,config,binaries,context,'pilot')
    if json.loads((pilot/'summary.json').read_text())['status'] != 'complete':
        raise ValueError('Pilot is incomplete')
    records,issues = runner.validated_records(pilot,meta)
    if len(records) != len(runner.suite_plan(meta['config'])):
        raise ValueError('Pilot raw evidence is missing or invalid')
    estimates = []
    for case in config['cases']:
        candidates = [r for r in records.values() if r['status']=='ok' and r['role']=='measured'
                      and r['case']['workload']==case['workload'] and r['case'].get('backend')==case.get('backend')
                      and r['case'].get('chain')==case.get('chain')]
        if not candidates:
            estimates.append({'case_id':case['id'],'status':'unavailable','reason':'No matched pilot workload/backend/chain'})
            continue
        sequential = [r for r in candidates if r['workers']==1]
        if not sequential:
            estimates.append({'case_id':case['id'],'status':'unavailable','reason':'One-worker pilot required'})
            continue
        predicted = []
        overheads = []
        for record in sequential:
            old = record['case']
            scale = (case['size']/old['size'])**(3 if case['workload']=='matrix' else 1)
            scale *= case.get('kernel_repetitions',1)/old.get('kernel_repetitions',1)
            if case['workload']=='intensity':
                scale *= case['iterations']/old['iterations']
            computation = record['measurements']['elapsed_s']
            outside = max(0,record['whole_program_wall_s']-computation)
            overheads.append(outside)
            setup_verify_scale=(case['size']/old['size'])**(2 if case['workload']=='matrix' else 1)
            if case['workload']=='intensity':
                setup_verify_scale*=max(1,case['iterations']/old['iterations'])
            predicted.append(max(record['whole_program_wall_s'],computation*scale+outside*max(1,setup_verify_scale)))
        one = statistics.median(predicted)
        startup = [r for r in records.values() if r['case']['workload']=='startup' and r['role']=='measured' and r['case'].get('backend')==case.get('backend')]
        startup_floor = max((r['measurements']['elapsed_s']/r['case']['kernel_repetitions'] for r in startup),default=0)
        one = max(one,startup_floor)
        runs = 1+len(case['workers'])*(config['repetitions']+config.get('warmups',0))
        estimates.append({'case_id':case['id'],'status':'estimated','predicted_case_s':one*runs*2,
                          'predicted_single_run_s':one,'safety_factor':2,
                          'pilot_outside_computation_s':statistics.median(overheads),'creation_cycle_floor_s':startup_floor,
                          'scope':'predicted whole-program runtime; computation and external overhead modeled separately',
                          'method':'No decrease below measured pilot runtime; scale computation and setup separately; no assumed parallel speedup',
                          'limitations':'Model estimate; caches, memory bandwidth, process startup and CPU allocation may change scaling'})
    return estimates


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--config',required=True)
    parser.add_argument('--pilot',required=True)
    parser.add_argument('--output',required=True)
    parser.add_argument('--selected-config')
    args = parser.parse_args()
    c = json.loads(Path(args.config).read_text())
    runner.suite_config(c)
    estimates = estimate(c,Path(args.pilot))
    budget = c['runtime_budget_s']
    selected = []
    for case, row in zip(c['cases'],estimates):
        cost = row.get('predicted_case_s')
        keep = cost is not None and cost <= budget and row['predicted_single_run_s']*2 <= c['timeout_s']
        row['selected'] = keep
        if keep:
            budget -= cost
            selected.append(case)
    Path(args.output).write_text(json.dumps({'evidence':'pilot-based estimate, not measured target performance',
                                            'estimates':estimates,'remaining_predicted_budget_s':budget},indent=2),encoding='utf-8')
    if args.selected_config:
        if c['profile']=='official' and len(selected)!=len(c['cases']):
            raise ValueError('Official experiment matrix must not be reduced')
        if not selected:
            raise ValueError('No cases fit estimated budget')
        c['cases'] = selected
        c['pilot_results'] = str(Path(args.pilot))
        Path(args.selected_config).write_text(json.dumps(c,indent=2),encoding='utf-8')


if __name__ == '__main__':
    main()
