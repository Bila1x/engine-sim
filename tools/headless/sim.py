"""Command line behind ./sim. Runs inside the container, from the repository root."""
import argparse
import fcntl
import itertools
import os
import re
import secrets
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

BUILD = Path('build/headless')
# Copies private to this process, so that another ./sim can rebuild meanwhile
PROGRAMS = Path(tempfile.gettempdir(), f'engine-sim-{os.getpid()}')
RUNNER = PROGRAMS / 'engine-sim-headless'
TESTS = PROGRAMS / 'engine-sim-tests'
SCENARIOS = Path('tools/headless/scenarios')
KNOWN_FAILURES = Path('tools/headless/known-test-failures.txt')
JOBS = max(1, (os.cpu_count() or 4) - 2)
PATHS = '(paths are relative to the repository root and must be inside it)'

temporary = set()  # Files to remove even when interrupted


def interrupted(number, _):
    for path in temporary:
        path.unlink(missing_ok=True)
    print(f'interrupted by {signal.Signals(number).name}', file=sys.stderr, flush=True)
    os._exit(128 + number)  # Ends the container, and with it any runners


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
        PROGRAMS.mkdir(exist_ok=True)
        for program in (RUNNER, TESTS):
            shutil.copy(BUILD / program.name, program)


def simulate(*arguments):
    return subprocess.run([RUNNER, *map(str, arguments)], text=True, capture_output=True)


def complaints(result):
    """Everything that went wrong in a run of the runner, one item per line it printed."""
    lines = result.stderr.splitlines()
    if result.returncode < 0:
        name = signal.Signals(-result.returncode).name
        lines.append(f'the runner was killed by {name}; ' + (
            'the machine may be out of memory' if name == 'SIGKILL' else
            'check that the engine script has a crankshaft, cylinder heads and an ignition module'))
    elif result.returncode and not lines:
        lines.append(f'the runner failed with status {result.returncode} and no message')
    return lines


def run(*arguments):
    result = simulate(*arguments)
    if result.returncode:
        sys.exit('\n'.join(complaints(result)))
    return result.stdout


def describe(engine, *arguments):
    """Prints the engine's basic figures and returns its redline."""
    text = run(engine, *arguments).strip()
    print(text)
    return float(re.search(r'redline (\d+)', text)[1])


# --- dyno and tune


def dyno_point(engine, rpm):
    measured, torque, power = map(float, run(engine, '--dyno', rpm, rpm, 1).splitlines()[2].split())
    if abs(measured - rpm) > 0.03 * rpm:
        print(f'warning: asked for {rpm:.0f} rpm, got {measured:.0f}', file=sys.stderr)
    return torque, power


def rpm_list(text):
    speeds = [float(v) for v in text.split(',')]
    if not all(0 < v < 1e5 for v in speeds):
        raise ValueError
    return speeds


def default_speeds(redline):
    step = 500 if redline >= 4000 else 250
    return [float(v) for v in range(1000, int(redline) + 1, step)]


def dyno(options):
    redline = describe(options.engine)
    points = options.at or default_speeds(redline)
    with ThreadPoolExecutor(JOBS) as pool:
        results = list(pool.map(lambda rpm: dyno_point(options.engine, rpm), points))
    print(f'{"rpm":>6} {"lb-ft":>7} {"hp":>6}')
    for rpm, (torque, power) in zip(points, results):
        print(f'{rpm:6.0f} {torque:7.1f} {power:6.1f}')
    torque, power = (max(range(len(points)), key=lambda i: results[i][k]) for k in (0, 1))
    print(f'peak: {results[torque][0]:.0f} lb-ft @ {points[torque]:.0f} rpm, '
          f'{results[power][1]:.0f} hp @ {points[power]:.0f} rpm')


def value_end(source, start):
    """End of a parameter value: the first , ; ) or comment outside parentheses."""
    depth, end = 0, len(source)
    for token in re.compile(r'"[^"\n]*"|//.*|[(),;]').finditer(source, start):
        if depth == 0 and (token[0] in ',;)' or token[0].startswith('//')):
            end = token.start()
            break
        depth += (token[0] == '(') - (token[0] == ')')
    return start + len(source[start:end].rstrip())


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
    for match in re.finditer(rf'(?<![\w.]){re.escape(name.strip())}:(?:\s|//.*\n)*', source):
        if match.end() < at or '//' in source[source.rfind('\n', 0, match.start()) + 1:match.start()]:
            continue
        out += source[at:match.end()] + value.strip()
        at = value_end(source, match.end())
        count += 1
    return out + source[at:], count


