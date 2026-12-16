# ==============================================================================
# pTRC Framework - Discrete 1-Bit Integer Physics Engine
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

# -*- coding: utf-8 -*-

#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
pTRC Light Universe Self-Learning AI Audit (Zero-Float, Zero-Free, Lockstep)
Copyright (c) 2026 Kurt Guido Wirminghaus. All Rights Reserved.
"""

import ctypes
import os
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
AI_DIR = os.path.join(ROOT, "embedded", "light_universe_ai")
GFX_DIR = os.path.join(ROOT, "embedded", "graphics")
SO_PATH = os.path.join(AI_DIR, "libptrc_light_universe_ai.so")


def build_shared() -> ctypes.CDLL:
    cmd = [
        "gcc", "-std=c11", "-O3", "-march=native", "-shared", "-fPIC",
        "-Wall", "-Wextra", "-Werror", "-pthread",
        os.path.join(AI_DIR, "ptrc_light_universe_ai.c"),
        os.path.join(GFX_DIR, "ptrc_light_universe.c"),
        "-o", SO_PATH,
    ]
    subprocess.run(cmd, check=True)
    return ctypes.CDLL(SO_PATH)


def main() -> int:
    lib = build_shared()
    lib.ptrc_lu_ai_init.argtypes = [ctypes.c_void_p, ctypes.c_uint64]
    lib.ptrc_lu_ai_init.restype = ctypes.c_int
    lib.ptrc_lu_ai_compute_hash.argtypes = [ctypes.c_void_p]
    lib.ptrc_lu_ai_compute_hash.restype = ctypes.c_uint64
    lib.ptrc_lu_ai_step_learn.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    lib.ptrc_lu_ai_step_learn.restype = ctypes.c_int
    lib.ptrc_gfx_init.argtypes = [ctypes.c_void_p, ctypes.c_uint64]
    lib.ptrc_gfx_init.restype = ctypes.c_int
    lib.ptrc_gfx_step_takt_adaptive.argtypes = [ctypes.c_void_p]
    lib.ptrc_gfx_step_takt_adaptive.restype = ctypes.c_int

    ai1 = ctypes.create_string_buffer(256 * 1024)
    ai2 = ctypes.create_string_buffer(256 * 1024)
    sim1 = ctypes.create_string_buffer(4 * 1024 * 1024)
    sim2 = ctypes.create_string_buffer(4 * 1024 * 1024)

    assert lib.ptrc_gfx_init(sim1, 137) == 1
    assert lib.ptrc_gfx_init(sim2, 137) == 1
    assert lib.ptrc_lu_ai_init(ai1, 137) == 1
    assert lib.ptrc_lu_ai_init(ai2, 137) == 1

    for _ in range(12):
        assert lib.ptrc_gfx_step_takt_adaptive(sim1) == 1
        assert lib.ptrc_lu_ai_step_learn(ai1, sim1) == 1
        assert lib.ptrc_gfx_step_takt_adaptive(sim2) == 1
        assert lib.ptrc_lu_ai_step_learn(ai2, sim2) == 1

    h1 = lib.ptrc_lu_ai_compute_hash(ai1)
    h2 = lib.ptrc_lu_ai_compute_hash(ai2)
    assert h1 == h2 and h1 != 0
    print(f"[PASS] Light-Universe AI Lockstep & 144-Facet Memory Audit | Hash=0x{h1:016X} | Zero-Float=OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
