import argparse
import json
from pathlib import Path
import sys

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

import runner


KEYS = ['machine', 'vcpus', 'affinity', 'kernel', 'scope', 'build', 'cpu_model', 'baseline_binary', 'binary', 'workload', 'size', 'backend', 'iterations', 'chain', 'kernel_repetitions', 'workers']


def load_results(directories):
    rows, failures, provenance = [], [], []
    if len({str(Path(d).resolve()) for d in directories}) != len(directories):
        raise ValueError('Duplicate result directories')
    for directory in directories:
        root = Path(directory)
        meta = json.loads((root/'metadata.json').read_text())
        if meta.get('schema_version') != 2:
            raise ValueError('Analysis requires schema_version 2 suite results')
        c = meta['config']
        context = meta.get('runtime_context',{})
        if context.get('machine') != c['reference_machine_id'] or context.get('visible_vcpus') != c['expected_vcpus']:
            raise ValueError('Recorded actual CPU/reference-machine identity differs from configuration')
        if c.get('affinity') is not None and context.get('effective_affinity') != sorted(c['affinity']):
            raise ValueError('Recorded effective affinity differs from configuration')
        provenance.append({'directory': str(root.resolve()), 'metadata': meta})
        valid, issues = runner.validated_records(root,meta)
        failures.extend(dict(issue,directory=str(root)) for issue in issues)
        for record in valid.values():
            if record['role'] != 'measured':
                continue
            case, m = record['case'], record['measurements']
            adapter = c['adapters'][case['adapter']]
            binary = meta['binaries'][case['adapter']+':binary']
            baseline_binary = meta['binaries'][case['adapter']+':baseline_binary']['sha256']
            counters = record.get('counters',{})
            def counter(name):
                value=counters.get(name,{})
                return value.get('value',np.nan) if value.get('status')=='ok' else np.nan
            cycles,instructions = counter('cycles'),counter('instructions')
            references,misses = counter('cache-references'),counter('cache-misses')
            def ratio(a,b):
                return a/b if np.isfinite(a) and np.isfinite(b) and b>0 else np.nan
            rows.append({'machine': c['reference_machine_id'], 'vcpus': context['visible_vcpus'],
                         'affinity': json.dumps(context['effective_affinity']), 'binary': binary['sha256'],
                         'baseline_binary':baseline_binary,'scope':meta.get('measurement_scope'),
                         'kernel':context.get('kernel'),
                         'build':json.dumps({'flags':c['compiler_flags'],'compiler':meta.get('environment',{}).get('compiler'), 'manifest':binary.get('build')},sort_keys=True),
                         'cpu_model':meta.get('environment',{}).get('cpu_model'),
                         'workload': case['workload'], 'size': case['size'], 'backend': case.get('backend', 'pthread'),
                         'iterations': case.get('iterations', 1), 'chain': case.get('chain', 'none'),
                         'kernel_repetitions': case.get('kernel_repetitions', 1), 'workers': record['workers'],
                         'elapsed_s': m['elapsed_s'], 'cpu_s': m['cpu_s'], 'checksum': m['checksum'],
                         'cpu_time_scope':adapter['cpu_time_scope'],
                         'voluntary_switches': m['voluntary_switches'], 'involuntary_switches': m['involuntary_switches'],
                         'flops': m.get('flops', np.nan), 'nominal_bytes': m.get('nominal_bytes', np.nan),
                         'working_set_bytes': m.get('active_working_set_bytes', case['size']**2*12 if case['workload']=='matrix' else np.nan),
                         'expected_repetitions': c['repetitions'], 'source': str(root.resolve()),
                         'case_id': case['id'], 'repetition': record['repetition'], 'profile': c['profile'],
                         'whole_program_wall_s':record['whole_program_wall_s'],
                         'whole_program_ipc':ratio(instructions,cycles),
                         'whole_program_cache_miss_ratio':ratio(misses,references),
                         **{'whole_program_'+name.replace('-','_'):counter(name) for name in ['cycles','instructions','cache-references','cache-misses','cpu-migrations']}})
    return pd.DataFrame(rows), pd.DataFrame(failures), provenance


