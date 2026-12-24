"""Command line behind ./sim. Runs inside the container, from the repository root."""
import argparse
import csv
import fcntl
import itertools
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

BUILD = Path('build/headless')
RUNNER = BUILD / 'engine-sim-headless'
SCENARIOS = Path('tools/headless/scenarios')
KNOWN_FAILURES = Path('tools/headless/known-test-failures.txt')
JOBS = max(1, (os.cpu_count() or 4) - 2)


def build(verbose=False):
    BUILD.mkdir(parents=True, exist_ok=True)
    with open(BUILD / '.lock', 'w') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        for command in (['cmake', '-S', 'tools/headless', '-B', BUILD],
                        ['cmake', '--build', BUILD, f'-j{JOBS}']):
            result = subprocess.run(command, text=True, capture_output=not verbose)
            if result.returncode:
                if not verbose:
                    lines = (result.stdout + result.stderr).splitlines()
                    errors = [i for i, line in enumerate(lines) if 'error' in line.lower()]
                    shown = sorted({j for i in errors[:12] for j in range(i, min(i + 4, len(lines)))})
                    print('\n'.join(lines[j] for j in shown) or '\n'.join(lines[-30:]))
                sys.exit('build failed')


def simulate(*arguments):
    return subprocess.run([RUNNER, *map(str, arguments)], text=True, capture_output=True)


def describe(engine):
    """Prints the engine's basic figures and returns its redline."""
    result = simulate(engine)
    if result.returncode:
        sys.exit(result.stderr.strip())
    print(result.stdout.strip())
    return float(re.search(r'redline (\d+)', result.stdout)[1])


# --- dyno and tune


def dyno_point(engine, rpm):
    result = simulate(engine, '--dyno', rpm, rpm, 1)
    if result.returncode:
        sys.exit(result.stderr.strip())
    measured, torque, power = map(float, result.stdout.splitlines()[2].split())
    if abs(measured - rpm) > 0.03 * rpm:
        print(f'warning: asked for {rpm:.0f} rpm, got {measured:.0f}', file=sys.stderr)
    return torque, power


def speeds(text, redline):
    if text:
        return [float(v) for v in text.split(',')]
    step = 500 if redline >= 4000 else 250
    return [float(v) for v in range(1000, int(redline) + 1, step)]


def dyno(options):
    points = speeds(options.at, describe(options.engine))
    with ThreadPoolExecutor(JOBS) as pool:
        results = list(pool.map(lambda rpm: dyno_point(options.engine, rpm), points))
    print(f'{"rpm":>6} {"lb-ft":>7} {"hp":>6}')
    for rpm, (torque, power) in zip(points, results):
        print(f'{rpm:6.0f} {torque:7.1f} {power:6.1f}')
    torque, power = (max(range(len(points)), key=lambda i: results[i][k]) for k in (0, 1))
    print(f'peak: {results[torque][0]:.0f} lb-ft @ {points[torque]:.0f} rpm, '
          f'{results[power][1]:.0f} hp @ {points[power]:.0f} rpm')


def value_end(source, start):
    """End of a parameter value: the first comma, newline or `)` outside parentheses."""
    depth = 0
    for i in range(start, len(source)):
        c = source[i]
        if depth == 0 and (c in ',)\n' or source.startswith('//', i)):
            return i
        depth += (c == '(') - (c == ')')
    return len(source)


def edit(source, change):
    change = change.strip()
    if match := re.fullmatch(r'flow\*([\d.]+)', change):
        return re.subn(r'(\.add_flow_sample\([^,]+, )([\d.]+)',
                       lambda m: f'{m[1]}{float(m[2]) * float(match[1]):.4g}', source)
    if match := re.fullmatch(r'timing([+-][\d.]+)', change):
        return re.subn(r'(\.add_sample\([^,]*rpm, )(-?[\d.]+)( \* units\.deg)',
                       lambda m: f'{m[1]}{float(m[2]) + float(match[1]):g}{m[3]}', source)
    name, separator, value = change.partition('=')
    if not separator:
        sys.exit(f'bad change "{change}": use name=value, flow*K or timing+DEG')
    out, at, count = '', 0, 0
    for match in re.finditer(rf'(?<![\w.]){re.escape(name.strip())}:[ \t]*', source):
        if match.end() < at or '//' in source[source.rfind('\n', 0, match.start()) + 1:match.start()]:
            continue
        out += source[at:match.end()] + value.strip()
        at = value_end(source, match.end())
        out += ' ' if source.startswith('//', at) else ''
        count += 1
    return out + source[at:], count


