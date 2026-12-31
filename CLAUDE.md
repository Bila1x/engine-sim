# engine-sim, headless fork

Models real cars and records how they sound, without the upstream GUI.
`./sim` is the entry point for everything but the desktop app: it fetches submodules, builds its container
and recompiles when sources change. See `./sim --help` and `./sim COMMAND --help`.
Allow 10 minutes for the very first run; after that `dyno` takes ~15 s and a full
`record` ~30 s, from one listener or both.

- `cars/<model>/`: one folder per car model, holding engine scripts, their exhaust
  responses, and a README with specs, sources and what is estimated.
- `tools/headless/`: the runner (`main.cpp`), the CLI (`sim.py`), its tests and the stock
  scenarios.
- Everything else is upstream: the simulation core (`src/`, `include/`, `scripting/`,
  `es/`), the desktop app and its bundled engines (`assets/engines/`). The app runs on
  Linux through a port to SDL2 and OpenGL; "Building on Linux" in `README.md` has the steps.

## Read first

- Adding a car, or changing an engine's power, idle or exhaust: `cars/README.md`
- Audio that measures wrong, a `.mr` compile error, the desktop app, or any C++ change:
  `docs/simulator-notes.md`
- Adding a kind of sound: "New sound sources" in `docs/simulator-notes.md`, before any C++
- Comparing with a real car: the end of `cars/README.md`
- Writing a scenario: `tools/headless/scenarios/README.md`

## Rules

- You can't hear the result. Judge it by the measurements `./sim record` prints and by
  opening its `spectrograms.png`, then ask the user to listen. Report "measured", and
  leave "sounds right" to them.
- For any change to the sound, give the user both samples and a command each to try the old and
  the new version in the app: the end of `cars/README.md` has how.
- Work is done when `./sim test` shows no new failures and, for every car touched,
  `./sim record --listener both` reports no problems with the stock scenarios and with those
  in the car's own `scenarios/` folder, if it has one.
- Before running any benchmark, stop and ask the user to get ready, so they can close other
  applications. Wait for their go-ahead every time.
- Checks run locally, not on GitHub. Before opening a PR, run the ones above on the final commit
  and list them with their results under "Checks run locally" in its description.
- Keep core changes valid for MSVC too. The Windows app can't be built here, so tell the
  user when a core change is untested there.
- `delta-studio`, `piranha` and `simple-2d-constraint-solver` point at forks under `Bila1x`,
  on the branch `engine-sim-linux`: the Linux port by bobsayshilol, plus fixes. Change them
  there, push, then commit the new submodule revision here. Other submodules stay unmodified.
- `gh` targets the upstream repository by default. Pass `-R Bila1x/engine-sim`.
- Recordings go in `workspace/` (ignored by git); they can be re-rendered exactly.