def tune(options):
    engine = Path(options.engine)
    redline = describe(engine)
    points = options.at or default_speeds(redline)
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

    def measure(job):
        (name, file), rpm = job
        try:
            return dyno_point(file, rpm)
        except SystemExit as failure:  # Its text names the temporary file
            lines = variants[name].splitlines()
            text = re.sub(rf'{re.escape(file.stem)}\((\d+)\).*', lambda m: '\n    '.join(
                [m[0], *lines[int(m[1]) - 1:int(m[1])]]), str(failure))
            sys.exit(f'variant "{name}" failed:\n{text.replace(file.stem, engine.stem)}')

    # Beside the original, so relative imports still work
    token = secrets.token_hex(4)
    files = {name: engine.with_name(f'.tune-{token}-{i}.mr') for i, name in enumerate(variants)}
    temporary.update(files.values())
    try:
        for name, file in files.items():
            file.write_text(variants[name])
        with ThreadPoolExecutor(JOBS) as pool:
            results = list(pool.map(measure, itertools.product(files.items(), points)))
    finally:
        for file in files.values():
            file.unlink(missing_ok=True)

    width = max(map(len, variants))
    print(f'{"lb-ft / hp at rpm":{width}} ' + ' '.join(f'{rpm:>9.0f}' for rpm in points))
    for i, name in enumerate(variants):
        row = results[i * len(points):(i + 1) * len(points)]
        print(f'{name:{width}} ' + ' '.join(f'{f"{t:.0f}/{p:.0f}":>9}' for t, p in row))


# --- record and check


def finish(problems):
    print(f'{problems} problem(s)' if problems else 'no problems found')
    sys.exit(1 if problems else 0)


def record(options):
    engine = Path(options.engine)
    listener = [] if options.listener == 'outside' else ['--listener', options.listener]
    name = '_'.join([engine.stem, *listener[1:]])
    out = Path(options.out or Path('workspace/recordings', engine.parent.name, name))
    if not out.resolve().is_relative_to(Path.cwd()):
        sys.exit(f"can't record to {out} {PATHS}")
    scenarios = [Path(s) if s.endswith('.scn') else SCENARIOS / f'{s}.scn' for s in options.scenarios]
    scenarios = scenarios or sorted(SCENARIOS.glob('*.scn'))
    for scenario in scenarios:
        if not scenario.is_file():
            sys.exit(f'no such scenario: {scenario} {PATHS}')
    names = [s.stem for s in scenarios]
    if len(set(names)) < len(names):
        sys.exit('two of these scenarios have the same name, so they would overwrite each other: '
                 + ', '.join(map(str, scenarios)))

    describe(engine, *listener)
    out.mkdir(parents=True, exist_ok=True)
    for old in ['spectrograms.png', *(f'{name}{suffix}' for name in names for suffix in ('.wav', '.csv'))]:
        (out / old).unlink(missing_ok=True)

    def render(scenario):
        base = out / scenario.stem
        extra = ['--compress', options.compress, *listener] + (['--idle', options.idle] if options.idle else [])
        return simulate(engine, '--scenario', scenario, '--wav', f'{base}.wav', '--csv', f'{base}.csv', *extra)

    with ThreadPoolExecutor(JOBS) as pool:
        results = dict(zip(names, pool.map(render, scenarios)))
    problems = 0
    for name, result in results.items():
        for line in complaints(result):
            print(f'PROBLEM {name}: {line}')
            problems += 1
    finish(problems + inspect(out, [name for name in names if results[name].returncode == 0]))


def check(options):
    out = Path(options.directory)
    if not out.is_dir():
        sys.exit(f'no such folder: {out} {PATHS}')
    names = sorted({p.stem for p in out.iterdir() if p.suffix in ('.wav', '.csv')})
    if not names:
        sys.exit(f'no recordings in {out}')
    finish(inspect(out, names))


