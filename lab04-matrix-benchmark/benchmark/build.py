import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cc', default='gcc')
    parser.add_argument('--sanitize', action='store_true')
    parser.add_argument('--output', default='extension/workload')
    parser.add_argument('--baseline', action='store_true')
    args = parser.parse_args()
    flags = ['-std=c11', '-O2', '-Wall', '-Wextra', '-Wpedantic', '-pthread']
    source = 'benchmark/baseline/matmul.c' if args.baseline else 'extension/workload.c'
    if args.baseline and args.output == 'extension/workload':
        args.output = 'matmul_sequential'
    if not args.baseline:
        flags += ['-Werror', '-ffp-contract=off']
    if args.sanitize:
        flags += ['-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    if args.baseline:
        normalized = Path(source).read_text().replace('\r\n','\n').encode()
        if hashlib.sha256(normalized).hexdigest() != '7e0cd62baa283a72fa8586cd40993217879e5b56a20882a1fa66ef85f753346f':
            raise ValueError('Trusted sequential source identity mismatch')
    command = [args.cc, *flags, source, '-o', args.output, '-lm']
    subprocess.run(command, check=True)
    manifest = {'command': command, 'sanitized': args.sanitize,
                'source_sha256': hashlib.sha256(Path(source).read_bytes()).hexdigest(),
                'binary_sha256': hashlib.sha256(Path(args.output).read_bytes()).hexdigest(),
                'compiler': subprocess.check_output([args.cc, '--version'], text=True)}
    Path(args.output + '.build.json').write_text(json.dumps(manifest, indent=2), encoding='utf-8')


if __name__ == '__main__':
    main()