def validate_official(raw):
    official = raw[raw.profile == 'official'] if not raw.empty else raw
    issues = []
    if not official.empty:
        for machine, group in official.groupby('machine'):
            if group['size'].nunique() != 1:
                raise ValueError('Official matrix size differs across CPU allocations for '+machine)
            if group.checksum.nunique() != 1:
                raise ValueError('Official checksum mismatch across CPU allocations for '+machine)
            for column in ('binary','baseline_binary','scope','build','cpu_model','kernel'):
                if column not in group or group[column].nunique(dropna=False) != 1:
                    raise ValueError('Incompatible official sessions: '+column)
            for cpu,session in group.groupby('vcpus'):
                if 'source' in session and session.source.nunique()!=1:
                    raise ValueError('Duplicate official CPU-allocation sessions')
            combinations = set(zip(group.vcpus,group.workers))
            expected = {(cpu,w) for cpu in (1,2,4) for w in (1,2,4,8)}
            if combinations != expected:
                issues.append({'machine':machine,'status':'incomplete_official_grid','missing':sorted(expected-combinations)})
    return issues


def statistics(frame):
    if frame.empty:
        return pd.DataFrame()
    frame = frame.copy()
    for key in KEYS:
        if key not in frame:
            frame[key] = 'unavailable'
    summary = []
    for values, group in frame.groupby(KEYS, dropna=False):
        row = dict(zip(KEYS, values))
        times = group['elapsed_s'].to_numpy()
        q1, q3 = np.quantile(times, [.25, .75])
        complete = (group['checksum'].nunique() == 1 and len(group) == group['expected_repetitions'].iloc[0]
                    and group['source'].nunique() == 1 and group['repetition'].nunique() == len(group))
        row.update(samples=len(times), elapsed_median_s=float(np.median(times)), elapsed_q1_s=float(q1), elapsed_q3_s=float(q3), elapsed_iqr_s=float(q3-q1),
                   elapsed_min_s=float(times.min()), elapsed_max_s=float(times.max()),
                   variability_cv=float(np.std(times, ddof=1)/np.mean(times)) if len(times)>1 and np.mean(times)>0 else np.nan,
                   cpu_median_s=float(group['cpu_s'].median()), status='complete' if complete else 'invalid_or_incomplete',
                   checksum=group['checksum'].iloc[0], flops=group['flops'].iloc[0], nominal_bytes=group['nominal_bytes'].iloc[0],
                   working_set_bytes=group['working_set_bytes'].iloc[0],
                   voluntary_median=float(group['voluntary_switches'].median()),
                   involuntary_median=float(group['involuntary_switches'].median()), profile=group['profile'].iloc[0])
        row['average_busy_cpus'] = float((group['cpu_s']/group['elapsed_s'].replace(0,np.nan)).median())
        row['allocated_cpu_utilization_percent'] = 100*row['average_busy_cpus']/row['vcpus']
        for column in group.columns:
            if column.startswith('whole_program_') and column != 'whole_program_wall_s':
                measured=pd.to_numeric(group[column],errors='coerce').dropna()
                row[column+'_median'] = measured.median() if not measured.empty else np.nan
        summary.append(row)
    result = pd.DataFrame(summary)
    result['speedup'] = np.nan
    baseline_keys = [key for key in KEYS if key != 'workers']
    for _, indices in result.groupby(baseline_keys, dropna=False).groups.items():
        group = result.loc[indices]
        base = group[(group.workers == 1) & (group.status == 'complete')]
        if len(base) == 1:
            baseline = base.iloc[0]
            valid = group[(group.status == 'complete') & (group.checksum == baseline.checksum)].index
            if baseline.elapsed_median_s > 0:
                result.loc[valid, 'speedup'] = baseline.elapsed_median_s / result.loc[valid, 'elapsed_median_s'].replace(0,np.nan)
    result['within_backend_speedup'] = result.speedup
    result['common_sequential_speedup'] = np.nan
    common_keys = ['machine','vcpus','affinity','kernel','cpu_model','scope','workload','size','iterations','chain','kernel_repetitions','baseline_binary']
    for _, indices in result.groupby(common_keys,dropna=False).groups.items():
        group = result.loc[indices]
        base = group[(group.backend=='seq') & (group.workers==1) & (group.status=='complete') & (group.binary==group.baseline_binary)]
        if len(base)==1:
            valid=group[(group.status=='complete') & (group.checksum==base.iloc[0].checksum)].index
            result.loc[valid,'common_sequential_speedup']=base.iloc[0].elapsed_median_s/result.loc[valid,'elapsed_median_s'].replace(0,np.nan)
    result['parallel_efficiency'] = result.speedup / result.workers
    result['common_parallel_efficiency'] = result.common_sequential_speedup/result.workers
    result['nominal_arithmetic_intensity_flop_byte'] = result.flops/result.nominal_bytes.replace(0,np.nan)
    result['creation_cycle_s'] = np.where(result.workload=='startup',result.elapsed_median_s/result.kernel_repetitions,np.nan)
    result['gmac_s'] = np.where(result.workload == 'matrix', result['size'].astype(float)**3/result.elapsed_median_s.replace(0,np.nan)/1e9, np.nan)
    result['gflop_s'] = result.flops/result.elapsed_median_s.replace(0,np.nan)/1e9
    result['nominal_gb_s'] = result.nominal_bytes/result.elapsed_median_s.replace(0,np.nan)/1e9
    return result


