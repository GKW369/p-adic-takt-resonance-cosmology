#!/usr/bin/env python3
# ==============================================================================
# pTRC Framework - Discrete 1-Bit Integer Physics Engine
# Copyright (c) 2026 Kurt Guido Wirminghaus
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program (see the LICENSE file in the root directory).
# If not, see <https://gnu.org>.
# ==============================================================================

# -*- coding: utf-8 -*-

import ctypes, os, platform, tempfile, time
from importlib import import_module
from pathlib import Path

gc = import_module("00_ptrc_game_collision_live")
from ptrc_light_universe import PTRC_WIND_AGENTS

print("\033[2J\033[H============================================================================")
print("  pTRC GAME-COLLISION — SPHERE-CONE CAVITY SELF-TEST & LOCKSTEP BENCHMARK")
print("============================================================================")
print(f"  HOST: {platform.machine()} ({os.cpu_count()} Threads) | ARITHMETIC: Z^3 \\ {{0}} (0 Float / 0 malloc)")
print(f"  GEOMETRY: Hollow Crystal Sphere + Parabolic Cavity | {PTRC_WIND_AGENTS*13:,} Space Crystals")
print("----------------------------------------------------------------------------")
with tempfile.TemporaryDirectory() as tmp:
    lib = gc.build_gc_lib(Path(tmp))
    w1, w2 = gc.CPtrcGcWorld(), gc.CPtrcGcWorld()
    lib.ptrc_gc_init(ctypes.byref(w1), 137210144)
    lib.ptrc_gc_init(ctypes.byref(w2), 137210144)
    w1.sim.tunnel_geometry_mode = 2
    w2.sim.tunnel_geometry_mode = 2
    rgb = (ctypes.c_uint8 * (1920 * 1080 * 3))()
    for step in range(1, 6):
        t0 = time.perf_counter()
        for _ in range(50):
            lib.ptrc_gc_step_tick(ctypes.byref(w1))
            lib.ptrc_gc_step_tick(ctypes.byref(w2))
        dt_ms = (time.perf_counter() - t0) * 1000.0
        ms_tick = dt_ms / 100.0
        cps = int((100 * PTRC_WIND_AGENTS * 13) / (dt_ms / 1000.0))
        assert w1.lockstep_state_hash == w2.lockstep_state_hash and w1.tunneling_escapes == 0
        print(f"  TAKT {w1.sim.takt_counter:04d} | {ms_tick:5.2f} ms/Tick | {cps:11,} Crystals/s | SphereHits: {w1.rigid_sphere_hits:6,} | Tunneling: 0 | Hash: 0x{w1.lockstep_state_hash:016X}")
    tr0 = time.perf_counter()
    for _ in range(10):
        lib.ptrc_gc_render_rgb24(ctypes.byref(w1), 1920, 1080, rgb)
    fps_1080p = 10.0 / (time.perf_counter() - tr0)
    print("----------------------------------------------------------------------------")
    print(f"  [PASS] 100% LOCKSTEP VERIFIED | Full-HD Z-Buffer Benchmark: {fps_1080p:5.1f} FPS | Launching Live 3D...")
    print("============================================================================")

v = gc.PtrcGameCollisionLiveViewer()
v.world.sim.tunnel_geometry_mode = 2
v.run()
