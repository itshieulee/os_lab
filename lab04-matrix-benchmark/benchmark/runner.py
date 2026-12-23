import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
import signal
import subprocess
import sys
import time
import random
import shutil


def probe(command):
    try:
        p = subprocess.run(command, capture_output=True, text=True, timeout=5)
        return {"status": "ok" if p.returncode == 0 else "unavailable",
                "stdout": p.stdout, "stderr": p.stderr, "exit_code": p.returncode}
    except (OSError, subprocess.TimeoutExpired) as e:
        return {"status": "unavailable", "reason": str(e)}


def identity(path):
    p = Path(path).resolve(strict=True)
    contents = p.read_bytes()
    return {"path": str(p), "sha256": hashlib.sha256(contents).hexdigest(),
            "bytes": p.stat().st_size,
            "sanitizer_markers_detected": any(marker in contents for marker in (b'__asan_init', b'__ubsan_handle_'))}


def environment(config):
    def read(path):
        try:
            return {"status": "ok", "value": Path(path).read_text()}
        except OSError as e:
            return {"status": "unavailable", "reason": str(e)}
    cpuinfo = read('/proc/cpuinfo')
    contents = cpuinfo.get('value', '')
    model = re.search(r'^model name\s*:\s*(.+)$', contents, re.M)
    topology = []
    for block in contents.strip().split('\n\n'):
        pairs = dict((k.strip(), v.strip()) for k, sep, v in (line.partition(':') for line in block.splitlines()) if sep)
        if 'physical id' in pairs and 'core id' in pairs:
            topology.append((pairs['physical id'], pairs['core id']))
    memory = read('/proc/meminfo')
    available = re.search(r'^MemAvailable:\s*(\d+) kB$', memory.get('value',''), re.M)
    caches = []
    for directory in Path('/sys/devices/system/cpu/cpu0/cache').glob('index*'):
        caches.append({key:read(directory/key) for key in ('level','type','size','shared_cpu_list','coherency_line_size')})
    return {"platform": platform.platform(), "kernel": platform.release(),
            "os_release": read('/etc/os-release'), "python": sys.version,
            "visible_logical_cpus": os.cpu_count(),
            "affinity": sorted(os.sched_getaffinity(0)) if hasattr(os, 'sched_getaffinity') else None,
            "guest_visible_topology_and_caches": probe(['lscpu', '-J']),
            "cpuinfo": cpuinfo, "cpu_model": model.group(1) if model else None,
            "guest_visible_core_count": len(set(topology)) if topology else None,
            "guest_visible_package_count": len({p for p,core in topology}) if topology else None,
            "cache_sysfs": {'status':'ok' if caches else 'unavailable','values':caches},
            "memory": memory, "available_memory_bytes": int(available.group(1))*1024 if available else None,
            "virtualization": probe(['systemd-detect-virt']),
            "physical_host_topology": {"status": "unknown", "reason": "Requires Member 1 verified host evidence"},
            "compiler": probe([config['compiler'], '--version']),
            "declared_flags": config['compiler_flags'],
            "flags_status": "user-declared; binary does not prove build flags",
            "optional_counters": {"status": "per_run", "reason": "See counters and perf_status in runs.jsonl"}}


def parse_output(text, adapter='matrix'):
    fields = {}
    for line in text.splitlines():
        if not line.strip():
            continue
        key, sep, value = line.partition('=')
        if not sep or key in fields:
            raise ValueError('Malformed or duplicate key=value measurement')
        fields[key] = value.strip()
    if adapter in ('process', 'extension'):
        if 'threads' in fields or 'workers' not in fields:
            raise ValueError('Expected workers field for adapter')
        fields['threads'] = fields.pop('workers')
    inputs = ('elements', 'repetitions', 'iterations') if adapter == 'extension' else ('matrix_size',)
    for key in (*inputs, 'threads', 'voluntary_switches', 'involuntary_switches'):
        if key not in fields or not re.fullmatch(r'\d+', fields[key]):
            raise ValueError('Missing or invalid ' + key)
        fields[key] = int(fields[key])
    for key in ('elapsed_s', 'cpu_s'):
        value = float(fields[key])
        if not math.isfinite(value) or value < 0:
            raise ValueError('Invalid ' + key)
        fields[key] = value
    if not re.fullmatch(r'[0-9a-fA-F]{16}', fields.get('checksum', '')):
        raise ValueError('Missing or invalid checksum')
    fields['checksum'] = fields['checksum'].lower()
    if adapter == 'extension' and fields.get('verified') != '1':
        raise ValueError('Numerical verification failed')
    for key in ('nominal_bytes', 'flops', 'working_set_bytes', 'active_working_set_bytes',
                'parent_cpu_s', 'child_cpu_s', 'parent_peak_rss_kib', 'largest_child_peak_rss_kib'):
        if key in fields:
            value = float(fields[key])
            if not math.isfinite(value) or value < 0:
                raise ValueError('Invalid ' + key)
            fields[key] = value
    return fields


