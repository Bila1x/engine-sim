# Simulator notes

What the code doesn't tell you, learned by getting it wrong.

## Exhaust sound

The audio is each cylinder's exhaust-runner pressure, delayed, summed per
`exhaust_system`, differentiated and convolved with that system's impulse response.

- **Differentiation is built in** (`hf_gain`), and it stands in for radiation from the
  tailpipe. An impulse response that includes radiation too comes out far too bright.
- **`noise: 1.0`** multiplies the undifferentiated part of the signal by random noise, so
  the tones you hear come almost entirely from the differentiated part.
- **Input is low-passed at 1.9 kHz**, so the response's shape above ~2 kHz hardly matters.
- **Level falls with 1 / length^2**, length being the system's plus the cylinder's
  `primary_length`. That doesn't happen inside a pipe: compensate with `audio_volume`.
- **Pulses travel at 343 m/s.** Hot exhaust is nearer 600, so scale real pipe lengths by
  about 0.57 wherever timing differences matter.
- **Delays assume `simulation_frequency: 10000`.** Any other rate shifts them.
- **Responses are cut** to 10,000 samples, and trailing samples below 100 are dropped.
- **The app's leveler pumps and clips.** It recovers in ~10 ms, between exhaust pulses. The
  runner bypasses it, so the app sounds rougher than the recordings, and an impulse
  response's `volume` affects the app only.
- Measure engine orders in the crank-angle domain, as `./sim record` does for `dyno_pull`.
  A plain FFT smears them while the revs change.

## Driving

- The core has no idle control and stalls when the throttle snaps shut. The runner adds an
  idle-air valve; the app has none.
- `throttle` is the pedal: plate angle follows `1 - pedal^throttle_gamma`. In neutral,
  0.3 is enough to reach 5500 rpm.

## `.mr` scripts

- A `//` comment swallows a comma after it. Write `value, // comment`.
- The runner calls the script's `public node main`. Some bundled engines (`audi/`, `bmw/`,
  `chevrolet/`, `kohler/`) define only the engine and need one added.
- `P0010: Unexpected token` often points at the line after the mistake.
- Relative `filename`s resolve from the script's folder; `import` also searches `es/`.
- A parameter missing from the script takes its default from `es/objects/objects.mr`.
  Write it in the script before using `./sim tune` on it.

## C++

- Only Clang builds it on Linux: GCC rejects piranha's MSVC-style template
  specialisations. The other MSVC differences (missing includes, constants defined in
  headers) are handled in `tools/headless/CMakeLists.txt`.
- `tools/headless/compat/` stands in for delta-studio, the 800 MB DirectX engine that
  `src/synthesizer.cpp` includes. If a core file starts needing more of it, extend the
  stand-in.
- Core sources are read from the root `CMakeLists.txt`, so a file added there is built here.
- Gas-flow physics takes most of the run time. Link-time optimisation and AVX2 made no
  difference; running more processes in parallel does.
- `tools/headless/known-test-failures.txt` lists unit tests that were already broken.
