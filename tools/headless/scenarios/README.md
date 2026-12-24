# Scenarios

`./sim record ENGINE` renders every `.scn` file here; `./sim record ENGINE NAME...` picks
some, or takes paths to others. These stock scenarios suit any car with three forward gears
or more. One that suits a single car goes in `cars/<model>/scenarios/` and is passed by path.

One command per line; `#` starts a comment. Ramps, `launch` and `hold` run in the background:
only `start`, `wait` and `until` let time pass.

| Command | Effect |
| --- | --- |
| `start` | Ignition on, crank until it runs by itself |
| `wait S` | Run for S seconds |
| `until rpm\|mph above\|below V [TIMEOUT]` | Run until reached (default timeout 30 s) |
| `throttle V [S]` | Move the throttle to V (0-1) over S seconds |
| `clutch V [S]` | Move the clutch to V (0 = disengaged, 1 = locked) over S seconds |
| `launch RPM` | Pull away: slip the clutch so that the revs stay just above RPM until the car catches up, then lock it. `clutch` cancels it |
| `gear N` | Select gear N; 0 is neutral |
| `hold RPM [S]` / `release` | Dyno holds the engine at RPM, ramping over S seconds |
| `ignition on\|off`, `starter on\|off` | Direct control; stopping the engine with `ignition off` isn't reported as a fault |
| `record` | Drop everything recorded so far |

Write engine speeds as a percentage of redline (`until rpm above 95%`) so that a scenario
fits every car. Two things depend on the car's power, and these commands take care of them:

- **Pulling away:** `gear 1`, `launch 40%`, then open the throttle. A fixed `clutch` ramp
  stalls a weak car and is still slipping at redline in a strong one.
- **Shifting up:** engage the clutch first, and open the throttle about 0.2 s later, once it
  has pulled the revs down to the new gear. Otherwise `until rpm above` may be true
  already, and the pull is skipped. `acceleration.scn` shows the sequence.