def validate_config(c):
    if c.get('schema_version') != 1:
        raise ValueError('schema_version must be 1')
    for name in ('matrix_sizes', 'workers'):
        values = c.get(name)
        limit = 4096 if name == 'matrix_sizes' else 32
        if not isinstance(values, list) or not values or any(type(x) is not int or not 1 <= x <= limit for x in values):
            raise ValueError('Invalid ' + name)
        if len(set(values)) != len(values):
            raise ValueError('Duplicate ' + name)
    if max(c['workers']) > min(c['matrix_sizes']):
        raise ValueError('workers must not exceed matrix size')
    for name in ('repetitions', 'expected_vcpus'):
        if type(c.get(name)) is not int or c[name] < 1:
            raise ValueError('Invalid ' + name)
    if not isinstance(c.get('timeout_s'), (int, float)) or not math.isfinite(c['timeout_s']) or c['timeout_s'] <= 0:
        raise ValueError('Invalid timeout_s')
    for name in ('binary', 'baseline_binary', 'compiler', 'compiler_flags', 'cpu_time_scope'):
        if not isinstance(c.get(name), str) or not c[name]:
            raise ValueError('Missing ' + name)


def execute(command, timeout, raw_prefix, adapter='matrix', memory_bytes=None):
    started = time.monotonic()
    record = {'command': command, 'status': 'launch_error', 'exit_code': None}
    stdout, stderr = b'', b''
    try:
        def limit_memory():
            import resource
            resource.setrlimit(resource.RLIMIT_AS, (memory_bytes, memory_bytes))
        p = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                             start_new_session=(os.name == 'posix'),
                             preexec_fn=limit_memory if memory_bytes and os.name == 'posix' else None)
        try:
            stdout, stderr = p.communicate(timeout=timeout)
            record.update(status='ok' if p.returncode == 0 else 'failed', exit_code=p.returncode)
        except subprocess.TimeoutExpired:
            if os.name == 'posix':
                try:
                    os.killpg(p.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
            else:
                p.kill()
            stdout, stderr = p.communicate()
            record.update(status='timeout', exit_code=p.returncode)
    except OSError as e:
        record['error'] = str(e)
    Path(str(raw_prefix) + '.stdout').write_bytes(stdout)
    Path(str(raw_prefix) + '.stderr').write_bytes(stderr)
    record.update(raw_prefix=str(raw_prefix), whole_program_wall_s=time.monotonic() - started)
    if record['status'] == 'ok':
        try:
            record['measurements'] = parse_output(stdout.decode('utf-8'), adapter)
        except (ValueError, KeyError, UnicodeError) as e:
            record.update(status='invalid', error=str(e))
    return record


def check_result(record, size, workers, checksum=None):
    if record['status'] != 'ok':
        return
    m = record['measurements']
    if m['matrix_size'] != size or m['threads'] != workers or (checksum is not None and m['checksum'] != checksum):
        record.update(status='invalid', error='Input echo or sequential checksum mismatch')


def run(config, output):
    if config.get('schema_version') == 2:
        return run_suite(config, output)
    validate_config(config)
    if platform.system() != 'Linux' or not Path('/etc/os-release').exists():
        raise ValueError('Benchmark execution requires the Ubuntu reference environment; use tests here')
    if 'ID=ubuntu' not in Path('/etc/os-release').read_text():
        raise ValueError('Benchmark execution requires Ubuntu')
    actual = os.cpu_count()
    if actual != config['expected_vcpus']:
        raise ValueError(f"Visible CPUs {actual} differ from expected_vcpus={config['expected_vcpus']}; change VM allocation externally")
    binaries = {k: identity(config[k]) for k in ('binary', 'baseline_binary')}
    output = Path(output)
    output.mkdir(parents=True, exist_ok=False)
    (output / 'raw').mkdir()
    meta = {'schema_version': 1, 'config': config, 'environment': environment(config),
            'binaries': binaries, 'measurement_scope': 'program-reported computation; includes worker startup/join',
            'cpu_time_scope': config['cpu_time_scope'], 'started_utc': time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())}
    (output / 'metadata.json').write_text(json.dumps(meta, indent=2), encoding='utf-8')
    failed = False
    with (output / 'runs.jsonl').open('w', encoding='utf-8') as stream:
        def save(record):
            stream.write(json.dumps(record) + '\n')
            stream.flush()
        for size in config['matrix_sizes']:
            baseline = execute([binaries['baseline_binary']['path'], str(size), '1'], config['timeout_s'], output / 'raw' / f'n{size}-baseline')
            baseline.update(role='correctness_baseline', matrix_size=size, workers=1)
            check_result(baseline, size, 1)
            save(baseline)
            for workers in config['workers']:
                for rep in range(config['repetitions']):
                    if baseline['status'] != 'ok':
                        record = {'status': 'blocked', 'error': 'Sequential baseline failed'}
                    else:
                        record = execute([binaries['binary']['path'], str(size), str(workers)], config['timeout_s'], output / 'raw' / f'n{size}-w{workers}-r{rep}')
                        check_result(record, size, workers, baseline['measurements']['checksum'])
                    record.update(role='measured', matrix_size=size, workers=workers, repetition=rep)
                    failed |= record['status'] != 'ok'
                    save(record)
    (output / 'summary.json').write_text(json.dumps({'status': 'failed' if failed else 'complete'}), encoding='utf-8')
    return 1 if failed else 0