def load(base):
    """A recording's sample rate, audio and telemetry; ValueError if they can't be measured."""
    import numpy as np
    from scipy.io import wavfile

    for suffix, content in (('.wav', 'audio'), ('.csv', 'telemetry')):
        if not Path(f'{base}{suffix}').exists():
            raise ValueError(f'there is no {base}{suffix}, so its {content} is unknown; record it again')
    try:
        rate, audio = wavfile.read(f'{base}.wav')
    except Exception as error:  # Damaged files fail in many ways
        raise ValueError(f'unreadable audio: {error}')
    seconds = len(audio) / rate
    if seconds < 1:
        raise ValueError(f'{seconds:.2f} s is too short to check; record at least 1 s')
    try:
        log = np.atleast_1d(np.genfromtxt(f'{base}.csv', delimiter=',', names=True))
        intact = not any(np.isnan(log[column]).any() for column in log.dtype.names)
        intact = intact and abs(log['time_s'][-1] - seconds) < 0.2
    except Exception:
        intact = False
    if not intact:
        raise ValueError(f"the telemetry is damaged or doesn't match the {seconds:.1f} s of audio; record it again")
    return rate, audio.astype(float), log


def silences(audio, rate):
    """Start and end, in seconds, of every stretch over 0.5 s with nothing to hear."""
    import numpy as np

    # Even uncompressed idle, 60 dB below full throttle, reaches a level of 6; a dead engine is at 0
    loud = np.concatenate([[0], np.flatnonzero(np.abs(audio) > 2), [len(audio)]])
    return [(loud[i] / rate, loud[i + 1] / rate) for i in np.flatnonzero(np.diff(loud) > rate / 2)]


