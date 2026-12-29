# Cars

One folder per car model. Variants of the same car (V6, GT, model years) are separate
engine scripts in one folder:

```
cars/s197-mustang/
  README.md         specs with sources, estimates, measured results, open questions
  recording-plan.md optional: what to record and measure on a real one
  v6.mr             engine, vehicle and transmission, ending in `public node main`
  v6_exhaust.py     generates the exhaust impulse response
  v6_exhaust.wav    its output, 16-bit mono 44.1 kHz
  scenarios/        optional: `.scn` files that suit only this car
```

To open a car in the desktop app, press `L` and pick it. After editing its script, press Enter to
reload it. To start the app with it, import it from `assets/main.mr` instead of the engine there:
`import "../cars/s197-mustang/v6.mr"`.

## Adding a car

1. **Research.** Find bore, stroke, compression, rod length, piston compression height,
   deck height, bank angle, crankpin layout, firing order and cylinder numbering, rated
   torque and power with their rpm, redline, gear ratios, axle ratio, tyre size, weight,
   and exhaust layout. Done when each has a source link or is marked as an estimate in the
   car's README. Cam and port-flow figures are rarely published; they get fitted in step 3.
   Several enthusiast sites refuse automated fetches, but search results still quote them.

2. **Write the script.** Copy the nearest engine: `s197-mustang/v6.mr`, or a bundled one
   for other layouts (`assets/engines/atg-video-2/` has I6, 60 and 90 degree V6s, V8, V10
   and V12). `chamber_volume` = swept volume / (compression - 1) - deck clearance volume.
   Done when `./sim info` prints the real displacement, compression and redline.

3. **Fit the curve** with `./sim tune` at the rated torque and power speeds. Done when both
   are within 3% of the rating. Effect of each lever on the Mustang V6:

   | Change | at 3500 rpm | at 5300 rpm |
   | --- | --- | --- |
   | `max_burning_efficiency` 0.80 to 0.95 | +24% | +29% |
   | `timing+8` | +15% | +17% |
   | `flow*1.1` | +2% | +12% |
   | `runner_flow_rate` 190 to 300 | +5% | +17% |
   | `friction_torque` -8 lb-ft | +3% | +4% |
   | `intake_flow_rate` +50% | +2% | +5% |
   | Exhaust flow rates +50% | +1% | +2% |
   | Cam duration +13 deg | -2% | +1% |

   So set the overall level with efficiency and the top end with head and runner flow.
   Leave `turbulence_to_flame_speed_ratio` at its default: raising it by about 40% added
   nearly 60% torque.

4. **Set the idle** with `idle_throttle_plate_position`. On the Mustang, 0.995 idles at
   740 rpm, 0.993 at 1050 and 0.990 at 1466. Once the engine runs, the runner also opens an
   idle-air valve as the revs fall to 12% of redline, so closing the plate further doesn't
   lower the idle below about that; it only ends in `engine did not start` (at 0.998 here).
   `--idle RPM` on `./sim record` moves that floor. It isn't stored with the car, so if a car
   needs it, put the full command in the car's README.

5. **Model the exhaust.** Copy `v6_exhaust.py` and change the dimensions to match the car.
   Cylinders that merge into one pipe share a response; separate tailpipes get their own.
   Read "Exhaust sound" in `docs/simulator-notes.md` before changing lengths or volumes.

6. **Record** with `./sim record`, and check that 0-60 mph is near the real figure. The
   simulator has no driveline loss, so multiply the vehicle's mass by about 1.17. If the car
   has its own `scenarios/`, record those too, by path:
   `./sim record cars/<model>/<engine>.mr cars/<model>/scenarios/<name>.scn`.
   `--listener cabin` records from the driver's seat instead, to a folder of its own, and
   `--listener both` does the two at once. It works for any car without preparation.

## Comparing with a real car

`./sim compare REAL.wav@START-END SIMULATED.wav@START-END --match-level` prints how they differ
per octave and, where the rpm is known, per engine order, then how bright each sounds and which
peaks could be heard as a hum. Compare the same rpm and throttle.

`python3 tools/headless/listen.py OUT.mp4 "LABEL=FILE.wav@START-END" ...` puts clips in one labelled
video at matched loudness, for the user to judge. Always include the version in use now. Cover
idle, revs, and a full-throttle pull with the throttle closing after it: faults have hidden in each.

**Give the user commands to try it in the app too**, one for the old version and one for the new,
ready to paste:

```
sh tools/headless/app.sh workspace/old/v6.mr
sh tools/headless/app.sh cars/s197-mustang/v6.mr
```

Save the old script and its exhaust `.wav` in `workspace/` before changing them. For a C++ change, build
the old or new code into a folder of its own and pass that app as the second argument; never rebuild
`build/app` while the user is running it. Check that both commands start, list the keys to use, and
say how the app differs from the recordings: it levels loudness faster and has no idle control.

These are a starting point. Write whatever other analysis a question needs, in `workspace/`. When the
user hears something the numbers don't show, the numbers are missing something.

Clips from the web leave the microphone, its automatic gain and the rpm unknown. If the user can
record the car, `s197-mustang/recording-plan.md` lists the runs, measurements and microphones;
most of it applies to any car.
