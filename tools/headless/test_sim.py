"""Tests of the command line and the runner; `./sim test` runs them."""
import contextlib
import fcntl
import io
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from unittest import mock

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfiltfilt

import sim

MUSTANG = Path('cars/s197-mustang/v6.mr')
LS = Path('assets/engines/atg-video-2/07_gm_ls.mr')


def cli(*arguments):
    """Exit status and output of a ./sim command, using the programs already built."""
    output = io.StringIO()
    with mock.patch.object(sys, 'argv', ['./sim', *map(str, arguments)]), mock.patch.object(sim, 'build'), \
            contextlib.redirect_stdout(output), contextlib.redirect_stderr(output):
        try:
            sim.main()
            status = 0
        except SystemExit as end:
            status = end.code or 0
            if isinstance(status, str):
                print(status)
                status = 1
    return status, output.getvalue()


class Case(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory(dir='build')
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)

    def write(self, name, text):
        path = self.folder / name
        path.write_text(text)
        return path

    def play(self, commands, engine=MUSTANG, name='test'):
        """Runs a scenario without audio, which is much faster."""
        scenario = self.write(f'{name}.scn', commands.replace('; ', '\n'))
        result = sim.simulate(engine, '--scenario', scenario, '--csv', self.folder / f'{name}.csv')
        return result.returncode, result.stderr

    def telemetry(self):
        return np.genfromtxt(self.folder / 'test.csv', delimiter=',', names=True)


