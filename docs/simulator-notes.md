# Simulator notes

What the code doesn't tell you, learned by getting it wrong.

## Exhaust sound

The audio is each cylinder's exhaust-runner pressure, delayed, summed per
`exhaust_system`, differentiated and convolved with that system's impulse response.

- **Differentiation is built in** (`hf_gain`), and it stands in for radiation from the
  tailpipe. An impulse response that includes radiation too comes out far too bright.
- **`noise: 1.0`** multiplies the undifferentiated part of the signal by random noise, so
  the tones you hear come almost entirely from the differentiated part. Lowering
  `hf_gain` lets more of that noise through, but it is only there while a pulse passes, so it
  chuffs with every firing, and it is too loud at idle. For the steady rush of a real exhaust,
  keep `hf_gain` at 0.01, raise the response around 1-2 kHz and smear it above 500 Hz, as
  `cars/s197-mustang/v6_exhaust.py` does.
- **Input is low-passed at 1.9 kHz**, so the response's shape above ~2 kHz hardly matters.
- **Level falls with 1 / length^2**, length being the system's plus the cylinder's
  `primary_length`. That doesn't happen inside a pipe: compensate with `audio_volume`.
- **Pulses travel at 343 m/s.** Hot exhaust is nearer 600, so scale real pipe lengths by
  about 0.57 wherever timing differences matter.
- **The gas in the ports needs help**, or cylinders end up at different pressures and the bass lurches
  once per engine cycle. In `exhaust_system`, `limit_port_flow`, `closed_port_end` and
  `shared_manifold_volume` at 1.0 fix that, and `pulse_variation` breaks up the hum they uncover. All
  are off by default, which keeps older engines as they were. With them on, set `sound_attenuation`
  again, also after copying the Mustang: it has to even out only the 1 / length^2, so
  ((`length` + `primary_length`) / `length`)^2 for each cylinder.
- **Delays assume `simulation_frequency: 10000`.** Any other rate shifts them.
- **Responses are cut** to 10,000 samples, and trailing samples below 100 are dropped.
- **The app's leveler pumps and clips.** Its peak decays with a 23 ms time constant, losing
  about a third in 10 ms, so the gain rises between exhaust pulses. The runner bypasses it,
  so the app sounds rougher than the recordings.
- **An impulse response's `volume`** sets the balance between exhaust systems that use
  different responses. Where they all share one, it only matters in the app: the runner
  normalises the level.