def suite_config(c):
    for name in ('expected_vcpus', 'repetitions', 'memory_budget_mib'):
        if type(c.get(name)) is not int or c[name] < 1:
            raise ValueError('Invalid ' + name)
    for name in ('timeout_s', 'runtime_budget_s'):
        if type(c.get(name)) not in (int, float) or not math.isfinite(c[name]) or c[name] <= 0:
            raise ValueError('Invalid ' + name)
    if type(c.get('warmups', 0)) is not int or c.get('warmups', 0) < 0:
        raise ValueError('Invalid warmups')
    if type(c.get('thread_stack_mib',8)) is not int or c.get('thread_stack_mib',8) < 1:
        raise ValueError('Invalid thread_stack_mib')
    if type(c.get('seed')) is not int or type(c.get('resume', False)) is not bool:
        raise ValueError('Invalid seed/resume')
    if not c.get('reference_machine_id') or c['reference_machine_id'] == 'SET_REFERENCE_MACHINE' or not c.get('compiler') or not c.get('compiler_flags'):
        raise ValueError('Reference machine ID and build declarations required')
    if not isinstance(c.get('adapters'), dict) or not isinstance(c.get('cases'), list) or not c['cases']:
        raise ValueError('Adapters and cases required')
    seen = set()
    for case in c['cases']:
        if not isinstance(case.get('id'), str) or not re.fullmatch(r'[a-zA-Z0-9_-]+', case['id']) or case['id'] in seen:
            raise ValueError('Invalid or duplicate case id')
        seen.add(case['id'])
        if case.get('adapter') not in c['adapters']:
            raise ValueError('Unknown adapter')
        adapter = c['adapters'][case['adapter']]
        if adapter.get('kind') not in ('matrix', 'process', 'extension'):
            raise ValueError('Unknown adapter kind')
        if not adapter.get('binary') or not adapter.get('baseline_binary') or not adapter.get('cpu_time_scope'):
            raise ValueError('Incomplete adapter')
        workers = case.get('workers')
        if not isinstance(workers,list) or not workers or any(type(x) is not int or x < 1 or x > 1024 for x in workers) or len(set(workers)) != len(workers):
            raise ValueError('Invalid workers')
        if case.get('workload') == 'matrix':
            if adapter['kind'] == 'extension' or type(case.get('size')) is not int or not 1 <= case['size'] <= 4096 or max(workers) > min(case['size'], 32):
                raise ValueError('Invalid matrix case')
        elif case.get('workload') in ('triad', 'intensity', 'startup'):
            if adapter['kind'] != 'extension' or type(case.get('size')) is not int or case['size'] < max(workers):
                raise ValueError('Invalid extended case')
            if case.get('chain') not in ('dependent', 'independent') or case.get('backend') not in ('seq', 'pthread', 'fork'):
                raise ValueError('Invalid execution mode')
            if case['backend'] == 'seq' and workers != [1]:
                raise ValueError('Sequential backend requires one worker')
            for key in ('kernel_repetitions', 'iterations'):
                if type(case.get(key)) is not int or not 1 <= case[key] <= 1000000:
                    raise ValueError('Invalid ' + key)
        else:
            raise ValueError('Unknown workload')
        estimated = case['size'] ** 2 * 12 if case['workload'] == 'matrix' else case['size'] * 24
        if estimated > c['memory_budget_mib'] * 1024**2:
            raise ValueError('Workload exceeds memory budget')
    affinity = c.get('affinity')
    if affinity is not None and (not isinstance(affinity, list) or not affinity or any(type(x) is not int or x < 0 for x in affinity) or len(set(affinity)) != len(affinity)):
        raise ValueError('Invalid affinity')
    if c.get('profile') == 'official':
        if c['expected_vcpus'] not in (1, 2, 4) or c['repetitions'] != 3 or c.get('warmups', 0) != 0 or len(c['cases']) != 1:
            raise ValueError('Official profile requires one matrix case, 3 trials, no warmup, 1/2/4 vCPUs')
        if c['cases'][0]['workload'] != 'matrix' or c['cases'][0]['workers'] != [1, 2, 4, 8] or c['adapters'][c['cases'][0]['adapter']]['kind'] != 'matrix':
            raise ValueError('Official profile requires matrix pthread adapter and workers 1/2/4/8')


