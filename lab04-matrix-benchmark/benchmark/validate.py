import argparse
import json
import os
from pathlib import Path
import platform
import re
import subprocess
import sys
import time


def command(argv, env=None):
    start=time.monotonic()
    try:
        p=subprocess.run(argv,capture_output=True,text=True,timeout=300,env=env)
        text=p.stdout+p.stderr
        ran=re.search(r'Ran (\d+) tests?',text)
        skipped=re.search(r'skipped=(\d+)',text)
        failed=re.search(r'failures=(\d+)',text)
        errors=re.search(r'errors=(\d+)',text)
        count=int(ran.group(1)) if ran else None
        skips=int(skipped.group(1)) if skipped else 0
        failures=int(failed.group(1)) if failed else 0
        error_count=int(errors.group(1)) if errors else 0
        return {'command':argv,'exit_code':p.returncode,'status':'passed' if p.returncode==0 else 'failed',
                'tests_run':count,'skipped':skips,'failures':failures,'errors':error_count,
                'passed':count-skips-failures-error_count if count is not None else None,
                'stdout':p.stdout,'stderr':p.stderr,'duration_s':time.monotonic()-start}
    except (OSError,subprocess.TimeoutExpired) as e:
        return {'command':argv,'exit_code':None,'status':'unavailable','reason':str(e)}


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--output',default='benchmark/validation_report.json')
    parser.add_argument('--skip-environment-probes',action='store_true')
    args=parser.parse_args()
    env=dict(os.environ,PYTHONDONTWRITEBYTECODE='1')
    records=[]
    linux=platform.system()=='Linux'
    if linux:
        for argv in [[sys.executable,'benchmark/build.py'],[sys.executable,'benchmark/build.py','--baseline'],['make','matmul_process']]:
            records.append(command(argv,env))
    records.append(command([sys.executable,'-W','ignore::DeprecationWarning','-m','unittest','discover','-s','benchmark','-p','test_*.py','-v'],env))
    if linux:
        records.append(command([sys.executable,'-W','ignore::DeprecationWarning','-m','unittest','discover','-s','benchmark','-p','test_workloads.py','-v'],dict(env,BENCH_SANITIZE='1')))
    else:
        if not args.skip_environment_probes:
            for argv in [['wsl','--list','--quiet'],['docker','info','--format','{{.OSType}}']]:
                records.append(command(argv,env))
        records.append({'command':['gcc','-std=c11','-O2','-Wall','-Wextra','-Wpedantic','-Werror','-pthread','extension/workload.c'],
                        'status':'not_executed','exit_code':None,'reason':'No accessible Linux environment; Windows GCC is not a Linux validation substitute'})
        records.append({'command':['BENCH_SANITIZE=1',sys.executable,'-m','unittest','discover','-s','benchmark','-p','test_workloads.py'],
                        'status':'not_executed','exit_code':None,'reason':'ASan/UBSan Linux backend validation awaits Linux'})
    report={'platform':platform.platform(),'reference_performance_experiments':'not executed',
            'linux_validation':'executed; inspect each command' if linux else 'blocked',
            'commands':records,'git_merge':'pending if .git is still read-only; see main_snapshot.json'}
    Path(args.output).write_text(json.dumps(report,indent=2),encoding='utf-8')
    print(json.dumps({key:value for key,value in report.items() if key!='commands'}))
    for r in records:
        print(json.dumps({key:r.get(key) for key in ('command','exit_code','status','tests_run','passed','failures','errors','skipped')}))
    return 1 if any(r['status']=='failed' and r.get('tests_run') is not None for r in records) or (linux and any(r['status']!='passed' for r in records)) else 0


if __name__=='__main__':
    sys.exit(main())
