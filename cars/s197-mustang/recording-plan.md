# Recording a real 2007 V6 with the stock exhaust and intake

What the simulated V6 has been compared with so far is two phone clips of parked 2005 cars
([1](https://www.youtube.com/watch?v=Oqm9AoAsF_A), [2](https://www.youtube.com/watch?v=BIQliX_zVco)). They disagree with each other in the bass, their rpm had to be estimated from the sound, and they cover nothing above 4000 rpm, under load or in the cabin. One controlled session would settle most of the open questions below. Not done yet.

Compare the result with `./sim compare`. If time is short, the cabin runs and the blips come first.

## What to record

Setup: outdoors, away from walls, on a calm day, engine warm. Mic about 1 m from the tailpipe tip, 45° off to the side and out of the gas stream, with a windscreen. Record WAV at 48 kHz and 24-bit or better, with automatic gain and low-cut off. Set the level on the loudest run, leave at least 6 dB of headroom, then don't touch it. Say the name of each run aloud and blip the throttle once at its start, to line it up with the OBD log.

- [ ] **Idle**, 60 s
- [ ] **Steady revs** in neutral: 1000 to 4000 rpm in steps of 500, about 10 s each
- [ ] **Slow sweeps**: idle to 4000 rpm over about 10 s, three times
- [ ] **Blips**: five, each with the throttle fully released until the engine is back at idle
- [ ] **OBD log** during all of the above: rpm and throttle first, since every extra value slows the log. Add ignition timing, air flow (MAF) and coolant temperature for the steady revs
- [ ] **Under load**, only where it's safe and legal: second gear from 1500 to 5000 rpm at full throttle (about 16 to 54 mph), then coast down in gear. Mic or recorder secured at the rear, out of the wind and the exhaust gas
- [ ] **Cabin**, as a passenger, only where it's safe and legal: recorder at head height, windows up, fan and radio off. In third gear, hold 2500 rpm for 5 s, go to full throttle up to about 5000 rpm, then lift off and coast. Three times, then once more coasting through the same speeds in neutral, which leaves only road and wind noise. A phone will do, and so does OBD for the rpm
- [ ] **Engine bay**, optional: idle, a few steady revs and two blips with the mic near the air intake, clear of belts and fans
- [ ] **Phone** filming from 3-5 m behind the car, as a second position comparable to the two clips

## What to measure under the car

Exhaust cold, car on ramps or stands:

- [ ] Outside diameter of the pipes
- [ ] Length of each Y-pipe leg, from manifold to junction
- [ ] Junction to muffler
- [ ] Muffler length, width and height, and where its pipes enter and leave
- [ ] Muffler to tip, and the tip's diameter

## What to measure under the hood

Engine off and cool. A tape measure will do:

- [ ] Snorkel: opening size and length
- [ ] Airbox: length, width and height
- [ ] Tube from the airbox to the throttle: length and outside diameter
- [ ] Any side chamber (resonator) on the tube: size, and where it joins

## What each part settles

| Data | Open question |
| --- | --- |
| Steady revs, calibrated mic | Bass level (63 Hz) and the uneven beat (order 1.5), where the two clips disagree |
| Blips with OBD throttle | Whether the doubled inertia is real or the car's throttle control slows the fall in revs |
| Coast down | The low throb that is at least 10 dB too weak |
| Pull under load | Everything above 4000 rpm and under load, which was never compared |
| Pipe and muffler sizes | Whether real geometry can replace the 100 Hz dip in `fitted` |
| Cabin | What the whoosh heard at full throttle is made of, and how the cabin changes it. Two mock-ups made from a description alone, without a recording, were both far off |
| Snorkel, airbox and tube sizes | The pitch of the intake's resonances, which are estimates otherwise |
| Engine bay | Whether intake and mechanical noise are worth adding to the C++ core |

## Microphones

Prices are in US dollars, seen in December 2026, without shipping or tax.

| Option | Price | Loudest sound | Notes |
| --- | --- | --- | --- |
| **[miniDSP UMIK-1](https://www.parts-express.com/pedocs/specs/230-332--minidsp-umik-1-omni-directional-usb-measurement-calibrated-microphone-data-sheet.pdf)** (recommended) | [$79](https://www.audioendgame.com/articles/umik-1-vs-umik-2) from miniDSP, as checked by a review on Nov 16 | 133 dB at 0 dB gain | USB, calibrated per unit, 20 Hz-20 kHz ±1 dB. Windscreen, small stand and 2 m cable included. Needs a laptop, or a phone that accepts it |
| [Dayton iMM-6C](https://www.daytonaudio.com/product/1974/imm-6c-idevice-usb-c-calibrated-microphone) | $58.99 list, [about $45-50](https://camelcamelcamel.com/product/B0CMV914QV) on Amazon | 127 dB according to one shop | Cheapest calibrated option. Plugs into a USB-C phone; needs an app that records unprocessed WAV, and a windscreen |
| [Zoom H1essential](https://zoomcorp.com/en/us/handheld-recorders/handheld-recorders/h1essential/) | [$110](https://www.guitarcenter.com/Zoom/H1essential-32-Bit-Float-Stereo-Recorder-1500000419095.gc) | 120 dB | Standalone recorder, easiest for the run under load. 32-bit float, so no level to set. Not calibrated, so its bass can't be trusted alone |
| [Dayton EMM-6](https://www.daytonaudio.com/product/911/emm-6-electret-measurement-microphone) + [Zoom H4essential](https://www.sweetwater.com/store/detail/H4E--zoom-h4essential-portable-recorder) | $78 + $220, plus an XLR cable | 127 dB | Calibrated and standalone: does every run, at nearly four times the price |

- The UMIK-1's gain is set by switches inside it. [One owner's](https://www.avnirvana.com/threads/how-do-i-correct-the-umik-1-calibration-file-to-reflect-a-gain-setting-change-in-the-pcb.9779/) arrived at 18 dB, which would lower its limit to about 115 dB. That is probably enough at 1 m from a stock exhaust, but check the level on the loudest run.
- Not worth it here: the UMIK-2 costs $195 and has a lower limit (125 dB). The Behringer ECM8000 costs about $26 but has no calibration for the individual unit.
- A phone alone is good enough for rpm, idle and falling revs. It isn't for bass and tone, because its response and automatic gain are unknown, which is the problem the current clips have.