def case_command(case, adapter, workers, baseline=False):
    binary = str(Path(adapter['baseline_binary' if baseline else 'binary']).resolve())
    if case['workload'] == 'matrix':
        return [binary, str(case['size']), str(workers)]
    return [binary, case['workload'], 'seq' if baseline else case['backend'],
            str(case['size']), str(workers), str(case['kernel_repetitions']),
            str(case['iterations']), case['chain']]


def parse_perf(path):
    counters = {}
    for line in Path(path).read_text(encoding='utf-8').splitlines():
        if not line.strip() or line.startswith('#'):
            continue
        fields = line.split(';')
        if len(fields) < 3:
            continue
        value, unit, event = fields[:3]
        try:
            number = float(value)
            if not math.isfinite(number) or number < 0:
                raise ValueError()
            counters[event] = {'status': 'ok', 'value': number, 'unit': unit,
                               'scope': 'whole program including initialization/verification; perf-scaled',
                               'running_percent': fields[4] if len(fields) > 4 else None}
        except ValueError:
            counters[event] = {'status': 'unavailable', 'reason': value}
    return counters


def suite_plan(c):
    tasks, baselines = [], []
    for case in c['cases']:
        baselines.append((case, 1, 'correctness_baseline', 0))
        for workers in case['workers']:
            for rep in range(c.get('warmups', 0)):
                tasks.append((case, workers, 'warmup', rep))
            for rep in range(c['repetitions']):
                tasks.append((case, workers, 'measured', rep))
    random.Random(c['seed']).shuffle(tasks)
    warmup = [t for t in tasks if t[2] == 'warmup']
    measured = [t for t in tasks if t[2] == 'measured']
    return baselines + warmup + measured


def effective_affinity(c):
    return sorted(c.get('affinity') if c.get('affinity') is not None else os.sched_getaffinity(0))


def runtime_context(c):
    return {'machine':c['reference_machine_id'], 'visible_vcpus':os.cpu_count(),
            'effective_affinity':effective_affinity(c), 'kernel':platform.release()}


def coverage(case):
    return (case['workload'],case.get('backend','pthread'),case.get('chain','none'))


def raw_path(root, prefix):
    if not isinstance(prefix,str) or not prefix or Path(prefix).is_absolute() or '\\' in prefix:
        raise ValueError('Raw paths must be portable result-relative paths')
    result = (Path(root)/prefix).resolve()
    if not result.is_relative_to((Path(root)/'raw').resolve()):
        raise ValueError('Raw path escapes result/raw directory')
    return result


