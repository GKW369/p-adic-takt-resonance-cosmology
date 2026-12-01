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
from pathlib import Path
from importlib import import_module
from ptrc_light_universe import PTRC_WIND_AGENTS
CPtrcGcWorld = import_module("00_ptrc_game_collision_live").CPtrcGcWorld

class CPtrcLuAiCtx(ctypes.Structure):
    _fields_ = [
        ("facet_memory", ctypes.c_uint8 * 65536),
        ("policy_weights", ctypes.c_uint8 * 144),
        ("adaptive_threshold", ctypes.c_uint32),
        ("total_drag_impulse", ctypes.c_uint64),
        ("learning_updates", ctypes.c_uint64),
        ("evasions_triggered", ctypes.c_uint64),
        ("viewport_sieve", ctypes.c_uint8 * 30000),
        ("culled_edge_clusters", ctypes.c_uint32),
        ("lockstep_ai_hash", ctypes.c_uint64),
    ]

with tempfile.TemporaryDirectory() as tmp:
    so = Path(tmp) / "libptrc_ai_live.so"
    subprocess.run(["gcc", "-std=c11", "-O3", "-march=native", "-pthread", "-shared", "-fPIC", "-Iembedded/graphics", "-Iembedded/light_universe_ai", "embedded/graphics/ptrc_light_universe.c", "embedded/light_universe_ai/ptrc_light_universe_ai.c", "-ldl", "-o", str(so)], check=True)
    lib = ctypes.CDLL(str(so))
    w, ai = CPtrcGcWorld(), CPtrcLuAiCtx()
    lib.ptrc_gfx_init(ctypes.byref(w.sim), 137210144)
    lib.ptrc_lu_ai_init(ctypes.byref(ai), 137210144)
    lib.ptrc_lu_ai_compute_hash.restype = ctypes.c_uint64

    print("\033[2J\033[H====================================================================================")
    print("  pTRC SELF-LEARNING 144-FACET AI — LIVE SWARM POLICY & VIEWPORT SIEVE BENCHMARK")
    print("====================================================================================")
    print(f"  HOST: {platform.machine()} ({os.cpu_count()} Threads) | FREE MEMORY FACETS: 120 (24..143) | STATES/NODE: 256")
    print(f"  ENTITIES: {PTRC_WIND_AGENTS:,} Clusters ({PTRC_WIND_AGENTS*13:,} Space Crystals) | 0 Floats | 0 malloc")
    print("------------------------------------------------------------------------------------")
    for _ in range(12):
        t0 = time.perf_counter()
        for _ in range(25):
            lib.ptrc_gfx_step_takt_adaptive(ctypes.byref(w.sim))
            lib.ptrc_lu_ai_step_learn(ctypes.byref(ai), ctypes.byref(w.sim))
        ms = ((time.perf_counter() - t0) * 1000.0) / 25.0
        print(f"  TAKT {w.sim.takt_counter:04d} | {ms:5.2f} ms/Step | Evasions: {ai.evasions_triggered:7,} | EdgeCulled: {ai.culled_edge_clusters:4d} | Thresh: {ai.adaptive_threshold:3d} | AI-Hash: 0x{ai.lockstep_ai_hash:016X}")
    print("====================================================================================")
    lib.ptrc_lu_ai_wipe(ctypes.byref(ai))
    lib.ptrc_gfx_wipe(ctypes.byref(w.sim))