def recommendations(summary, tolerance=.05, across_backends=False):
    if not 0 <= tolerance <= 1:
        raise ValueError('Tolerance must be between 0 and 1')
    usable=summary[(summary.status=='complete') & (summary.elapsed_median_s>0)]
    rows=[]
    keys=[key for key in KEYS if key!='workers']
    if across_backends:
        keys=[key for key in keys if key not in ('backend','binary','build')]
    for _,group in usable.groupby(keys,dropna=False):
        best=group.loc[group.elapsed_median_s.idxmin()]
        near=group[group.elapsed_median_s <= best.elapsed_median_s*(1+tolerance)]
        minimum=near.sort_values(['workers','elapsed_median_s']).iloc[0]
        overlap=group[(group.elapsed_q1_s <= best.elapsed_q3_s) & (group.elapsed_q3_s >= best.elapsed_q1_s)]
        rows.append({**{key:best[key] for key in keys},'fastest_measured_workers':int(best.workers),
                     'fastest_measured_backend':best.backend,'fastest_measured_binary':best.binary,
                     'best_median_s':best.elapsed_median_s,'tolerance':tolerance,
                     'minimum_workers_within_tolerance':int(minimum.workers),
                     'minimum_workers_median_s':minimum.elapsed_median_s,
                     'minimum_workers_backend':minimum.backend,
                     'iqr_overlapping_workers':','.join(str(int(w)) for w in overlap.workers),
                     'interpretation':'Descriptive tested minimum; IQR overlap is not a significance test'})
    return pd.DataFrame(rows)


def cache_markers(provenance):
    sessions=[]
    for item in provenance:
        hardware=item['metadata'].get('attachments',{}).get('hardware',{}).get('content',{})
        markers=[(x.get('bytes'),x.get('level','cache')) for x in hardware.get('cache_capacities',[])
                 if x.get('verified') is True and x.get('scope')=='guest-visible' and type(x.get('bytes')) is int and x['bytes']>0]
        sessions.append(markers)
    return sessions[0] if sessions and all(x==sessions[0] for x in sessions) else []


