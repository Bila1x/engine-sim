# Scenarios

`./sim record ENGINE` renders every `.scn` file here; `./sim record ENGINE NAME...` picks
some, or takes paths to others. One command per line; `#` starts a comment. Ramps run in the
background: only `start`, `wait` and `until` let time pass.

| Command | Effect |
| --- | --- |
| `start` | Ignition on, crank until it fires |
| `wait S` | Run for S seconds |
| `until rpm\|mph above\|below V [TIMEOUT]` | Run until reached (default timeout 30 s) |
| `throttle V [S]` | Move the throttle to V (0-1) over S seconds |
| `clutch V [S]` | Move the clutch to V (0 = disengaged, 1 = locked) over S seconds |
| `gear N` | Select gear N; 0 is neutral |
| `hold RPM [S]` / `release` | Dyno holds the engine at RPM, ramping over S seconds |
| `ignition on\|off`, `starter on\|off` | Direct control |
| `record` | Drop everything recorded so far |

Write engine speeds as a percentage of redline (`until rpm above 95%`) so that a scenario
fits every car. After a shift, `wait 0.6` before `until rpm above`: the revs are still high
from the last gear, so the condition would already be true and the pull would be skipped.