class Record(Case):
    def test_killed_renderer(self):
        runner = self.write('runner', '#!/bin/sh\n[ $# = 1 ] || kill -KILL $$\necho "X: redline 6000 rpm"\n')
        runner.chmod(0o755)
        stale = [self.write(name, 'from an earlier run') for name in ('idle.wav', 'idle.csv', 'spectrograms.png')]
        with mock.patch.object(sim, 'RUNNER', runner.absolute()):
            status, output = cli('record', MUSTANG, 'idle', '--out', self.folder)
        self.assertEqual(status, 1)
        self.assertIn('PROBLEM idle: the runner was killed by SIGKILL', output)
        self.assertEqual(output.splitlines()[-1], '1 problem(s)')
        self.assertFalse(any(path.exists() for path in stale))

    def test_total_includes_the_runners_problems(self):
        scenario = self.write('typo.scn', 'start\nwait 5s\n')
        status, output = cli('record', MUSTANG, scenario, '--out', self.folder)
        self.assertEqual(status, 1)
        self.assertIn('typo.scn:2: expected a number, not `5s`', output)
        self.assertEqual(output.splitlines()[-1], '1 problem(s)')

    def test_refuses_what_it_cannot_save(self):
        other = self.write('idle.scn', 'start\n')
        for arguments, message in ((['--out', '/tmp/x'], "can't record to /tmp/x"),
                                   (['nosuch'], 'no such scenario'),
                                   (['idle', other], 'the same name')):
            status, output = cli('record', MUSTANG, *arguments)
            self.assertEqual(status, 1)
            self.assertIn(message, output)

    def test_listener(self):
        # In a folder of its own, so that the recordings are too
        shutil.copy(LS, self.folder)
        scenario = self.write('blip.scn', 'start\nthrottle 0.3\nwait 1.5\n')
        recordings = Path('workspace/recordings', self.folder.name)
        self.addCleanup(shutil.rmtree, recordings, ignore_errors=True)
        muffled = {}
        for listener in ('outside', 'cabin'):
            status, output = cli('record', self.folder / LS.name, scenario, '--listener', listener)
            self.assertEqual(status, 0, output)
        for name in (LS.stem, f'{LS.stem}_cabin'):
            rate, audio = wavfile.read(recordings / name / 'blip.wav')
            power, f = np.abs(np.fft.rfft(audio)) ** 2, np.fft.rfftfreq(len(audio), 1 / rate)
            muffled[name] = 10 * np.log10(power[(f > 50) & (f < 160)].sum() / power[(f > 600) & (f < 1500)].sum())
        self.assertGreater(muffled[f'{LS.stem}_cabin'], muffled[LS.stem] + 6)


    def test_both_listeners(self):
        scenario = self.write('blip.scn', 'start\nthrottle 0.3\nwait 1\n')
        for listener in ('both', 'outside', 'cabin'):
            status, output = cli('record', LS, scenario, '--listener', listener, '--out', self.folder / listener)
            self.assertEqual((status, output.splitlines()[-1]), (0, 'no problems found'), output)
        for together, alone in (('both', 'outside'), ('both_cabin', 'cabin')):
            self.assertTrue((self.folder / together / 'spectrograms.png').exists())
            self.assertEqual(*((self.folder / name / 'blip.wav').read_bytes() for name in (together, alone)))

    def test_levelling_waits_for_the_sound(self):
        # Idle, then a blip at 1.5 s. Uncompressed, the same run shows what gain the levelling applied
        scenario = self.write('blip.scn', 'start\nwait 2\nrecord\nwait 1.5\nthrottle 0.45 0.12\nwait 0.6\n')
        audio = {}
        for name, extra in (('levelled', []), ('plain', ['--compress', 1])):
            status, output = cli('record', MUSTANG, scenario, '--out', self.folder / name, *extra)
            self.assertEqual(status, 0, output)
            rate, samples = wavfile.read(self.folder / name / 'blip.wav')
            blocks = samples[:len(samples) // (rate // 20) * (rate // 20)].reshape(-1, rate // 20)
            audio[name] = 10 * np.log10((blocks.astype(float) ** 2).mean(1) + 1e-3)
        gain, plain = audio['levelled'] - audio['plain'], audio['plain']
        idle = np.median(gain[10:20])
        loud = np.argmax(plain > np.median(plain[10:20]) + 12)  # The first 50 ms in which the blip is heard
        self.assertGreaterEqual(loud, 30)
        self.assertGreater(gain[20:loud].min(), idle - 4)
        self.assertLess(gain[np.argmax(plain)], idle - 8)  # Loud parts are still turned down


class Compare(Case):
    def tone(self, name, frequency, amplitude, rpm=None, rate=44100):
        t = np.arange(3 * rate) / rate
        wavfile.write(self.folder / name, rate, np.round(
            amplitude * 32767 * np.sin(2 * np.pi * frequency * t)).astype(np.int16))
        if rpm:
            self.write(name.replace('.wav', '.csv'), f'time_s,rpm\n0,{rpm}\n3,{rpm}\n')
        return self.folder / name

    def rows(self, *arguments):
        """The table rows: a list of numbers for every label, in order of appearance."""
        status, output = cli('compare', *arguments)
        self.assertEqual(status, 0, output)
        rows = {}
        for label, values in re.findall(r'^ +(\d(?:-1)?) ((?: *[+-]?[\d.]+)+)$', output, re.M):
            rows.setdefault(label, []).append([float(v) for v in values.split()])
        return rows, output

    def test_levels(self):
        # A sine at half of full scale is at -9.0 dB; A-weighting takes 19.1 dB off 100 Hz and nothing off 1 kHz
        rows, _ = self.rows(self.tone('a.wav', 1000, 0.5), self.tone('b.wav', 100, 0.5, rate=48000))
        self.assertAlmostEqual(rows['1'][0][0], -9.0, delta=0.15)
        self.assertAlmostEqual(rows['1'][0][6], -9.0, delta=0.15)
        self.assertAlmostEqual(rows['2-1'][0][0], -19.1, delta=0.3)
        self.assertAlmostEqual(rows['2'][0][3], -9.0, delta=0.15)

    def test_orders(self):
        # 150 Hz is order 3 at 3000 rpm and order 6 at 1500
        rows, _ = self.rows(self.tone('a.wav', 150, 0.5, 3000), self.tone('b.wav', 150, 0.5, 1500))
        for label, order in (('1', 3), ('2', 6)):
            levels = rows[label][1]
            self.assertEqual(np.argmax(levels), order * 2 - 1)
            self.assertAlmostEqual(max(levels), -9.0, delta=0.15)

    def test_match_level(self):
        loud, quiet = self.tone('a.wav', 1000, 0.5), self.tone('b.wav', 1000, 0.25)
        self.assertAlmostEqual(self.rows(loud, quiet)[0]['2-1'][0][6], -6.0, delta=0.1)
        rows, output = self.rows(loud, quiet, '--match-level')
        self.assertAlmostEqual(rows['2-1'][0][6], 0, delta=0.1)
        self.assertIn('+6.0 dB on 2', output)
        self.assertIn('no engine orders for 1', output)

    def test_tone(self):
        # A hum at 300 Hz over noise: it is the sharpest peak, and noise alone has none
        rate, noise = 44100, np.random.default_rng(0).normal(0, 0.05, 3 * 44100)
        hum = 0.1 * np.sin(2 * np.pi * 300 * np.arange(len(noise)) / rate)
        for name, audio in (('noise.wav', noise), ('hum.wav', noise + hum)):
            wavfile.write(self.folder / name, rate, np.round(audio * 32767).astype(np.int16))
        _, output = self.rows(self.tone('a.wav', 1000, 0.5), self.folder / 'noise.wav', self.folder / 'hum.wav')
        self.assertIn('1: brightness centre 1000 Hz', output)
        (_, _), (_, quiet), (frequency, loud) = re.findall(r'sharpest peaks (\d+) Hz \+(\d+) dB', output)
        self.assertLess(int(quiet), 5)
        self.assertAlmostEqual(int(frequency), 300, delta=10)
        self.assertGreater(int(loud), 15)

    def test_range(self):
        path = self.tone('a.wav', 1000, 0.5)
        rate, audio = wavfile.read(path)
        audio = audio.copy()
        audio[rate:] //= 2
        wavfile.write(path, rate, audio)
        rows, _ = self.rows(f'{path}@0-1', f'{path}@1.5-2.5')
        self.assertAlmostEqual(rows['2-1'][0][0], -6.0, delta=0.1)

    def test_unusable(self):
        path = self.tone('a.wav', 1000, 0.5)
        for argument, message in ((self.folder / 'nosuch.wav', 'no such recording'),
                                  (self.write('bad.wav', 'not audio'), "can't read"),
                                  (f'{path}@2-9', 'lasts 3.0 s'), (f'{path}@2-1', 'at least 0.2 s')):
            status, output = cli('compare', argument)
            self.assertEqual(status, 1)
            self.assertIn(message, output)


class Check(Case):
    """Damages a clean recording in ways that the checks must notice."""

    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory(dir='build')
        cls.addClassCleanup(folder.cleanup)
        cls.clean = Path(folder.name)
        scenario = cls.clean / 'drive.scn'
        scenario.write_text('start\nwait 1\nrecord\nwait 1.3\nthrottle 0.4 0.2\nwait 1.2\nthrottle 0 0.2\n'
                            'wait 2\nignition off\nwait 2\n')
        # Uncompressed, idle is almost as quiet as a dead engine
        cls.recorded = cli('record', MUSTANG, scenario, '--out', cls.clean, '--compress', 1)

    def setUp(self):
        super().setUp()
        self.rate, self.audio = wavfile.read(self.clean / 'drive.wav')
        self.audio = self.audio.copy()
        self.csv = (self.clean / 'drive.csv').read_text()
        self.at = int(2.4 * self.rate)  # Full throttle

    def check(self):
        wavfile.write(self.folder / 'drive.wav', self.rate, self.audio)
        self.write('drive.csv', self.csv)
        return cli('check', self.folder)

    def assertProblem(self, text):
        status, output = self.check()
        self.assertEqual((status, output.splitlines()[-1]), (1, '1 problem(s)'), output)
        self.assertRegex(output, f'PROBLEM: {text}')

    def test_quiet_idle_and_shutdown_are_fine(self):
        for status, output in (self.recorded, self.check()):
            self.assertEqual((status, output.splitlines()[-1]), (0, 'no problems found'), output)

    def test_spike(self):
        self.audio[self.at] = np.clip(int(self.audio[self.at]) + 5000, -32768, 32767)
        self.assertProblem('click at 2.(39|40) s')

    def test_splice(self):
        # About 1 cut in 6 joins where the waveform lines up and can't be heard: take one that jumps
        ends = np.arange(self.at + 900, self.at + 1100)
        end = ends[np.argmax(np.abs(self.audio[ends].astype(int) - int(self.audio[self.at - 1])))]
        self.audio = np.delete(self.audio, slice(self.at, end))
        self.assertProblem('click at 2.(39|40) s')

    def test_gap(self):
        # With faded edges: a hard cut is a click too
        t = np.arange(len(self.audio)) / self.rate
        self.audio = np.round(self.audio * np.interp(t, [0.38, 0.4, 1.2, 1.22], [1, 0, 0, 1])).astype(np.int16)
        self.assertProblem('silent from 0.4 to 1.2 s')

    def test_dead_engine(self):
        self.csv = '\n'.join(line[:-1] + '1' if line.endswith(',0') else line for line in self.csv.splitlines())
        self.assertProblem('silent from')

    def test_mismatched_telemetry(self):
        self.csv = self.csv[:len(self.csv) // 2]
        self.assertProblem('the telemetry is damaged')

    def test_very_short(self):
        self.audio = self.audio[:100]
        self.assertProblem('0.00 s is too short to check')

    def test_missing_files(self):
        for path, message in ((self.folder / 'nosuch', 'no such folder'), (self.folder, 'no recordings in')):
            status, output = cli('check', path)
            self.assertEqual(status, 1)
            self.assertIn(message, output)
        self.check()
        (self.folder / 'drive.csv').unlink()
        status, output = cli('check', self.folder)
        self.assertEqual((status, output.splitlines()[-1]), (1, '1 problem(s)'))
        self.assertIn('there is no', output)


class Tune(Case):
    def test_edit(self):
        for source, expected in (
                ('input a: 7 * cc; // 9.7:1', 'input a: X; // 9.7:1'),
                ('a:\n    b + c,\n    d: 1', 'a:\n    X,\n    d: 1'),
                ('a: // why\n    b // how\n)', 'a: // why\n    X // how\n)'),
                ('f(a: g(b, c; d), e: 1)', 'f(a: X, e: 1)'),
                ('f(a: "x, y")\n// a: 1\nba: 1', 'f(a: X)\n// a: 1\nba: 1')):
            self.assertEqual(sim.edit(source, 'a=X'), (expected, 1))

    def test_real_engine(self):
        status, output = cli('tune', MUSTANG, '--at', 3500, 'chamber_volume=70 * units.cc')
        self.assertEqual(status, 0, output)
        self.assertRegex(output, r'chamber_volume=70 \* units.cc +2\d\d/1\d\d')

    def test_broken_variant(self):
        status, output = cli('tune', MUSTANG, '--at', 3500, 'chamber_volume=70 * units.nosuch')
        self.assertEqual(status, 1)
        self.assertIn('variant "chamber_volume=70 * units.nosuch" failed', output)
        self.assertRegex(output, r'\nv6\(\d+\): error .*\n +input chamber_volume: 70 \* units.nosuch;')
        self.assertNotIn('.tune-', output)

    def test_interrupted(self):
        engine = self.write('v6.mr', MUSTANG.read_text())
        process = subprocess.Popen([sys.executable, sim.__file__, 'tune', engine, 'flow*1.1'],
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        while process.poll() is None and not list(self.folder.glob('.tune-*')):
            time.sleep(0.01)
        process.terminate()
        self.assertNotIn('Traceback', process.communicate()[0])
        self.assertEqual(process.returncode, 128 + signal.SIGTERM)
        self.assertEqual(list(self.folder.glob('.tune-*')), [])


class Runner(Case):
    def test_survives_a_rebuild(self):
        program, aside = sim.BUILD / sim.RUNNER.name, sim.BUILD / 'aside'
        with open(sim.BUILD / '.lock', 'w') as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            program.rename(aside)
            try:
                self.assertEqual(cli('info', MUSTANG)[0], 0)
            finally:
                aside.rename(program)

    def test_record_restarts_the_telemetry(self):
        self.assertEqual(self.play('start; wait 3; record; wait 1'), (0, ''))
        self.assertNotIn(b'\0', (self.folder / 'test.csv').read_bytes())
        times = self.telemetry()['time_s']
        self.assertAlmostEqual(times[0], 0, delta=0.05)
        self.assertAlmostEqual(times[-1], 1, delta=0.05)
        self.assertTrue((np.diff(times) > 0).all())

    def test_telemetry_matches_the_audio(self):
        # Each row's peak is that of the last of the four frames it stands for
        scenario = self.write('blip.scn', 'start\nwait 0.5\nrecord\nthrottle 0.4 0.3\nwait 1\nthrottle 0\nwait 0.5\n')
        wav, csv = self.folder / 'blip.wav', self.folder / 'blip.csv'
        result = sim.simulate(MUSTANG, '--scenario', scenario, '--compress', 1, '--wav', wav, '--csv', csv)
        self.assertEqual((result.returncode, result.stderr), (0, ''))
        rate, audio = wavfile.read(wav)
        log = np.genfromtxt(csv, delimiter=',', names=True)
        times, peaks = log['time_s'], log['peak_audio']
        frame = np.median(np.diff(times)) / 4
        self.assertGreater(len(audio) / rate, times[-1] - 0.001)

        def loudest(margin):  # With the frame's edges moved outwards by this many samples
            return np.array([np.abs(audio[max(0, round((t - frame) * rate) - margin):round(t * rate) + margin]
                                    .astype(float)).max() for t in times])

        scale = np.median(loudest(0) / peaks)
        self.assertTrue((peaks * scale >= loudest(-3) * 0.99 - 2).all())
        self.assertTrue((peaks * scale <= loudest(3) * 1.01 + 2).all())

    def test_typos(self):
        typos = {
            'throttle 30': '30 is outside 0 to 1',
            'clutch -1': '-1 is outside 0 to 1',
            'throttle 0.3 over 2 seconds': 'expected a number, not `over`',
            'until rpm above 95 %': 'expected a number, not `%`',
            'until rpm over 95%': 'expected `above` or `below`, not `over`',
            'wait': 'a value is missing',
            'wait nan': 'nan is outside',
            'start now': 'unexpected `now`',
            'gear 9': "doesn't have this gear",
            'wiat 5': 'unknown command `wiat`'}
        with ThreadPoolExecutor(sim.JOBS) as pool:
            results = pool.map(lambda i, line: self.play(f'# comment; {line}', name=f'typo{i}'),
                               *zip(*enumerate(typos)))
            for (status, errors), (line, message) in zip(results, typos.items()):
                with self.subTest(line):
                    self.assertEqual(status, 1)
                    self.assertRegex(errors, f'^error: .*scn:2: .*{message}')

    def test_only_an_unintended_stop_is_a_stall(self):
        self.assertEqual(self.play('start; ignition off; wait 1.5'), (0, ''))
        self.assertIn('stalled', self.play('start; wait 0.5; gear 3; clutch 1; wait 0.5')[1])

    def test_unstable_engine(self):
        source, _ = sim.edit(MUSTANG.read_text(), 'moment_of_inertia=0.3 * units.kg * units.m * units.m')
        self.assertIn('simulation became unstable', self.play('start; wait 1', self.write('v6.mr', source))[1])

    def test_launch(self):
        self.assertEqual(self.play('start; gear 1; launch 40%; throttle 1 0.5; until rpm above 95%', LS), (0, ''))
        log = self.telemetry()
        slipping = (log['clutch'] > 0) & (log['clutch'] < 1)
        self.assertGreater(log['rpm'][slipping].min(), 0.39 * 6500)
        self.assertGreater((log['clutch'] == 1).sum(), 20)

    def test_incomplete_engine(self):
        for part, call in (('add_ignition_module', r'engine\.add_ignition_module\(.*\)'),
                           ('add_crankshaft', r'engine\.add_crankshaft\(.*\)'),
                           ('add_cylinder_bank', r'engine\n( +\.add_cylinder_bank\(.*\)\n)+'),
                           ('set_cylinder_head', r'\.set_cylinder_head\((.|\n)*?\)\n +\)')):
            with self.subTest(part):
                status, output = cli('info', self.write('v6.mr', re.sub(call, '', MUSTANG.read_text())))
                self.assertEqual(status, 1)
                self.assertIn(f'never calls `{part}`', output)


class Idle(Case):
    def record(self, name, source, idle=1380):
        """The Mustang idling, by default as fast as the real one it was compared with, with its script changed to this."""
        engine = self.write(f'{name}.mr', source)
        shutil.copy(MUSTANG.with_name('v6_exhaust.wav'), self.folder)
        scenario = self.write(f'{name}.scn', 'start\nwait 5\nrecord\nwait 6\n')
        audio, log = self.folder / f'{name}.wav', self.folder / f'{name}.csv'
        result = sim.simulate(engine, '--scenario', scenario, '--idle', idle, '--compress', 1,
                              '--wav', audio, '--csv', log)
        self.assertEqual((result.returncode, result.stderr), (0, ''))
        return audio, np.genfromtxt(log, delimiter=',', names=True)['rpm'].mean()

    def wobble(self, path, rpm):
        """How much the loudness of the bass swings once per engine cycle."""
        rate, audio = wavfile.read(path)
        power = sosfiltfilt(butter(4, (40, 100), 'band', fs=rate, output='sos'), audio.astype(float)) ** 2
        power = power[rate // 2:-rate // 2]
        cycle = np.exp(-2j * np.pi * rpm / 120 * np.arange(len(power)) / rate) * np.hanning(len(power))
        return 2 * abs((power * cycle).sum()) / np.hanning(len(power)).sum() / power.mean()

    def test_bass_is_steady_and_pulses_vary(self):
        source = MUSTANG.read_text()
        even, changes = re.subn('pulse_variation: 0.02', 'pulse_variation: 0.0', source)
        self.assertEqual(changes, 1)
        with ThreadPoolExecutor(sim.JOBS) as pool:
            (first, rpm), (second, _), (smooth, _), (faster, faster_rpm) = pool.map(
                self.record, ('first', 'second', 'even', 'faster'), (source, source, even, source),
                (1380, 1380, 1380, 2000))
        self.assertLess(self.wobble(first, rpm), 0.15)
        # 0.7 without `limit_port_flow`; at idle that swings between 0.07 and 0.31 with the slightest change
        self.assertLess(self.wobble(faster, faster_rpm), 0.45)
        self.assertEqual(first.read_bytes(), second.read_bytes())
        self.assertNotEqual(first.read_bytes(), smooth.read_bytes())


class Arguments(Case):
    def test_messages(self):
        for arguments, status, message in (
                (['dyno', MUSTANG, '--at', '3500,'], 2, 'invalid rpm_list value'),
                (['exec'], 2, 'give a command'),
                (['info', 'nosuch.mr'], 1, 'relative to the repository root')):
            self.assertEqual(cli(*arguments)[0], status)
            self.assertIn(message, cli(*arguments)[1])
