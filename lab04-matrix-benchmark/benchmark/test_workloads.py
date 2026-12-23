import json
import os
from pathlib import Path
import platform
import subprocess
import tempfile
import unittest

import runner


@unittest.skipUnless(platform.system() == 'Linux', 'Requires Linux pthread/fork/mmap toolchain')
class WorkloadTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.binary = str(Path(cls.temp.name)/'workload')
        flags = ['-std=c11','-O2','-Wall','-Wextra','-Wpedantic','-Werror','-ffp-contract=off','-pthread']
        if os.environ.get('BENCH_SANITIZE') == '1':
            flags += ['-g','-fsanitize=address,undefined','-fno-omit-frame-pointer']
        subprocess.run(['gcc',*flags,str(Path(__file__).resolve().parents[1]/'extension/workload.c'),'-o',cls.binary,'-lm'],check=True)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def run_kernel(self, name, backend, workers, iterations=4, chain='dependent'):
        result = subprocess.run([self.binary,name,backend,'65',str(workers),'2',str(iterations),chain],capture_output=True,text=True,timeout=15)
        self.assertEqual(result.returncode,0,result.stderr)
        return runner.parse_output(result.stdout,'extension')

    def test_uneven_and_single_worker(self):
        for name in ('triad','intensity'):
            for chain in ('dependent','independent'):
                baseline = self.run_kernel(name,'seq',1,chain=chain)
                for backend in ('pthread','fork'):
                    for workers in (1,4,8,32):
                        with self.subTest(name=name,chain=chain,backend=backend,workers=workers):
                            result = self.run_kernel(name,backend,workers,chain=chain)
                            self.assertEqual(result['checksum'],baseline['checksum'])
                            self.assertAlmostEqual(result['cpu_s'],result['parent_cpu_s']+result['child_cpu_s'],places=7)

    def test_iterations(self):
        for iterations in (1,4,16,64,256):
            for chain in ('dependent','independent'):
                baseline = self.run_kernel('intensity','seq',1,iterations,chain)
                self.assertEqual(baseline['checksum'],self.run_kernel('intensity','fork',4,iterations,chain)['checksum'])

    def test_invalid_arguments(self):
        valid = [self.binary,'triad','pthread','65','4','1','1','dependent']
        for index,value in [(1,'bad'),(2,'bad'),(3,'0'),(3,'18446744073709551615'),(4,'66'),(5,'0'),(6,'-1'),(7,'bad')]:
            command = valid.copy()
            command[index] = value
            self.assertNotEqual(subprocess.run(command,capture_output=True,timeout=5).returncode,0)
        self.assertNotEqual(subprocess.run([self.binary],capture_output=True,timeout=5).returncode,0)

    def test_allocation_failure(self):
        import resource
        def limit():
            resource.setrlimit(resource.RLIMIT_AS,(64*1024**2,64*1024**2))
        if os.environ.get('BENCH_SANITIZE') == '1':
            self.skipTest('ASan reserves a large virtual address space')
        result = subprocess.run([self.binary,'triad','fork','100000000','4','1','1','dependent'],capture_output=True,preexec_fn=limit,timeout=5)
        self.assertNotEqual(result.returncode,0)

    def test_worker_creation_and_child_failure(self):
        with tempfile.TemporaryDirectory() as d:
            source = Path(d)/'fail.c'
            library = Path(d)/'fail.so'
            source.write_text('''#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>
int pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*f)(void *), void *v) {
    static int calls;
    int (*real_create)(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
    *(void **)(&real_create) = dlsym(RTLD_NEXT, "pthread_create");
    if (++calls == 2) return EAGAIN;
    return real_create(t,a,f,v);
}
pid_t fork(void) {
    static int calls;
    pid_t (*real_fork)(void);
    *(void **)(&real_fork) = dlsym(RTLD_NEXT, "fork");
    if (++calls == 2 && !getenv("TEST_CHILD_FAILURE")) { errno=EAGAIN; return -1; }
    pid_t child = real_fork();
    if (child == 0 && getenv("TEST_CHILD_FAILURE")) _exit(7);
    return child;
}
''')
            if os.environ.get('BENCH_SANITIZE') == '1':
                self.skipTest('Fault injection uses LD_PRELOAD without ASan')
            subprocess.run(['gcc','-shared','-fPIC','-Wall','-Wextra',str(source),'-o',str(library),'-ldl','-pthread'],check=True)
            for backend,child_failure in [('pthread',False),('fork',False),('fork',True)]:
                env = dict(os.environ,LD_PRELOAD=str(library))
                if child_failure:
                    env['TEST_CHILD_FAILURE']='1'
                result = subprocess.run([self.binary,'triad',backend,'65','4','1','1','dependent'],capture_output=True,env=env,timeout=5)
                self.assertNotEqual(result.returncode,0)

    def test_timeout_process_group(self):
        with tempfile.TemporaryDirectory() as d:
            result = runner.execute([self.binary,'intensity','fork','100000','4','1000000','256','dependent'],.1,Path(d)/'timeout','extension')
            self.assertEqual(result['status'],'timeout')

    def test_matrix_process_adapter(self):
        root=Path(__file__).resolve().parents[1]
        baseline=str(Path(self.temp.name)/'matmul_sequential')
        process=str(Path(self.temp.name)/'matmul_process')
        flags=['-std=c11','-O2','-Wall','-Wextra','-Wpedantic','-Werror','-pthread']
        if os.environ.get('BENCH_SANITIZE')=='1':
            flags+=['-g','-fsanitize=address,undefined','-fno-omit-frame-pointer']
        for source,binary in [(root/'benchmark/baseline/matmul.c',baseline),(root/'matmul_process.c',process)]:
            subprocess.run(['gcc',*flags,str(source),'-o',binary],check=True)
        sequential=subprocess.run([baseline,'65','1'],capture_output=True,text=True,timeout=10,check=True)
        checksum=runner.parse_output(sequential.stdout)['checksum']
        self.assertEqual(checksum,'09284bcb8d0d3932')
        for workers in (1,4,8):
            output=subprocess.run([process,'65',str(workers)],capture_output=True,text=True,timeout=10,check=True)
            measurements=runner.parse_output(output.stdout,'process')
            self.assertEqual(measurements['checksum'],checksum)

    def test_startup_modes(self):
        checksums=[]
        for backend in ('seq','pthread','fork'):
            result=self.run_kernel('startup',backend,1 if backend=='seq' else 4)
            checksums.append(result['checksum'])
            self.assertEqual(result['flops'],0)
            self.assertEqual(result['nominal_bytes'],0)
        self.assertEqual(len(set(checksums)),1)

    def test_timeout_descendants_gone(self):
        import sys
        import time
        with tempfile.TemporaryDirectory() as d:
            pidfile=Path(d)/'pids'
            script='import os,time; from pathlib import Path; p=os.fork(); Path('+repr(str(pidfile))+').open("a").write(str(os.getpid())+"\\n"); time.sleep(10)'
            result=runner.execute([sys.executable,'-c',script],.5,Path(d)/'raw')
            self.assertEqual(result['status'],'timeout')
            self.assertTrue(pidfile.exists())
            for pid in pidfile.read_text().splitlines():
                for _ in range(20):
                    status=Path('/proc')/pid/'stat'
                    if not status.exists() or status.read_text().split()[2]=='Z':
                        break
                    time.sleep(.05)
                else:
                    self.fail('Timed-out descendant is still running: '+pid)
