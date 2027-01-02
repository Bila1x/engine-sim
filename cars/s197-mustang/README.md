# S197 Mustang (2005-2014)

## `v6.mr`: 2007 V6 coupe, 4.0L Cologne SOHC, T-5 manual

| | Value | Source |
| --- | --- | --- |
| Bore x stroke | 100.33 x 84.33 mm | [F150Hub](https://www.f150hub.com/specs/ford-4.0.html) |
| Compression | 9.7:1 | [Steeda](https://www.steeda.com/s197-mustang-engines); F150Hub says 9.0:1 (see below) |
| Deck height | 8.858 in | F150Hub |
| Rod length, piston height | 5.748 in, 1.440 in | [Explorer Forum](https://www.explorerforum.com/forums/threads/4-0-sohc-performance-motor-build.247561/); consistent with deck and stroke |
| Firing order | 1-4-2-5-3-6 | F150Hub |
| Torque, power | 240 lb-ft @ 3500, 210 hp @ 5300 | [Mustang Specs](http://www.mustangspecs.com/2007-mustang-engine-244-v6/) |
| Redline | 6100 rpm (modelled as 6000, cut at 6250) | Steeda |
| Gears, axle | 3.75 2.19 1.41 1.00 0.72, 3.31 | [Ford's 2007 data sheet](https://web.archive.org/web/20100526183108/http://www.themustangnews.com:80/content/2010/01/2007-ford-mustang-data-specifications/), reposted |
| Weight | 3500 lb with a 150 lb driver | [NHTSA](https://nrd-static.nhtsa.dot.gov/reports/vehdb/v00000/v06100/v06167R003.pdf) weighed a 2008 manual coupe at 1516 kg, 3342 lb; the data sheet says 3352 |
| Road load | Cd 0.37, 2.3 m2, rolling resistance 0.0089 | Fitted to [EPA's 2007 test car](https://www.epa.gov/sites/default/files/2016-07/07tstcar.csv); see below |
| T-5 teeth (head; 1st-3rd, 5th) | 26/43; 15/34, 28/37, 34/29, 53/23 | Partly inferred; see below |
| Axle teeth (Ford 7.5") | 13 pinion / 43 ring | Inferred; see below |
| Exhaust | Y-pipe, one muffler, one tailpipe, 2.25 in | [American Muscle](https://www.americanmuscle.com/understanding-mustang-exhaust-systems.html); others say 2.5 in |

**Compression is disputed.** F150Hub gives 9.0:1 on a page that lists the Mustang along with
Ford's trucks; that the figure is for the trucks only is an inference. Steeda's 9.7:1 stands
beside a wrong bore and stroke (3.76 x 3.41 in), so it isn't beyond doubt either.

**Drivetrain.** No list of this car's own gear teeth was found, for the gearbox or the axle.

| | Finding | Status |
| --- | --- | --- |
| Road load | EPA's row for the 4.0L manual: 26.09 + 0.2386 v + 0.02049 v^2 lbf, v in mph. The model is within 2% from 30 to 75 mph. Its three numbers only fit as a set; none is the car's own | Sourced, fitted |
| 5th gear | The data sheet's 0.72 is used. The same EPA row gives 29.0 rpm per mph, which needs 0.68, the GT's ratio; its automatics' 30.0-30.2 do fit their 0.71. Probably an error at EPA | Unresolved |
| Teeth: 26 head, cluster 43-34-28-15, 34 in 1st | [Dave Barton's T-5 list](https://www.davebarton.com/pdf/T5_Gearbox_US_AU_PartNumbers.pdf), for GM's `1352-247`, which has the same ratios | Sourced for that gearbox, inferred here |
| Teeth: 37 in 2nd | The same list, for `1352-210`, also with these ratios | Same |
| Teeth: 23 in 5th | [Ford part 4R3Z-7M005-CA](https://www.fordpartsgiant.com/parts-list/2007-ford-mustang/transmission/output_shaft_gear_sets_bearings.html), listed for the 2007 Mustang's T-5 | Sourced |
| Teeth: 29 in 3rd, 53 on the cluster for 5th | Arithmetic: the whole numbers that give 1.41 and 0.72 | Inferred |
| Teeth: 43/13 axle | Arithmetic from 3.31. [Ford part 5R3Z-4209-F](https://www.fordpartsgiant.com/parts/ford-gear-set_5r3z-4209-f.html) is the 7.5" set for the 4.0L, without teeth; [Motive Gear](https://images.carid.com/motive-gear/products/pdf/ring-pinion-application-guide.pdf) lists 43-13 for the 8.8" only | Inferred |
| Reverse, not modelled | 3.53 for [8R33-7003-BB](https://www.britishv8.org/smf20/index.php/topic,64921.0.html) and GM's gearboxes above; [CJ Pony Parts](https://www.cjponyparts.com/resources/ford-mustang-t5-transmission) says 3.31, and [Ford's 2005 data sheet](https://web.archive.org/web/20100526182040/http://www.themustangnews.com:80/content/2009/09/2005-ford-mustang-specifications/), reposted, says 3.15 beside these forward ratios | Unresolved |
| Gearbox number | Starts with `6R33-7003` ([a breaker](https://zapchasti.lviv.ua/ua/auto/transmissiya-auto/ford/mustang/)) or `8R33-7003` ([a 2009 one](https://www.ebay.com/p/14065625449)). The 2007 suffix and Tremec's own number are unknown | Sourced, second-hand |
| Axle oil | 75W-140 synthetic, 3.25 pints ([owner's guide](https://www.manualsdir.com/manuals/602323/ford-2007-mustang.html?page=244)) | Sourced |
| Axle whine | [TSB 09-20-4](https://latemodel.cachefly.net/downloads/tsb05-14/tsb09-20-04.pdf) (28 September 2009, 2005-2010 cars, replaces 8-21-6) adds dampers, kit 5R3Z-3C246-A. Cars built after 15 November 2004 have the holes for them, not necessarily the dampers. 8-21-6 itself replaced [05-7-3](https://www.carcomplaints.com/Ford/Mustang/2005/tsbs/tsb-0573.shtml), for cars built up to that date, and 05-20-2, a repair kit for whine "during acceleration, deceleration and/or cruise" | Sourced; the last sentence from [quotes](https://stangnet.com/images/stories/docs/s197_TSBs/08-21-06.pdf) of [the bulletins](https://mustangforums.com/forum/2005-2014-mustangs/441432-gear-whine.html) in a search engine |

Not published anywhere found: at what speed or pitch the axle whines (the bulletins name none), how loud
this gearbox or axle is, their resonances, and the shape of their teeth. So the whine's pitch follows from
the teeth above, and its level is set by measurement, as in "Gear whine" in `docs/simulator-notes.md`.

**Estimated or fitted:** cam, head flow (its peak stays below the 220/168 cfm claimed for
[modified heads](https://www.explorerforum.com/forums/threads/4-0l-sohc-v6-performance-heads.415338/)),
combustion efficiency, rotating masses, intake volumes, ignition timing, idle speed, and every
length and volume in `v6_exhaust.py`.

**Measured:** 242 lb-ft @ 3500 rpm, 208 hp @ 5300 rpm, 0-60 mph in 6.7 s, idle at about 700 rpm.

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
