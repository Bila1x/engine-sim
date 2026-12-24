#!/usr/bin/env python3
"""Impulse response of a stock 2005-09 Mustang V6 exhaust, downstream of the Y.

Plane-wave transfer-matrix model: intermediate pipe -> two-chamber muffler with a
Helmholtz (anti-drone) chamber -> tailpipe -> open end -> listener behind the car.
Dimensions are estimates for the stock 2.25 in single system, not measurements.

    ./sim exec python3 cars/s197-mustang/v6_exhaust.py cars/s197-mustang/v6_exhaust.wav
"""
import sys

import numpy as np
from scipy.io import wavfile

RATE, N = 44100, 1 << 16
f = np.fft.rfftfreq(N, 1 / RATE)
f[0] = 1e-3
w = 2 * np.pi * f


def gas(kelvin):
    return 101325 / (287 * kelvin), np.sqrt(1.36 * 287 * kelvin)  # density, sound speed


def pipe(length, area, kelvin, loss=1.0):
    rho, c = gas(kelvin)
    radius = np.sqrt(area / np.pi)
    # Wall (viscothermal) loss grows with sqrt(f); turbulent flow adds a constant part
    alpha = loss * (4.5e-5 * np.sqrt(f) / radius + 0.05)
    k = w / c - 1j * alpha
    z = rho * c / area
    return np.array([[np.cos(k * length), 1j * z * np.sin(k * length)],
                     [1j * np.sin(k * length) / z, np.cos(k * length)]])


def shunt(impedance):
    one = np.ones_like(f, dtype=complex)
    return np.array([[one, 0 * one], [1 / impedance, one]])


def chain(*parts):
    total = parts[0]
    for part in parts[1:]:
        total = np.einsum('ijf,jkf->ikf', total, part)
    return total


def response(system, source_area, exit_area, hot, cool):
    """Flow velocity at the tip per unit pressure wave sent into the system.

    Radiated pressure is the time derivative of this, but the simulator's
    synthesizer already differentiates its input (hf_gain), so it isn't done here.
    """
    rho_s, c_s = gas(hot)
    rho, c = gas(cool)
    a = np.sqrt(exit_area / np.pi)
    z_source = rho_s * c_s / source_area
    z_tip = rho * c / exit_area * (0.25 * (w * a / c) ** 2 / (1 + 0.25 * (w * a / c) ** 2)
                                   + 0.61j * w * a / c / (1 + (w * a / c) ** 2))
    (a11, a12), (a21, a22) = system
    return 2 / (a11 * z_tip + a12 + z_source * (a21 * z_tip + a22))


tube = np.pi * (0.0540 / 2) ** 2  # 2.25 in pipe, 54 mm bore
shell = 0.27 * 0.15               # oval muffler shell cross-section

mid_pipe = pipe(1.9, tube, 680)
tail_pipe = pipe(1.05, tube, 520)

rho_m, c_m = gas(600)
neck_area, neck_length, cavity = np.pi * 0.022 ** 2, 0.10, 0.006
helmholtz = (1j * w * rho_m * neck_length / neck_area
             + rho_m * c_m ** 2 / (1j * w * cavity) + 0.15 * rho_m * c_m / neck_area)

muffler = chain(pipe(0.17, shell, 600, 12), pipe(0.16, tube, 600, 4), shunt(helmholtz),
                pipe(0.20, shell, 600, 12))
muffled = response(chain(mid_pipe, muffler, tail_pipe), tube, tube, 680, 520)
# The internal tubes are perforated, so part of the wave passes almost straight through,
# with the packing and perforations absorbing the high end
leak = response(chain(mid_pipe, pipe(0.53, tube, 600, 6), tail_pipe), tube, tube, 680, 520)
h = 0.72 * muffled + 0.28 * leak / (1 + f / 900)

h *= 1 / (1 + (f / 5000) ** 4) * (f / 18) ** 2 / (1 + (f / 18) ** 2)  # band-limit
ir = np.fft.irfft(h, N)

# Drop the propagation delay, then add the ground bounce and faint outdoor scatter
start = np.argmax(np.abs(ir) > 0.02 * np.abs(ir).max())
ir = np.roll(ir, -max(0, start - 8))[:9000]
out = ir.copy()
bounce = int(0.0021 * RATE)
out[bounce:] += 0.45 * ir[:-bounce]
rng = np.random.default_rng(1)
scatter = rng.normal(size=5000) * np.exp(-np.arange(5000) / (0.022 * RATE))
scatter = np.convolve(scatter, np.hanning(24) / 12, 'same')
scatter[:int(0.006 * RATE)] = 0
scatter *= 0.10 / np.sqrt(np.sum(scatter ** 2))
out += np.convolve(ir, scatter)[:len(out)]

out *= np.minimum(1, np.linspace(6, 0, len(out)))  # fade the tail
out *= 32000 / np.abs(out).max()
wavfile.write(sys.argv[1], RATE, np.round(out).astype(np.int16))