def clicks(audio, rate):
    """Times of isolated spikes and jumps, which reach far above 14 kHz, where an engine has almost nothing."""
    import numpy as np
    from scipy.ndimage import percentile_filter
    from scipy.signal import firwin

    high = np.abs(np.convolve(audio, firwin(63, 14000, pass_zero=False, fs=rate), 'valid'))
    block = rate // 100
    peaks = high[:len(high) // block * block].reshape(-1, block).max(1)
    usual = percentile_filter(peaks, 75, 51, mode='nearest') + 3  # Over 0.5 s; 3 is about the rounding noise
    # Clean recordings of 15 engines stay below 5 times the usual
    return (np.flatnonzero(peaks > 10 * usual) + 0.5) * block / rate


def inspect(out, names):
    """Measures recordings, flags the faults that can't be noticed without listening and counts them."""
    import numpy as np
    from scipy.signal import spectrogram

    problems, pictures = 0, {}

    def problem(text):
        nonlocal problems
        problems += 1
        print(f'  PROBLEM: {text}')

    for name in names:
        print(f'{out / name}.wav: ', end='')
        try:
            rate, audio, log = load(out / name)
        except ValueError as error:
            print('not checked')
            problem(error)
            continue
        t, rpm, mph, gear, clutch, throttle = (
            log[column] for column in ('time_s', 'rpm', 'speed_mph', 'gear', 'clutch', 'throttle'))
        print(f'{len(audio) / rate:.1f} s, {rpm.min():.0f}-{rpm.max():.0f} rpm, up to {mph.max():.0f} mph')

        levels = [np.abs(audio[i:i + rate]).max() for i in range(0, len(audio) - rate // 2, rate)]
        print('  level per second (% of full scale):', ' '.join(f'{v / 327.67:.0f}' for v in levels))
        should_run = log['should_run'] if 'should_run' in log.dtype.names else rpm > 100
        for start, end in silences(audio, rate):
            if np.interp(np.arange(start, end, 0.01), t, should_run).sum() * 0.01 > 0.4:
                problem(f'silent from {start:.1f} to {end:.1f} s')
        if len(found := clicks(audio, rate)):
            problem('click at ' + ', '.join(f'{v:.2f}' for v in found[:5]) + ' s'
                    + (f' and {len(found) - 5} more' if len(found) > 5 else ''))

        for g in sorted(set(gear[gear > 0])):
            pull = (gear == g) & (clutch > 0.99) & (throttle > 0.1)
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
                if i == 0 or grid[-1] > revolutions[-1]:
                    continue  # Never got there, or too late to measure
                spectrum = np.abs(np.fft.rfft(np.interp(grid, revolutions, audio) * np.hanning(len(grid))))
                level = np.array([spectrum[int(o * 40) - 2:int(o * 40) + 3].max() for o in orders])
                print(f'    {speed:4.0f} ' + ' '.join(f'{v:5.0f}' for v in 20 * np.log10(level / level.max() + 1e-9)))

        f, _, power = spectrogram(audio, rate, nperseg=4096, noverlap=4096 - max(1, len(audio) // 900))
        db = 10 * np.log10(power[f < 1500] + 1e-3)
        pictures[name] = np.clip((db - db.max() + 70) / 70 * 255, 0, 255).astype(np.uint8)[::-1, :890]

    if pictures:
        width = max(p.shape[1] for p in pictures.values())
        image = np.vstack([np.pad(p, ((0, 6), (0, width - p.shape[1])), constant_values=255)
                           for p in pictures.values()])
        raw = b''.join(b'\0' + row.tobytes() for row in image)

        def chunk(tag, body):
            return struct.pack('>I', len(body)) + tag + body + struct.pack('>I', zlib.crc32(tag + body))

        header = struct.pack('>IIBBBBB', image.shape[1], image.shape[0], 8, 0, 0, 0, 0)
        path = out / 'spectrograms.png'
        path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header)
                         + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
        print(f'{path}: 0-1500 Hz, top to bottom: {", ".join(pictures)}')
    return problems


# --- test


def test(_):
    listing = subprocess.run([TESTS, '--gtest_list_tests'], text=True, capture_output=True).stdout
    names, suite = [], ''
    for line in listing.splitlines():
        if line.endswith('.'):
            suite = line
        elif line.startswith('  '):
            names.append(suite + line.strip())

    def run(name):
        with tempfile.TemporaryDirectory() as scratch:  # Some tests write files
            try:
                return subprocess.run([TESTS, f'--gtest_filter={name}'], cwd=scratch, text=True,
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
    print(f'simulator: {len(names) - len(failed)} passed, {len(failed & known)} known failures')

    suite = unittest.defaultTestLoader.discover('tools/headless')
    tools = unittest.TextTestRunner(sys.stdout, verbosity=0).run(suite)
    new = len(failed - known) + len(tools.failures) + len(tools.errors)
    print(f'{new} new failure(s)' if new else 'no new failures')
    sys.exit(1 if new or not names or not tools.testsRun else 0)


def main():
    parser = argparse.ArgumentParser(prog='./sim', description='Headless engine simulator. Rebuilds itself when '
                                     'sources change. Paths are relative to the repository root.')
    commands = parser.add_subparsers(dest='command', required=True, metavar='COMMAND')

    def add(name, function, text, **kwargs):
        command = commands.add_parser(name, help=text, description=text, **kwargs)
        command.set_defaults(function=function)
        return command

    add('build', None, 'compile, showing the full output')
    add('test', test, "run the simulator's unit tests, then this tool's; fails only on failures not already known")

    command = add('info', lambda o: describe(o.engine), 'compile an engine script and print its basic figures')
    command.add_argument('engine')

    command = add('dyno', dyno, 'full-throttle torque and power curve')
    command.add_argument('engine')
    command.add_argument('--at', metavar='RPM,RPM,...', type=rpm_list,
                         help='speeds to measure (default: up to redline)')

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
    command.add_argument('--at', metavar='RPM,RPM,...', type=rpm_list)

    command = add('record', record, 'render scenarios to WAV and CSV, then check them')
    command.add_argument('engine')
    command.add_argument('scenarios', nargs='*', help='names or .scn files (default: every stock scenario)')
    command.add_argument('--out', help='default: workspace/recordings/CAR/ENGINE, or ENGINE_LISTENER if not outside')
    command.add_argument('--listener', choices=('outside', 'tailpipe', 'cabin'), default='outside',
                         help='where to listen from, if the car has responses for it (default outside)')
    command.add_argument('--compress', type=float, default=3, help='level compression; 1 = none (default 3)')
    command.add_argument('--idle', type=float, help='idle controller speed (default 12%% of redline)')

    command = add('check', check, 'measure existing recordings and flag silence, clicks and skipped gears; '
                  'docs/simulator-notes.md says what this can miss')
    command.add_argument('directory')

    command = add('exec', None, 'run any command in the container')
    command.add_argument('arguments', nargs=argparse.REMAINDER, metavar='COMMAND ...')

    options = parser.parse_args()
    if options.command == 'exec':
        if not options.arguments:
            command.error('give a command to run')
        try:
            os.execvp(options.arguments[0], options.arguments)
        except OSError as error:
            sys.exit(f"can't run {options.arguments[0]}: {error.strerror}")
    for number in (signal.SIGINT, signal.SIGTERM):
        signal.signal(number, interrupted)
    build(verbose=options.command == 'build')
    if options.function:
        options.function(options)


if __name__ == '__main__':
    main()
