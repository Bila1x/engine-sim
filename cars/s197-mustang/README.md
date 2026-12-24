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
weight and drag, and every length and volume in `v6_exhaust.py`, including the cabin's.

**Measured:** 242 lb-ft @ 3500 rpm, 209 hp @ 5300 rpm, 0-60 mph in 6.5 s. The 3rd engine
order (the firing frequency) dominates at low revs; orders 1.5 and 4.5 rise to match it above
4000 rpm because the Y-pipe legs differ in length. That imbalance is what makes a V6 raspy.

**Listening positions** (`./sim record cars/s197-mustang/v6.mr --listener NAME`), by the level
of their impulse responses relative to 80-160 Hz:

| | 20-40 Hz | 160-315 Hz | 315-630 Hz | 630-1250 Hz |
| --- | --- | --- | --- | --- |
| `outside` (default) | +3 dB | -7 dB | -6 dB | -11 dB |
| `tailpipe`: 0.15 m away, no outdoor scatter | +1 dB | -4 dB | -8 dB | -9 dB |
| `cabin`: driver's ear, windows shut | +4 dB | -8 dB | -21 dB | -35 dB |

`outside` and `tailpipe` differ mostly in the ground bounce, so expect a subtle difference.
In the cabin, order 1.5 overtakes the 3rd from 3750 rpm up.

**Open:** nobody has compared it with the real car by ear yet, and no freely licensed
recording of one turned up. To make it raspier, widen the difference between the two
`exhaust_system` lengths; to make it brighter, raise the `leak` share in `v6_exhaust.py`.
