# S197 Mustang (2005-2014)

## `v6.mr`: 2007 V6, 4.0L Cologne SOHC, T-5 manual

| | Value | Source |
| --- | --- | --- |
| Bore x stroke | 100.33 x 84.33 mm | [F150Hub](https://www.f150hub.com/specs/ford-4.0.html) |
| Compression | 9.7:1 | [Steeda](https://www.steeda.com/s197-mustang-engines); F150Hub says 9.0:1 (see below) |
| Deck height | 8.858 in | F150Hub |
| Rod length, piston height | 5.748 in, 1.440 in | [Explorer Forum](https://www.explorerforum.com/forums/threads/4-0-sohc-performance-motor-build.247561/); consistent with deck and stroke |
| Firing order | 1-4-2-5-3-6 | F150Hub |
| Torque, power | 240 lb-ft @ 3500, 210 hp @ 5300 | [Mustang Specs](http://www.mustangspecs.com/2007-mustang-engine-244-v6/) |
| Redline | 6100 rpm (modelled as 6000, cut at 6250) | Steeda |
| Gears, axle | 3.75 2.19 1.41 1.00 0.72, 3.31 | [The Mustang Source](https://themustangsource.com/forums/f670/gear-ratio-472181) |
| Exhaust | Y-pipe, one muffler, one tailpipe, 2.25 in | [American Muscle](https://www.americanmuscle.com/understanding-mustang-exhaust-systems.html); others say 2.5 in |

**Compression is disputed.** F150Hub gives 9.0:1 on a page that lists the Mustang along with
Ford's trucks; that the figure is for the trucks only is an inference. Steeda's 9.7:1 stands
beside a wrong bore and stroke (3.76 x 3.41 in), so it isn't beyond doubt either.

**Estimated or fitted:** cam, head flow (its peak stays below the 220/168 cfm claimed for
[modified heads](https://www.explorerforum.com/forums/threads/4-0l-sohc-v6-performance-heads.415338/)),
combustion efficiency, rotating masses, intake volumes, ignition timing, idle speed, vehicle
weight and drag, and every length and volume in `v6_exhaust.py`.

**Measured:** 242 lb-ft @ 3500 rpm, 209 hp @ 5300 rpm, 0-60 mph in 6.8 s, idle at about 700 rpm.

**Compared with real cars:** two phone clips of parked 2005 V6s, both titled "stock exhaust" and
filmed from behind, revving up to about 4000 rpm:
[clip 1](https://www.youtube.com/watch?v=Oqm9AoAsF_A) and
[clip 2](https://www.youtube.com/watch?v=BIQliX_zVco). Fitted to them:

- In the simulation (`v6.mr`): the Y-pipe leg lengths, idle speed, combustion randomness and
  rotating inertia. With the throttle shut the revs fall by 1500 rpm per second; the real cars
  fell by 1300 to 1700, and the model by 3000 before its inertia was doubled. Real cars may owe
  part of that to their throttle control, so the inertia may be too high.
- As filters on top of the exhaust model (`v6_exhaust.py`): `fitted`, an equalizer curve, and
  `smear`, which turns noise that chuffs with every firing into a steady rush. Neither stands for
  a part of the car. The treble was fitted to clip 1 and then cut the error above 1 kHz on
  clip 2 from 13-20 dB to 2-7 dB. A bass curve with more points hardly did better on either clip.

While revving up, octaves are within 8 dB of either clip.

**Open:** while revving up, 63 Hz is 8 dB too strong and order 1.5 is 14 dB below order 3 against
23 in clip 1, but both match clip 2. When coasting down, order 1.5 and 63 Hz are 10 dB or more too
weak against both. Nothing was compared above 4000 rpm, under load, in the desktop app or from the
cabin. About the cabin,
[Consumer Guide](https://consumerguide.com/used/2005-14-ford-mustang/) says that the V6
"growls and booms unpleasantly as revs rise". To make it rougher and boomier, widen the
difference between the two `exhaust_system` lengths; to make it brighter, raise the upper points
of `fitted`.