def draw(summary, output, caches=()):
    valid = summary[summary.status == 'complete'].copy()
    charts = [('official_elapsed', valid[(valid.profile == 'official') & (valid.workload == 'matrix')], 'workers', 'elapsed_median_s', 'Threads', 'Median computation time (s)'),
              ('speedup', valid, 'workers', 'speedup', 'Workers', 'Speedup vs same-backend one worker'),
              ('common_sequential_speedup', valid, 'workers', 'common_sequential_speedup', 'Workers', 'Speedup vs separately measured sequential execution'),
              ('efficiency', valid, 'workers', 'parallel_efficiency', 'Workers', 'Parallel efficiency'),
              ('thread_process', valid[valid.backend.isin(['pthread','fork'])], 'workers', 'elapsed_median_s', 'Workers', 'Median computation time (s)'),
              ('memory_bandwidth', valid[valid.workload == 'triad'], 'workers', 'nominal_gb_s', 'Workers', 'Nominal algorithmic bandwidth (GB/s)'),
              ('working_set_float', valid[valid.workload != 'matrix'], 'working_set_bytes', 'gflop_s', 'Active working set (bytes)', 'Floating-point throughput (GFLOP/s)'),
              ('working_set_matrix', valid[valid.workload == 'matrix'], 'working_set_bytes', 'gmac_s', 'Matrix working set (bytes)', 'Integer MAC throughput (GMAC/s)'),
              ('arithmetic_intensity', valid[valid.workload == 'intensity'], 'nominal_arithmetic_intensity_flop_byte', 'gflop_s', 'Nominal arithmetic intensity (FLOP/algorithmic byte)', 'Floating-point throughput (GFLOP/s)'),
              ('cpu_utilization',valid,'workers','allocated_cpu_utilization_percent','Workers','Allocated CPU utilization (%)'),
              ('voluntary_switches',valid,'workers','voluntary_median','Workers','Computation voluntary context switches (median)'),
              ('involuntary_switches',valid,'workers','involuntary_median','Workers','Computation involuntary context switches (median)'),
              ('creation_overhead',valid[valid.workload=='startup'],'workers','creation_cycle_s','Workers','Creation/join cycle time (s)')]
    statuses = {}
    for name, data, x, y, xlabel, ylabel in charts:
        data = data.dropna(subset=[x,y])
        if data.empty:
            statuses[name] = 'unavailable: no complete compatible measurements'
            continue
        group_keys = ['machine','vcpus','affinity','binary','workload','backend','chain','kernel_repetitions']
        if x != 'working_set_bytes':
            group_keys.append('size')
        if x not in ('iterations','nominal_arithmetic_intensity_flop_byte'):
            group_keys.append('iterations')
        if x != 'workers':
            group_keys.append('workers')
        fig, ax = plt.subplots(figsize=(10,6))
        for _, group in data.groupby(group_keys, dropna=False):
            group = group.sort_values(x)
            row = group.iloc[0]
            label = f"{row.machine}, {row.vcpus} vCPU, {row.backend}, {row.workload}, n={row['size']}, w={row.workers}, i={row.iterations}, {row.chain}, bin={row.binary[:8]}"
            ax.plot(group[x], group[y], marker='o', label=label)
            if y == 'elapsed_median_s':
                ax.errorbar(group[x], group[y], yerr=[group[y]-group.elapsed_q1_s,group.elapsed_q3_s-group[y]], fmt='none', capsize=3)
        ax.set(xlabel=xlabel, ylabel=ylabel, title=name.replace('_',' ')+'; elapsed error bars = Q1 to Q3')
        if x == 'working_set_bytes':
            ax.set_xscale('log', base=2)
            for capacity,level in caches:
                ax.axvline(capacity,linestyle=':',label=f'Verified guest-visible {level}: {capacity} bytes')
        ax.grid(alpha=.25)
        ax.legend(fontsize=6, bbox_to_anchor=(1.02,1), loc='upper left')
        fig.savefig(output/(name+'.png'), dpi=160, bbox_inches='tight')
        plt.close(fig)
        statuses[name] = 'generated'
    statuses['roofline'] = 'not generated: no compatible measured DRAM bandwidth and compute ceiling'
    return statuses