def check_measurements(m, case, workers, baseline=False):
    key = 'matrix_size' if case['workload']=='matrix' else 'elements'
    if m[key] != case['size'] or m['threads'] != workers:
        raise ValueError('Input echo mismatch')
    if case['workload'] != 'matrix':
        expected = {'workload':case['workload'],'backend':'seq' if baseline else case['backend'],
                    'repetitions':case['kernel_repetitions'],'iterations':case['iterations'],'chain':case['chain']}
        if any(m.get(k) != v for k,v in expected.items()):
            raise ValueError('Extended input echo mismatch')
        elements = case['size']*case['kernel_repetitions']
        if case['workload']=='triad':
            flops,nominal=2*elements,24*elements
        elif case['workload']=='intensity':
            flops=elements*(8*case['iterations']+6 if case['chain']=='independent' else 2*case['iterations'])
            nominal=16*elements
        else:
            flops,nominal=0,0
        if m.get('flops') != flops or m.get('nominal_bytes') != nominal:
            raise ValueError('Missing or inconsistent algorithmic FLOPs/bytes')
    if baseline and case['workload']=='matrix':
        known = {65:'09284bcb8d0d3932',1536:'b93dafc2091a2325'}
        if case['size'] in known and m['checksum'] != known[case['size']]:
            raise ValueError('Official sequential checksum mismatch')


def validated_records(root, meta):
    root = Path(root)
    c = meta['config']
    suite_config(c)
    expected = {f"{case['id']}-{workers}-{role}-{rep}":(case,workers,role,rep) for case,workers,role,rep in suite_plan(c)}
    latest, failures, attempts = {}, [], set()
    journal = root/'runs.jsonl'
    if not journal.exists():
        return {}, [{'status':'missing_journal'}]
    for line_number,line in enumerate(journal.read_text(encoding='utf-8').splitlines(),1):
        r = {}
        try:
            r = json.loads(line)
            if not isinstance(r,dict):
                raise ValueError('Record must be an object')
            task = r.get('task_id')
            if not isinstance(task,str) or task not in expected:
                raise ValueError('Invalid task identifier')
            case,workers,role,rep = expected[task]
            if r.get('case') != case or r.get('workers') != workers or r.get('role') != role or r.get('repetition') != rep:
                raise ValueError('Record differs from experiment configuration')
            attempt = r.get('attempt')
            if type(attempt) is not int or attempt < 0 or (task,attempt) in attempts:
                raise ValueError('Invalid or duplicate attempt')
            attempts.add((task,attempt))
            if task in latest and attempt <= latest[task]['attempt']:
                raise ValueError('Attempt ordering is inconsistent')
            latest[task] = r
            if r.get('status') != 'ok':
                failures.append({'task_id':task,'attempt':attempt,'status':r.get('status','malformed'),'error':r.get('error'),'line':line_number})
                continue
            prefix = raw_path(root,r.get('raw_prefix'))
            if not Path(str(prefix)+'.stderr').is_file():
                raise ValueError('Missing raw stderr evidence')
            adapter = c['adapters'][case['adapter']]['kind']
            if role=='correctness_baseline' and adapter=='process':
                adapter='matrix'
            parsed = parse_output(Path(str(prefix)+'.stdout').read_text(encoding='utf-8'),adapter)
            if r.get('perf_status') == 'ok':
                if parse_perf(str(prefix)+'.perf') != r.get('counters'):
                    raise ValueError('Reparsed perf counters differ from record')
            if r.get('exit_code') != 0 or r.get('measurements') != parsed:
                raise ValueError('Exit code or reparsed measurements differ from record')
            duration = r.get('whole_program_wall_s')
            if type(duration) not in (float,int) or not math.isfinite(duration) or duration < 0:
                raise ValueError('Missing or invalid whole-program duration')
            check_measurements(parsed,case,workers,role=='correctness_baseline')
        except (ValueError,TypeError,KeyError,OSError,UnicodeError) as e:
            if isinstance(r,dict) and isinstance(r.get('task_id'),str) and r['task_id'] in latest:
                latest[r['task_id']] = dict(r,status='invalid',error=str(e))
            failures.append({'task_id':r.get('task_id') if isinstance(r,dict) else None,'status':'invalid_evidence','error':str(e),'line':line_number})
    valid = {task:r for task,r in latest.items() if r.get('status')=='ok'}
    for task,r in list(valid.items()):
        if r['role'] != 'correctness_baseline':
            baseline = valid.get(f"{r['case']['id']}-1-correctness_baseline-0")
            if baseline is None or baseline['measurements']['checksum'] != r['measurements']['checksum']:
                valid.pop(task)
                failures.append({'task_id':task,'status':'invalid_checksum_relationship'})
    for task in expected:
        if task not in valid:
            failures.append({'task_id':task,'status':'incomplete_or_invalid'})
    return valid, failures


