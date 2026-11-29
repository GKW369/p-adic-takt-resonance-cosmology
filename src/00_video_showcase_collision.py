#!/usr/bin/env python3
# ==============================================================================
# pTRC Framework - Discrete 1-Bit Integer Physics & Observer Windtunnel v4.6.0
# Copyright (c) 2026 Kurt Guido Wirminghaus. All Rights Reserved.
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
import ctypes, os, platform, subprocess, tempfile, time
from importlib import import_module
from pathlib import Path

gc = import_module("00_ptrc_game_collision_live")
from ptrc_light_universe import PTRC_WIND_AGENTS

with tempfile.TemporaryDirectory() as tmp:
    so = Path(tmp) / "libptrc_gc.so"
    subprocess.run(["gcc", "-std=c11", "-O3", "-shared", "-fPIC", "-Iembedded/graphics", "-Iembedded/game_collision", "embedded/graphics/ptrc_light_universe.c", "embedded/game_collision/ptrc_game_collision.c", "-pthread", "-ldl", "-o", str(so)], check=True)
    lib = ctypes.CDLL(str(so))
    lib.ptrc_gc_init.argtypes = [ctypes.POINTER(gc.CPtrcGcWorld), ctypes.c_uint64]
    lib.ptrc_gc_step_tick.argtypes = [ctypes.POINTER(gc.CPtrcGcWorld)]
    lib.ptrc_gc_wipe.argtypes = [ctypes.POINTER(gc.CPtrcGcWorld)]
    w = gc.CPtrcGcWorld()
    lib.ptrc_gc_init(ctypes.byref(w), 137210144)
    be = "OPENCL INT32-GPU" if w.sim.gpu_int32_active == 1 else "ISO-C11 CPU INT32 (0 FLOAT)"
    print("\033[2J\033[H======================================================================")
    print("  pTRC ZERO-FPU GAME-COLLISION ENGINE (v4.6.0) — LIVE BENCHMARK")
    print("======================================================================")
    print(f"  HOST: {platform.machine()} ({os.cpu_count()} Threads) | BACKEND: {be}")
    print(f"  MATH: Pure Integer Z^3 \\ {{0}} | float/double: 0 | malloc: 0")
    print(f"  ENTITIES: {PTRC_WIND_AGENTS:,} Clusters ({PTRC_WIND_AGENTS*13:,} Space Crystals)")
    print("----------------------------------------------------------------------")
    for _ in range(15):
        t0 = time.perf_counter()
        for _ in range(50): lib.ptrc_gc_step_tick(ctypes.byref(w))
        ms = (time.perf_counter() - t0) * 1000.0
        cps = int((50 * PTRC_WIND_AGENTS * 13) / (ms / 1000.0))
        print(f"  TAKT {w.sim.takt_counter:05d} | {ms/50:5.2f} ms/Tick | {cps:10,} Crystals/s | Tunneling: {w.tunneling_escapes} | Hash: 0x{w.lockstep_state_hash:016X}")
        time.sleep(0.12)
    print("======================================================================")
    lib.ptrc_gc_wipe(ctypes.byref(w))
