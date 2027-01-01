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
| Axle teeth (Ford 7.5") | 43 ring / 13 pinion (3.308) | Yukon Gear (`YG F7.5-331`), Motive Gear catalogs |
| T-5 teeth (head; 1st–3rd, 5th) | 26/43; 15/34, 28/37, 34/29, 53/23 | Inferred from GM WC T-5 `1352-247` (`1352-085-047` input, `1352-077-071` cluster); see below |
| Exhaust | Y-pipe, one muffler, one tailpipe, 2.25 in | [American Muscle](https://www.americanmuscle.com/understanding-mustang-exhaust-systems.html); others say 2.5 in |

**Compression is disputed.** F150Hub gives 9.0:1 on a page that lists the Mustang along with
Ford's trucks; that the figure is for the trucks only is an inference. Steeda's 9.7:1 stands
beside a wrong bore and stroke (3.76 x 3.41 in), so it isn't beyond doubt either.

**T-5 tooth counts are inferred, and S197 drivetrain NVH isn't published.** For 2005–2010 V6s,
Ford replaced legacy `1352-xxx` Tremec tags with Ford engineering tags (`6R33`/`8R33-7003-xx`)
and no public BOM confirms the internal tooth counts. The counts above are documented for the
GM F-body WC T-5 (`1352-245`/`1352-247`), which shares the 77 mm T-5 center distance and exact
forward ratios (`3.749, 2.185, 1.411, 1.000, 0.718`; 4th is direct drive). No public acoustic
measurements (dB levels, housing FRFs, or modal frequencies) exist for the S197 T-5 or Ford 7.5"
axle; the closest Ford documentation is **TSB 09-20-4** (superseding `08-21-6`, `05-7-3`), which
treats 2005–2010 rear-axle whine with bolt-on housing dampers (`5R3Z-3C246-A`). TSB and diagnostic
notes report axle whine mostly at 45–80 mph, peaking near 55–60 mph (~530 Hz ring GMF on 3.31)
and 72–78 mph (~660 Hz), with no published dB figures.

**Estimated or fitted:** cam, head flow (its peak stays below the 220/168 cfm claimed for
[modified heads](https://www.explorerforum.com/forums/threads/4-0l-sohc-v6-performance-heads.415338/)),
combustion efficiency, rotating masses, intake volumes, ignition timing, idle speed, vehicle
weight and drag, and every length and volume in `v6_exhaust.py`.

**Measured:** 241 lb-ft @ 3500 rpm, 208 hp @ 5300 rpm, 0-60 mph in 6.8 s, idle at about 700 rpm.

**Compared with real cars:** first fitted to two phone clips of parked 2005 V6s, both titled "stock
exhaust": [clip 1](https://www.youtube.com/watch?v=Oqm9AoAsF_A) and
[clip 2](https://www.youtube.com/watch?v=BIQliX_zVco). Then adjusted by ear against a 2007 V6 with the
stock exhaust, recorded 1-2 ft from the tip at idle and up to about 2700 rpm. That car hisses much
less than the clips.

- In the simulation (`v6.mr`): the Y-pipe leg lengths, idle speed, combustion randomness, `jitter`
  and rotating inertia. With the throttle shut the revs fall by 1500 rpm per second; the cars in the
  clips fell by 1300 to 1700. Real cars may owe part of that to their throttle control, so the
  inertia may be too high.
- In the simulation too: the `exhaust_system` settings from `limit_port_flow` on, which took the
  bass's wobble once per engine cycle from 60% to 6-7%, against 7-9% in the 2007 car. All at the idle that
  car was recorded at, about 1250 rpm: `./sim record cars/s197-mustang/v6.mr idle --idle 1380`. The 2% by
  which the pulses vary is an estimate, picked by measurement and then by ear.
- As filters on top of the exhaust model (`v6_exhaust.py`): `fitted`, an equalizer curve, and
  `smear`, which turns noise that chuffs with every firing into a steady rush. Neither stands for
  a part of the car.

**Open**, against the 2007 car: the bass rises about 14 dB at the first rev against 4 (the phone's automatic
gain may hide some), and tones near 187 and 315 Hz stand out at idle. Nothing was compared under load.

**Known sizes not used yet**, because each made the sound worse on its own: the pipe after the Y is
2.5 in, not 2.25 ([owner](https://www.s197forum.com/threads/v6-x-or-h-pipe-for-dual-exhaust.71318/)), and
the replacement muffler (Walker 53630) holds about 8 L, not 21.