def compatible_prerequisite(meta, c, binaries, context, profile):
    old = meta['config']
    if old['profile'] != profile or old['reference_machine_id'] != c['reference_machine_id']:
        raise ValueError('Prerequisite profile/reference machine mismatch')
    previous = meta.get('runtime_context')
    if previous and old['expected_vcpus'] != previous.get('visible_vcpus'):
        raise ValueError('Prerequisite configured and actual CPU allocations differ')
    if not previous or previous.get('visible_vcpus') != context['visible_vcpus']:
        raise ValueError('Prerequisite actual CPU allocation mismatch or unavailable')
    if previous.get('effective_affinity') != context['effective_affinity']:
        raise ValueError('Prerequisite effective affinity mismatch')
    if previous.get('kernel') != context['kernel']:
        raise ValueError('Prerequisite kernel mismatch')
    for name,binary in binaries.items():
        if meta['binaries'].get(name,{}).get('sha256') != binary['sha256']:
            raise ValueError('Prerequisite binary identity mismatch: '+name)
    required = {coverage(case) for case in c['cases']}
    if not required.issubset({coverage(case) for case in old['cases']}):
        raise ValueError('Prerequisite workload/backend/chain coverage mismatch')


def memory_availability():
    values = {}
    try:
        text = Path('/proc/meminfo').read_text()
        match = re.search(r'^MemAvailable:\s*(\d+) kB$',text,re.M)
        if match:
            values['mem_available_bytes'] = int(match.group(1))*1024
    except OSError:
        pass
    try:
        entries = Path('/proc/self/cgroup').read_text().splitlines()
        for entry in entries:
            hierarchy,controllers,path = entry.split(':',2)
            if hierarchy=='0' and not controllers:
                bases = [Path('/sys/fs/cgroup')/path.lstrip('/'),Path('/sys/fs/cgroup')]
                maxfile,currentfile = 'memory.max','memory.current'
            elif 'memory' in controllers.split(','):
                bases = [Path('/sys/fs/cgroup/memory')/path.lstrip('/'),Path('/sys/fs/cgroup/memory')]
                maxfile,currentfile = 'memory.limit_in_bytes','memory.usage_in_bytes'
            else:
                continue
            for base in bases:
                for ancestor in [base,*base.parents]:
                    if str(ancestor).startswith('/sys/fs/cgroup'):
                        try:
                            limit = (ancestor/maxfile).read_text().strip()
                            current = int((ancestor/currentfile).read_text())
                            if limit != 'max':
                                remaining = max(0,int(limit)-current)
                                values['cgroup_remaining_bytes'] = min(values.get('cgroup_remaining_bytes',remaining),remaining)
                        except (OSError,ValueError):
                            pass
    except (OSError,ValueError):
        pass
    values['usable_bytes'] = min(values.values()) if values else None
    return values


def resource_preflight(c):
    available = memory_availability()
    stack = c.get('thread_stack_mib',8)*1024**2
    try:
        import resource
        configured = resource.getrlimit(resource.RLIMIT_STACK)[0]
        if configured > 0:
            stack = max(stack,configured)
    except ImportError:
        pass
    estimates = []
    for case in c['cases']:
        workers = max(case['workers'])
        data = case['size']**2*12 if case['workload']=='matrix' else case['size']*24
        runtime = 64*1024**2
        backend = case.get('backend','pthread')
        virtual = data+runtime+(workers*stack if backend=='pthread' else stack)
        group = data+runtime+(workers*stack if backend=='pthread' else workers*16*1024**2 if backend=='fork' else 0)
        if virtual > c['memory_budget_mib']*1024**2:
            raise ValueError('Allocation, stacks and runtime exceed per-process virtual memory budget: '+case['id'])
        if available['usable_bytes'] is not None and group > .8*available['usable_bytes']:
            raise ValueError('Estimated group memory exceeds 80% of available/cgroup memory: '+case['id'])
        estimates.append({'case':case['id'],'estimated_group_bytes':group,'estimated_process_virtual_bytes':virtual})
    return {'available':available,'estimates':estimates,'limit_scope':'RLIMIT_AS is per-process virtual address space, not aggregate group memory; estimates are conservative and cannot reserve memory'}