def tune(options):
    engine = Path(options.engine)
    points = speeds(options.at, describe(engine))
    source = engine.read_text()
    variants = {'(as is)': source}
    for variant in options.variants:
        changed = source
        for change in variant.split(';'):
            changed, count = edit(changed, change)
            if not count:
                sys.exit(f'"{change.strip()}" matches nothing in {engine}; '
                         'write the parameter in the script first if it relies on a default')
        variants[variant] = changed

    files = []
    try:
        for text in variants.values():  # Beside the original, so relative imports still work
            handle, path = tempfile.mkstemp(prefix='.tune-', suffix='.mr', dir=engine.parent)
            with os.fdopen(handle, 'w') as file:
                file.write(text)
            files.append(path)
        with ThreadPoolExecutor(JOBS) as pool:
            results = list(pool.map(lambda job: dyno_point(*job), itertools.product(files, points)))
    finally:
        for path in files:
            os.unlink(path)

    width = max(map(len, variants))
    print(f'{"lb-ft / hp at rpm":{width}} ' + ' '.join(f'{rpm:>9.0f}' for rpm in points))
    for i, name in enumerate(variants):
        row = results[i * len(points):(i + 1) * len(points)]
        print(f'{name:{width}} ' + ' '.join(f'{f"{t:.0f}/{p:.0f}":>9}' for t, p in row))


# --- record and check


def record(options):
    describe(options.engine)
    engine = Path(options.engine)
    out = Path(options.out or Path('workspace/recordings', engine.parent.name, engine.stem))
    out.mkdir(parents=True, exist_ok=True)
    scenarios = [Path(s) if s.endswith('.scn') else SCENARIOS / f'{s}.scn' for s in options.scenarios]
    scenarios = scenarios or sorted(SCENARIOS.glob('*.scn'))

    def render(scenario):
        base = out / scenario.stem
        extra = ['--compress', options.compress] + (['--idle', options.idle] if options.idle else [])
        return simulate(engine, '--scenario', scenario, '--wav', f'{base}.wav', '--csv', f'{base}.csv', *extra)

    with ThreadPoolExecutor(JOBS) as pool:
        results = list(pool.map(render, scenarios))
    problems = 0
    for scenario, result in zip(scenarios, results):
        for line in result.stderr.splitlines():
            print(f'PROBLEM {scenario.stem}: {line}')
            problems += 1
    names = [s.stem for s, r in zip(scenarios, results) if r.returncode == 0]
    sys.exit(1 if inspect(out, names) + problems else 0)


def check(options):
    out = Path(options.directory)
    names = sorted(p.stem for p in out.glob('*.wav') if p.with_suffix('.csv').exists())
    sys.exit(1 if inspect(out, names) else 0)