def import_template(path, size, machine, output):
    frame = pd.read_csv(path, dtype={'checksum':str})
    required = ['vcpus','threads','elapsed_s_run1','elapsed_s_run2','elapsed_s_run3','checksum']
    if any(key not in frame for key in required):
        raise ValueError('Missing template columns')
    frame['status'] = 'incomplete'
    frame['computed_elapsed_median_s'] = np.nan
    frame['computed_elapsed_iqr_s'] = np.nan
    frame['computed_speedup'] = np.nan
    if frame.duplicated(['vcpus','threads']).any():
        raise ValueError('Duplicate template configurations')
    for index, row in frame.iterrows():
        if row['vcpus'] not in (1,2,4) or row['threads'] not in (1,2,4,8):
            frame.loc[index,'status'] = 'invalid_configuration'
            continue
        times = pd.to_numeric(row[['elapsed_s_run1','elapsed_s_run2','elapsed_s_run3']], errors='coerce').to_numpy(dtype=float)
        if np.isfinite(times).all() and (times > 0).all() and isinstance(row['checksum'], str) and len(row['checksum']) == 16:
            try:
                int(row['checksum'],16)
            except ValueError:
                continue
            frame.loc[index,'status'] = 'imported_unverified'
            frame.loc[index,'computed_elapsed_median_s'] = np.median(times)
            frame.loc[index,'computed_elapsed_iqr_s'] = np.quantile(times,.75)-np.quantile(times,.25)
    for cpu, group in frame.groupby('vcpus'):
        base = group[(group.threads == 1) & (group.status == 'imported_unverified')]
        if len(base) == 1:
            mismatch = group[(group.status=='imported_unverified') & (group.checksum != base.iloc[0].checksum)].index
            frame.loc[mismatch,'status'] = 'checksum_mismatch'
            same = group[group.checksum == base.iloc[0].checksum].index
            frame.loc[same,'computed_speedup'] = base.iloc[0].computed_elapsed_median_s/frame.loc[same,'computed_elapsed_median_s']
    frame['matrix_size'] = size
    frame['reference_machine_id'] = machine
    frame['evidence_limit'] = 'Imported aggregate; no per-run checksum, raw logs, binary identity or environment validation'
    frame.to_csv(output/'imported_template.csv',index=False)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('results', nargs='*')
    parser.add_argument('--output', required=True)
    parser.add_argument('--import-template')
    parser.add_argument('--matrix-size', type=int)
    parser.add_argument('--reference-machine-id')
    parser.add_argument('--tolerance',type=float,default=.05)
    args = parser.parse_args()
    output = Path(args.output)
    output.mkdir(parents=True, exist_ok=False)
    if args.import_template:
        if not args.matrix_size or not args.reference_machine_id:
            parser.error('Template import requires matrix size and reference machine ID')
        import_template(args.import_template, args.matrix_size, args.reference_machine_id, output)
    if args.results:
        raw, failures, provenance = load_results(args.results)
        issues = validate_official(raw)
        raw.to_csv(output/'valid_runs.csv', index=False)
        failures.to_csv(output/'failures.csv', index=False)
        summary = statistics(raw)
        summary.to_csv(output/'summary.csv', index=False)
        charts = draw(summary, output,cache_markers(provenance)) if not summary.empty else {'status':'no valid data'}
        if not summary.empty:
            optimal = recommendations(summary,args.tolerance)
            optimal.to_csv(output/'optimal_workers.csv',index=False)
            recommendations(summary,args.tolerance,True).to_csv(output/'optimal_backend_workers.csv',index=False)
        (output/'provenance.json').write_text(json.dumps(provenance,indent=2),encoding='utf-8')
        (output/'charts.json').write_text(json.dumps(charts,indent=2),encoding='utf-8')
        (output/'validation.json').write_text(json.dumps({'issues':issues,'failed_or_missing_tasks':len(failures)},indent=2),encoding='utf-8')
        (output/'findings.json').write_text(json.dumps({'status':'requires evidence review',
             'direct_measurements':['summary.csv','valid_runs.csv','failures.csv'],
             'optimal_worker_limit':'Minimum median among tested configurations; IQR overlap may make differences inconclusive',
             'hypotheses':[{'hypothesis':text,'supported':'not assessed','evidence':[],
                            'interpretation':None,'limitations':'Requires matched reference-machine trials and inspection of variability/counters'} for text in
                           ['Larger workloads amortize worker creation overhead',
                            'Compute and memory workloads scale differently',
                            'Memory bandwidth saturates before all logical CPUs are utilized',
                            'Oversubscription reduces parallel efficiency',
                            'Thread/process differences depend on workload',
                            'Optimal workers depend on CPU allocation and workload']]},indent=2),encoding='utf-8')
    return 0


if __name__ == '__main__':
    sys.exit(main())