def run_suite(c, output):
    suite_config(c)
    if platform.system() != 'Linux' or not re.search(r'^ID=[\"\']?ubuntu[\"\']?$', Path('/etc/os-release').read_text(), re.M):
        raise ValueError('Execution requires the designated Ubuntu reference machine')
    if os.cpu_count() != c['expected_vcpus']:
        raise ValueError(f"Visible CPU count {os.cpu_count()} differs from requested {c['expected_vcpus']}; affinity is not VM allocation")
    if c.get('affinity') is not None:
        if not set(c['affinity']).issubset(os.sched_getaffinity(0)) or not shutil.which('taskset'):
            raise ValueError('Requested affinity is unavailable')
    context = runtime_context(c)
    resource_check = resource_preflight(c)
    binaries = {}
    for name, adapter in c['adapters'].items():
        for key in ('binary', 'baseline_binary'):
            binary = identity(adapter[key])
            if binary.get('sanitizer_markers_detected'):
                raise ValueError('Sanitizer-instrumented binary is for correctness tests only: ' + adapter[key])
            manifest = Path(adapter[key] + '.build.json')
            if manifest.exists():
                build = json.loads(manifest.read_text())
                if build['binary_sha256'] != binary['sha256'] or build.get('sanitized'):
                    raise ValueError('Mismatched or sanitizer-instrumented binary: ' + adapter[key])
                binary['build'] = build
            binaries[name + ':' + key] = binary
    if c['profile'] not in ('smoke', 'pilot'):
        for prerequisite,profile in [('smoke_results','smoke'),('pilot_results','pilot')]:
            if not c.get(prerequisite):
                raise ValueError('Run smoke and pilot first; supply '+prerequisite)
            previous = Path(c[prerequisite])
            previous_meta = json.loads((previous/'metadata.json').read_text())
            compatible_prerequisite(previous_meta,c,binaries,context,profile)
            valid,_ = validated_records(previous,previous_meta)
            if len(valid) != len(suite_plan(previous_meta['config'])):
                raise ValueError('Prerequisite has missing, failed or invalid raw evidence')
    attachments = {}
    for name, path in c.get('attachments', {}).items():
        attachments[name] = {'identity': identity(path), 'content': json.loads(Path(path).read_text(encoding='utf-8'))}
    config_identity = dict(c)
    config_identity.pop('resume', None)
    fingerprint = hashlib.sha256(json.dumps({'config': config_identity, 'binaries': binaries, 'attachments': attachments,
                                             'visible_cpus': os.cpu_count(), 'affinity': sorted(os.sched_getaffinity(0)),
                                             'kernel': platform.release(), 'cpuinfo': '\n'.join(line for line in Path('/proc/cpuinfo').read_text().splitlines() if line.partition(':')[0].strip() in ('processor','vendor_id','cpu family','model','model name','stepping','physical id','core id'))}, sort_keys=True).encode()).hexdigest()
    output = Path(output)
    records = []
    if output.exists():
        if not c.get('resume'):
            raise ValueError('Output exists; choose a new directory or resume')
        meta = json.loads((output/'metadata.json').read_text())
        if meta.get('fingerprint') != fingerprint:
            raise ValueError('Resume rejected: configuration, binaries or environment changed')
        journal = output/'runs.jsonl'
        if journal.exists():
            lines = journal.read_bytes().splitlines(keepends=True)
            if lines and not lines[-1].endswith(b'\n'):
                (output/'interrupted_journal_tail.bin').write_bytes(lines[-1])
                with journal.open('wb') as stream:
                    stream.write(b''.join(lines[:-1]))
                lines = lines[:-1]
            records = [json.loads(line) for line in lines]
    else:
        output.mkdir(parents=True)
        (output/'raw').mkdir()
        meta = {'schema_version': 2, 'evidence_version':1, 'fingerprint': fingerprint, 'config': c, 'environment': environment(c),
                'runtime_context':context, 'resource_preflight':resource_check,
                'binaries': binaries, 'attachments': attachments,
                'measurement_scope': 'computation including workers; input initialization and verification excluded',
                'started_utc': time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())}
        (output/'metadata.json').write_text(json.dumps(meta, indent=2), encoding='utf-8')
    events = ['cpu-migrations', 'cycles', 'instructions', 'cache-references', 'cache-misses']
    perf = {'status': 'not_collected'}
    if c.get('perf'):
        perf = probe(['perf', 'stat', '-x', ';', '-e', ','.join(events), '--', 'true'])
    done,_ = validated_records(output,meta)
    budget_used = sum(r.get('whole_program_wall_s', 0) for r in records)
    started = time.monotonic()
    incomplete = False
    checksums = {}
    plan = suite_plan(c)
    with (output/'runs.jsonl').open('a', encoding='utf-8') as journal:
        for case, workers, role, rep in plan:
            task_id = f"{case['id']}-{workers}-{role}-{rep}"
            if task_id in done:
                if role == 'correctness_baseline':
                    checksums[case['id']] = done[task_id]['measurements']['checksum']
                continue
            remaining = c['runtime_budget_s'] - budget_used - (time.monotonic()-started)
            if remaining <= 0:
                incomplete = True
                break
            adapter = c['adapters'][case['adapter']]
            baseline = role == 'correctness_baseline'
            attempt = sum(r['task_id'] == task_id for r in records)
            prefix = output/'raw'/f'{task_id}-attempt{attempt}'
            while any(Path(str(prefix)+suffix).exists() for suffix in ('.stdout','.stderr','.perf')):
                attempt += 1
                prefix = output/'raw'/f'{task_id}-attempt{attempt}'
            command = case_command(case, adapter, workers, baseline)
            if c.get('affinity') is not None:
                command = ['taskset', '-c', ','.join(map(str, c['affinity'])), *command]
            use_perf = c.get('perf') and perf['status'] == 'ok'
            if use_perf:
                command = ['perf', 'stat', '-x', ';', '-o', str(prefix)+'.perf', '-e', ','.join(events), '--', *command]
            if not baseline and case['id'] not in checksums:
                record = {'status': 'blocked', 'error': 'No valid sequential baseline'}
            else:
                kind = 'matrix' if baseline and adapter['kind'] == 'process' else adapter['kind']
                record = execute(command, min(c['timeout_s'], remaining), prefix, kind,
                                 c['memory_budget_mib'] * 1024**2)
                if record['status'] == 'ok':
                    m = record['measurements']
                    size_key = 'matrix_size' if case['workload'] == 'matrix' else 'elements'
                    if m[size_key] != case['size'] or m['threads'] != workers:
                        record.update(status='invalid', error='Input echo mismatch')
                    elif case['workload'] != 'matrix' and any(str(m.get(k)) != str(v) for k, v in
                            [('workload', case['workload']), ('backend', 'seq' if baseline else case['backend']),
                             ('repetitions', case['kernel_repetitions']), ('iterations', case['iterations']), ('chain', case['chain'])]):
                        record.update(status='invalid', error='Extended input echo mismatch')
                    elif baseline:
                        known = {65: '09284bcb8d0d3932', 1536: 'b93dafc2091a2325'}
                        if case['workload'] == 'matrix' and case['size'] in known and m['checksum'] != known[case['size']]:
                            record.update(status='invalid', error='Official sequential checksum mismatch')
                        else:
                            checksums[case['id']] = m['checksum']
                    elif m['checksum'] != checksums[case['id']]:
                        record.update(status='invalid', error='Sequential checksum mismatch')
            record.update(task_id=task_id, case=case, workers=workers, role=role, repetition=rep,
                          attempt=attempt, cpu_time_scope=adapter['cpu_time_scope'],
                          perf_status=perf['status'] if c.get('perf') else 'not_collected')
            record['counters'] = parse_perf(str(prefix)+'.perf') if use_perf and Path(str(prefix)+'.perf').exists() else {
                event: {'status': 'unavailable' if c.get('perf') else 'not_collected', 'reason': perf.get('stderr', perf.get('reason', 'disabled'))} for event in events}
            if 'raw_prefix' in record:
                record['raw_prefix'] = prefix.relative_to(output).as_posix()
            journal.write(json.dumps(record)+'\n')
            journal.flush()
            os.fsync(journal.fileno())
            records.append(record)
            if record['status'] == 'ok':
                done[task_id] = record
    expected = len(plan)
    summary = {'status': 'complete' if len(done) == expected else 'incomplete' if incomplete else 'failed',
               'expected_tasks': expected, 'valid_tasks': len(done), 'attempts': len(records),
               'perf_preflight': perf, 'runtime_budget_exhausted': incomplete}
    (output/'summary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
    return 0 if summary['status'] == 'complete' else 1


def main():
    parser = argparse.ArgumentParser(description='CPU workload benchmark runner and evidence collector')
    parser.add_argument('--config', required=True)
    parser.add_argument('--output', required=True)
    args = parser.parse_args()
    try:
        return run(json.loads(Path(args.config).read_text(encoding='utf-8')), args.output)
    except (ValueError, OSError, KeyError) as e:
        parser.exit(2, f'benchmark: {e}\n')


if __name__ == '__main__':
    sys.exit(main())