def inspect(out, names):
    """Measures recordings and flags the faults that can't be noticed without listening."""
    import numpy as np
    from scipy.io import wavfile
    from scipy.signal import spectrogram

    problems, pictures = 0, []

    def problem(text):
        nonlocal problems
        problems += 1
        print(f'  PROBLEM: {text}')

    for name in names:
        rate, audio = wavfile.read(out / f'{name}.wav')
        audio = audio.astype(float)
        with open(out / f'{name}.csv') as file:
            rows = [{k: float(v) for k, v in row.items()} for row in csv.DictReader(file)]
        t, rpm, mph, gear, clutch, throttle = (
            np.array([row[k] for row in rows])
            for k in ('time_s', 'rpm', 'speed_mph', 'gear', 'clutch', 'throttle'))
        print(f'{out / name}.wav: {len(audio) / rate:.1f} s, {rpm.min():.0f}-{rpm.max():.0f} rpm, '
              f'up to {mph.max():.0f} mph')

        peaks = [np.abs(audio[i:i + rate]).max() for i in range(0, len(audio) - rate // 2, rate)]
        print('  level per second (% of full scale):', ' '.join(f'{p / 327.67:.0f}' for p in peaks))
        running = np.argmax(rpm > np.median(rpm) / 2)
        silent = [i for i, p in enumerate(peaks) if p < 330 and i > t[running]]
        if silent:
            problem(f'silent at {silent} s')

        energy = np.concatenate([[0], np.cumsum(audio ** 2)])  # Moving RMS over 50 ms
        first = np.clip(np.arange(len(audio)) - 1102, 0, None)
        last = np.clip(np.arange(len(audio)) + 1103, None, len(audio))
        rms = np.sqrt((energy[last] - energy[first]) / 2205) + 200
        jump = np.abs(np.diff(audio)) / rms[:-1]
        if jump.max() > 1.5:
            problem(f'click at {jump.argmax() / rate:.2f} s')
        if np.mean(np.abs(audio) >= 32700) > 1e-4:
            problem('clipped')

        for g in sorted(set(gear[gear > 0])):
            pull = (gear == g) & (clutch > 0.99) & (throttle > 0.2)
            seconds = pull.sum() * np.median(np.diff(t))
            if seconds < 0.3:
                problem(f'gear {g:.0f} was selected but never pulled')
            else:
                print(f'  gear {g:.0f}: {seconds:.1f} s under power, {rpm[pull].min():.0f}-'
                      f'{rpm[pull].max():.0f} rpm, to {mph[pull].max():.0f} mph')
        if mph.max() >= 60:
            print(f'  0-60 mph: {t[np.argmax(mph >= 60)] - t[np.argmax((gear > 0) & (clutch > 0))]:.1f} s')

        if name == 'dyno_pull':
            # Resampled by crank angle: a plain FFT smears the orders while revs change
            when = np.arange(len(audio)) / rate
            revolutions = np.cumsum(np.interp(when, t, rpm) / 60) / rate
            orders = np.arange(0.5, 12.5, 0.5)
            print('  engine orders (dB below the loudest):')
            print('     rpm ' + ' '.join(f'{o:>5g}' for o in orders))
            top = rpm.max()
            for speed in np.linspace(max(1800, 0.3 * top), 0.95 * top, 7):
                i = np.argmax((when > 0.5) & (np.interp(when, t, rpm) >= speed))
                grid = revolutions[i] + np.arange(0, 40, 1 / 256)
                spectrum = np.abs(np.fft.rfft(np.interp(grid, revolutions, audio) * np.hanning(len(grid))))
                level = np.array([spectrum[int(o * 40) - 2:int(o * 40) + 3].max() for o in orders])
                print(f'    {speed:4.0f} ' + ' '.join(f'{v:5.0f}' for v in 20 * np.log10(level / level.max())))

        f, _, power = spectrogram(audio, rate, nperseg=4096, noverlap=4096 - max(1, len(audio) // 900))
        db = 10 * np.log10(power[f < 1500] + 1e-3)
        pictures.append(np.clip((db - db.max() + 70) / 70 * 255, 0, 255).astype(np.uint8)[::-1, :890])

    if pictures:
        width = max(p.shape[1] for p in pictures)
        image = np.vstack([np.pad(p, ((0, 6), (0, width - p.shape[1])), constant_values=255) for p in pictures])
        raw = b''.join(b'\0' + row.tobytes() for row in image)

        def chunk(tag, body):
            return struct.pack('>I', len(body)) + tag + body + struct.pack('>I', zlib.crc32(tag + body))

        header = struct.pack('>IIBBBBB', image.shape[1], image.shape[0], 8, 0, 0, 0, 0)
        path = out / 'spectrograms.png'
        path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header)
                         + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
        print(f'{path}: 0-1500 Hz, top to bottom: {", ".join(names)}')
    print(f'{problems} problem(s)' if problems else 'no problems found')
    return problems


# --- test


def test(_):
    binary = (BUILD / 'engine-sim-tests').absolute()
    listing = subprocess.run([binary, '--gtest_list_tests'], text=True, capture_output=True).stdout
    names, suite = [], ''
    for line in listing.splitlines():
        if line.endswith('.'):
            suite = line
        elif line.startswith('  '):
            names.append(suite + line.strip())

    def run(name):
        with tempfile.TemporaryDirectory() as scratch:  # Some tests write files
            try:
                return subprocess.run([binary, f'--gtest_filter={name}'], cwd=scratch, text=True,
                                      errors='replace', capture_output=True, timeout=60)
            except subprocess.TimeoutExpired:
                return subprocess.CompletedProcess(name, 1, 'timed out', '')

    with ThreadPoolExecutor(JOBS) as pool:
        results = dict(zip(names, pool.map(run, names)))
    known = {line.split()[0] for line in KNOWN_FAILURES.read_text().splitlines()
             if line.strip() and not line.startswith('#')}
    failed = {name for name, result in results.items() if result.returncode}
    for name in sorted(failed - known):
        print(f'FAILED {name}\n{results[name].stdout[-1500:]}')
    for name in sorted(known - failed):
        print(f'now passes, remove it from {KNOWN_FAILURES}: {name}')
    print(f'{len(names) - len(failed)} passed, {len(failed & known)} known failures, '
          f'{len(failed - known)} new failures')
    sys.exit(1 if failed - known or not names else 0)


def main():
    parser = argparse.ArgumentParser(prog='./sim', description='Headless engine simulator. Rebuilds itself when '
                                     'sources change. Paths are relative to the repository root.')
    commands = parser.add_subparsers(dest='command', required=True, metavar='COMMAND')

    def add(name, function, text, **kwargs):
        command = commands.add_parser(name, help=text, description=text, **kwargs)
        command.set_defaults(function=function)
        return command

    add('build', None, 'compile, showing the full output')
    add('test', test, "run the project's unit tests; fails only on failures not already known")

    command = add('info', lambda o: describe(o.engine), 'compile an engine script and print its basic figures')
    command.add_argument('engine')

    command = add('dyno', dyno, 'full-throttle torque and power curve')
    command.add_argument('engine')
    command.add_argument('--at', metavar='RPM,RPM,...', help='speeds to measure (default: up to redline)')

    command = add('tune', tune, 'compare the dyno curve of variants of an engine script',
                  formatter_class=argparse.RawDescriptionHelpFormatter,
                  epilog='a variant is one or more changes separated by ";":\n'
                         '  name=value    set every `name: ...` parameter in the script\n'
                         '  flow*1.1      scale the cylinder head flow tables\n'
                         '  timing+4      add degrees to the ignition timing curve\n\n'
                         'example:\n  ./sim tune cars/s197-mustang/v6.mr --at 3500,5300 \\\n'
                         '      "flow*1.1" "max_burning_efficiency=0.92; timing+2"')
    command.add_argument('engine')
    command.add_argument('variants', nargs='+', metavar='VARIANT')
    command.add_argument('--at', metavar='RPM,RPM,...')

    command = add('record', record, 'render scenarios to WAV and CSV, then check them')
    command.add_argument('engine')
    command.add_argument('scenarios', nargs='*', help='names or .scn files (default: every stock scenario)')
    command.add_argument('--out', help='default: workspace/recordings/CAR/ENGINE')
    command.add_argument('--compress', type=float, default=3, help='level compression; 1 = none (default 3)')
    command.add_argument('--idle', type=float, help='idle controller speed (default 12%% of redline)')

    command = add('check', check, 'measure existing recordings and flag faults')
    command.add_argument('directory')

    command = add('exec', None, 'run any command in the container')
    command.add_argument('arguments', nargs=argparse.REMAINDER)

    options = parser.parse_args()
    if options.command == 'exec':
        sys.exit(subprocess.run(options.arguments).returncode)
    build(verbose=options.command == 'build')
    if options.function:
        options.function(options)


if __name__ == '__main__':
    main()