- **The cabin** (`P` in the app, `./sim record --listener cabin`) is one filter for every car,
  in `src/cabin.cpp`, applied to the sum of the exhausts. Its level per third-octave band
  follows Fig. 2 of
  [Hills et al. 2008](https://resource.isvr.soton.ac.uk/staff/pubs/PubPDFs/Pub10637.pdf),
  read off the chart: relative to 50-200 Hz, -6 dB at 315 Hz, -9 at 500, -20 at 1000. That is
  the average of 411 copies of one small three-door hatchback, from loudspeakers in front of
  it to a rear seat. A Mustang's cabin, heard from the driver's seat with the sound coming
  from the tailpipe, may well differ.
- **The cabin only carries exhaust sound:** no engine, intake, road or wind noise, nor what
  reaches the body through the exhaust's mounts. The filter keeps the lows as loud as outside,
  so the cabin isn't quieter, only duller.
- Measure engine orders in the crank-angle domain, as `./sim record` does for `dyno_pull`.
  A plain FFT smears them while the revs change.

## Matching a real car

From many attempts on the Mustang V6. What was tried is in one comment on
[PR 10](https://github.com/Bila1x/engine-sim/pull/10); keep that updated instead of adding logs here.

- **Keep the version in use now in every comparison.** Nine mock-ups were ranked against each other
  before anyone noticed that all were worse than the original.
- **Change one thing at a time**, through the simulator's own synthesizer. An imitation of it in
  Python sounded different.
- **Fitted filters hide wrong parts.** Correcting a part can then sound worse until the filter goes.
- **Match the car the user has**, not clips from the web: those had made the hiss far too loud.
- **Pure tones give the simulation away.** Above the firing note a real engine is irregular; an
  exhaust response can't add that.
- **A steady idle sharpens the tones** in the measurements. Letting the idle wander by 30 rpm, which
  the runner can't do, took the Mustang's peak near 315 Hz from 8 dB above its surroundings to 6.

## New sound sources

For a sound the simulator doesn't make yet, such as intake, gears or a supercharger:

1. **Get a target.** Ask the user for a recording (`cars/s197-mustang/recording-plan.md`), or
   failing that, what they hear: pitch, smooth or rough, and how it follows revs and throttle.
2. **Mock it up offline.** One Python script, run with `./sim exec python3`, that mixes the new
   sound into recordings from `./sim record`. The `.csv` beside each has the rpm, manifold
   pressure and throttle to drive it. Write a few strengths of it plus the recording without it,
   all with one shared gain, and ask the user to listen.
3. **Write the C++** once the user accepts a mock-up.

A mock-up takes minutes. The intake went straight to C++, took over half an hour, and turned out
not to be the sound the user meant.

## Gear whine (automotive NVH literature)

General passenger-car figures used to bound gear-whine models where car-specific measurements
aren't published (sources: J.D. Smith, D.R. Houser, M. Åkerblom KTH TRITA-MMK 2001:11 / 2002:8,
J. Tůma *Int. J. Acoust. Vib.* 2009, T.C. Lim et al. on hypoid axles, S. Becker & S. Yu SAE
1999-01-1720, DIN 45681 / ECMA-74, and SAE dash/floorpan STL studies):

- **Dominant band and muffling:** Audible cabin gear whine sits mainly in 500–3,000 Hz
  (structure-borne through mounts/floorpan below ~500–1,000 Hz, airborne above). Trimmed
  floorpans and firewalls attenuate ~6–10 dB/octave above 1 kHz (roughly 18–32 dB at 500 Hz,
  25–42 dB at 1 kHz, 32–50 dB at 2 kHz, 40–60 dB at 4 kHz), which makes real drivetrain whine
  sound noticeably muffled compared with near-field housing sound.
- **Housing damping:** Assembled cast-aluminum manual gearbox cases (with oil, bearings and
  bolted flanges) typically have modal damping zeta ~ 1–2% (Q ~ 25–50);
  cast-iron differential housings zeta ~ 1–3.5% (Q ~ 14–50).
- **Load sensitivity:** There is no universal torque power law—tooth tip/root relief creates a
  quiet design-load sweet spot around 30–60% torque—but production helical and hypoid sets
  typically rise **+6 to +15 dB** (commonly ~10 dB) from light cruise to full torque and drop
  out under true zero-torque float.
- **Harmonics, coast flank, and sidebands:** Healthy helical 2nd harmonics sit 5–15 dB below the
  fundamental (3rd: 10–25 dB below). Hypoid axles sit 6–12 dB down on drive and often tighten to
  3–6 dB down on overrun/coast, with overall drive-vs-coast differences of 3–10 dB. Healthy
  shaft-order sidebands sit 20–30+ dB below GMF, rising to 10–15 dB below on worn or misaligned
  gears.
- **Perceived loudness:** In its critical band, a Tone-to-Noise Ratio of ~3–6 dB is barely
  audible, ~6–12 dB is a mild noticeable whine, and >12–15 dB is intrusive. Exterior tailpipe-tip
  recordings have almost no published gear-whine SPL because exhaust masks stock helical gears.
- **Levels in the model**, per listener, set in `Synthesizer::renderSample`. The whine is 6 dB louder
  in the cabin than outside. On the 2007 Mustang at a steady speed, whine against exhaust in dB(A), and
  the Tone-to-Noise Ratio of its strongest tone:

  | gear, rpm | outside | cabin | ratio outside | ratio in the cabin |
  | --- | --- | --- | --- | --- |
  | 2nd, 2700 | -35 | -21 | masked | 6 |
  | 3rd, 2700 | -26 | -10 | 1 | 9 |
  | 4th, 2700 | -27 | -12 | masked | 7 (axle) |
  | 5th, 2000 | -25 | -11 | masked | 10 (axle) |

  Measure every gear again after a change to the torque, the tooth weights or the exhaust.
- **The firings' torque ripple must not drive noise.** The solver passes each one on through the
  clutch, so at low revs in gear its torque changes sign many times a second. Backlash noise that
  followed it was a constant hiss, up to 11 dB above the rest of the whine. The simulator now feeds the
  torque's mean over an engine cycle (`include/cycle_average.h`), and the teeth knock once when the
  load has really moved to their other side.
- **Offline torque-from-acceleration caveat:** In `cruise.scn`, `hold 45% 1` uses the dyno on the
  crankshaft to accelerate the car into steady cruise at low throttle (~2.8 m/s², ~400 Nm input
  torque on the Mustang V6 while the exhaust is quiet at 20% throttle). Estimating gear torque
  from vehicle acceleration alone therefore produces a brief 1-second whine surge around 12–13 s.

## What the fault checks can miss

`./sim record` and `./sim check` look for the faults below. They can't tell whether an
engine sounds right.

- **Silence:** 0.5 s or more at zero while the engine should be running.
- **Clicks:** isolated spikes and jumps, found by their energy above 14 kHz. That catches a
  one-sample spike of 2,000 (6% of full scale) anywhere, but only about 5 in 6 cuts, because
  a cut where the waveform happens to line up leaves no jump. More than about 25 clicks per
  second count as part of the sound; look for those in `spectrograms.png`.
- **Stalls, timeouts:** reported by the runner while it renders, so `./sim check` doesn't
  repeat them. Its recordings can't clip: it renders in float and sets the peak at the end.
- **Skipped gears:** any gear that got less than 0.3 s with the clutch locked and the
  throttle open.

## Driving

- The core has no idle control and stalls when the throttle snaps shut. The runner adds an
  idle-air valve that keeps the revs near 12% of redline or above (`--idle` changes that);
  the app has none.
- `throttle` is the pedal: plate angle follows `1 - pedal^throttle_gamma`. In neutral,
  0.3 is enough to reach 5500 rpm.

## Desktop app

- `SimulationThread` simulates, feeds the sound and publishes a snapshot 60 times a second, by the
  clock; the main thread handles the window, input and drawing. A slow frame costs neither time nor
  sound. A tick simulates at most 1/30 s: a computer that can't keep up slows time down and leaves
  gaps in the sound, so `RT/DT` still has to stay under 100.
- **The UI never touches the simulator.** It draws `getSnapshot()`, a copy taken once per frame
  (`include/simulation_snapshot.h`), and input writes to `m_controls`
  (`include/simulation_controls.h`), applied at the next tick. Something new to show or to set
  needs a field there. Don't use a pointer into a snapshot after its frame: the oscilloscopes set
  theirs again in every `render()`.
- To replace the simulator or its engine, stop the thread first, as `reloadScript()` does.
- `SimulationThreadTests.KeepsUp...` needs physics to run in about real time. It fails on a computer
  that is too slow or busy (`RT/DT` near 120 or more), and under ThreadSanitizer: look for its
  warnings instead. The container of `./sim` has no runtime for it; GCC's `libtsan` works.
- The Mustang measured 83 to 96 on a Core Ultra laptop held at 1.7 GHz by power saving, at
  25 to 33 fps, before it used the `exhaust_system` settings from `limit_port_flow` on. Those take
  5 to 7% longer, so it may pass 100 there now. Compiler flags made no difference.
- To check it without a screen or speakers: run it in a container under Xvfb, or headless
  Weston with Xwayland for the GPU, press keys with `xdotool`, and set
  `SDL_AUDIODRIVER=disk` with `SDL_DISKAUDIOFILE` (SDL 3: `SDL_AUDIO_DISK_OUTPUT_FILE`) to
  capture the sound. The first key sent to a new Xwayland window is lost.
- delta-studio's tests of its SDL code are built with `-DENABLE_SDL_TESTS=ON`.

## `.mr` scripts

- A `//` comment swallows a comma after it. Write `value, // comment`.
- The runner and the app's car list call the script's `public node main`. Some bundled engines (`audi/`, `bmw/`,
  `chevrolet/`, `kohler/`) define only the engine and need one added.
- `P0010: Unexpected token` often points at the line after the mistake.
- Relative `filename`s resolve from the script's folder; `import` also searches `es/`.
- A parameter missing from the script takes its default from `es/objects/objects.mr`.
  Write it in the script before using `./sim tune` on it.

## C++

- GCC and Clang build it, and `./sim` uses Clang. MSVC is untested since the Linux port was merged.
- `tools/headless/compat/` stands in for delta-studio, the 800 MB graphics engine that
  `src/synthesizer.cpp` includes. If a core file starts needing more of it, extend the
  stand-in.
- Core sources are read from the root `CMakeLists.txt`, so a file added there is built here.
- Gas-flow physics takes most of the run time. Link-time optimisation and AVX2 made no
  difference; running more processes in parallel does.
- `tools/headless/known-test-failures.txt` lists unit tests that were already broken.
