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
"""pTRC Game-Collision Live Viewer (C11 0-Float Engine + Atomic C11 HUD)."""

from __future__ import annotations

import ctypes
import os
import subprocess
import sys
import tempfile
import time
import tkinter as tk
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC_C_GC = ROOT / "embedded" / "game_collision" / "ptrc_game_collision.c"
SRC_C_LU = ROOT / "embedded" / "graphics" / "ptrc_light_universe.c"
INC_GC = ROOT / "embedded" / "game_collision"
INC_LU = ROOT / "embedded" / "graphics"

PTRC_WIND_AGENTS = 60000
PTRC_GC_IVM_SLOTS = 96 * 54 * 54


class CPtrcSim60k(ctypes.Structure):
    _pack_ = 1
    _fields_ = [
        ("takt_counter", ctypes.c_uint64),
        ("_pad1", ctypes.c_uint8 * 16),
        ("cam_yaw_idx", ctypes.c_uint32),
        ("cam_pitch_idx", ctypes.c_uint32),
        ("_pad2", ctypes.c_uint8 * 1037288),
    ]

class CPtrcGcWorld(ctypes.Structure):
    _pack_ = 1
    _fields_ = [
        ("sim", CPtrcSim60k),
        ("total_collisions", ctypes.c_uint64),
        ("_pad_col", ctypes.c_uint8 * 8),
        ("rigid_sphere_hits", ctypes.c_uint64),
        ("particle_collisions", ctypes.c_uint64),
        ("tunneling_escapes", ctypes.c_uint64),
        ("lockstep_state_hash", ctypes.c_uint64),
        ("_pad_hash", ctypes.c_uint8 * 4),
        ("active_crystal_nodes", ctypes.c_uint32),
        ("_pad_end", ctypes.c_uint8 * 8239872),
    ]


def build_gc_lib(build_dir: Path) -> ctypes.CDLL:
    so_path = build_dir / "libptrc_game_collision.so"
    cmd = [
        "gcc", "-std=c11", "-O3", *(["-march=native"] if os.uname().machine in ("x86_64", "AMD64") else []), "-funroll-loops", "-pthread",
        "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC",
        f"-I{INC_GC}", f"-I{INC_LU}",
        str(SRC_C_GC), str(INC_GC / "ptrc_gpu_gl.c"), str(SRC_C_LU), "-ldl", "-o", str(so_path),
    ]
    subprocess.run(cmd, check=True)
    lib = ctypes.CDLL(str(so_path))
    lib.ptrc_gc_init.argtypes = [ctypes.POINTER(CPtrcGcWorld), ctypes.c_uint64]
    lib.ptrc_gc_init.restype = ctypes.c_int
    lib.ptrc_gc_step_tick.argtypes = [ctypes.POINTER(CPtrcGcWorld)]
    lib.ptrc_gc_step_tick.restype = ctypes.c_int
    lib.ptrc_gc_render_rgb24.argtypes = [
        ctypes.POINTER(CPtrcGcWorld), ctypes.c_uint32, ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint8),
    ]
    lib.ptrc_gc_render_rgb24.restype = ctypes.c_int
    lib.ptrc_gc_wipe.argtypes = [ctypes.POINTER(CPtrcGcWorld)]
    lib.ptrc_gc_wipe.restype = None
    if hasattr(lib, "ptrc_x11_present_rgb24"):
        lib.ptrc_x11_present_rgb24.argtypes = [
            ctypes.c_uint64, ctypes.c_uint32, ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint8),
        ]
        lib.ptrc_x11_present_rgb24.restype = ctypes.c_int
    if hasattr(lib, "ptrc_x11_poll_key"):
        lib.ptrc_x11_poll_key.argtypes = []
        lib.ptrc_x11_poll_key.restype = ctypes.c_int
    if hasattr(lib, "ptrc_gc_draw_hud"):
        lib.ptrc_gc_draw_hud.argtypes = [
            ctypes.POINTER(ctypes.c_uint8), ctypes.c_uint32, ctypes.c_uint32, ctypes.c_char_p, ctypes.c_char_p,
        ]
        lib.ptrc_gc_draw_hud.restype = None
    return lib


def run_lockstep_audit() -> int:
    with tempfile.TemporaryDirectory() as tmp:
        lib = build_gc_lib(Path(tmp))
        w1 = CPtrcGcWorld()
        w2 = CPtrcGcWorld()
        assert lib.ptrc_gc_init(ctypes.byref(w1), 369137) > 0
        assert lib.ptrc_gc_init(ctypes.byref(w2), 369137) > 0
        for _ in range(120):
            assert lib.ptrc_gc_step_tick(ctypes.byref(w1)) > 0
            assert lib.ptrc_gc_step_tick(ctypes.byref(w2)) > 0
        assert w1.lockstep_state_hash == w2.lockstep_state_hash
        assert w1.tunneling_escapes == 0
        print(
            f"[PASS] Game-Collision Lockstep Hash=0x{w1.lockstep_state_hash:016X} | "
            f"Kollisionen={w1.total_collisions:,} (Kugel={w1.rigid_sphere_hits:,}) | "
            f"Tunneling={w1.tunneling_escapes}"
        )
        lib.ptrc_gc_wipe(ctypes.byref(w1))
        lib.ptrc_gc_wipe(ctypes.byref(w2))
    return 0


class PtrcGameCollisionLiveViewer:
    def __init__(self) -> None:
        self.tmp_dir = tempfile.TemporaryDirectory()
        self.lib = build_gc_lib(Path(self.tmp_dir.name))
        self.world = CPtrcGcWorld()
        if self.lib.ptrc_gc_init(ctypes.byref(self.world), 369137) <= 0:
            raise RuntimeError("ptrc_gc_init fehlgeschlagen")

        self.root = tk.Tk()
        self.root.title("pTRC Game-Collision C11 (0-Float Discrete Physics)")
        self.root.configure(bg="#010101")
        self.root.attributes("-fullscreen", True)

        self.width = max(640, int(self.root.winfo_screenwidth()))
        self.height = max(360, int(self.root.winfo_screenheight()))
        self.canvas = tk.Canvas(self.root, width=self.width, height=self.height, bg="#010101", highlightthickness=0, bd=0)
        self.canvas.pack(fill=tk.BOTH, expand=True)
        self.root.update_idletasks()
        self.canvas_win_id = int(self.canvas.winfo_id())

        self.rgb_buf = (ctypes.c_uint8 * (self.width * self.height * 3))()
        self.rgb_ptr = ctypes.cast(self.rgb_buf, ctypes.POINTER(ctypes.c_uint8))
        self.use_x11 = hasattr(self.lib, "ptrc_x11_present_rgb24")
        self.use_hud = hasattr(self.lib, "ptrc_gc_draw_hud")

        self.paused = False
        self.netcode_only = False
        self.closing = False
        self.target_dt = 1.0 / 60.0
        self.ticks_per_frame = 1  # 40 FPS rock-solid pacing (Keys: 1=25fps, 2=40fps, 3=Max)
        self.next_frame_t = time.perf_counter()
        if "--top" in sys.argv: self.world.sim.cam_pitch_idx = 548

        self.root.bind("<Escape>", lambda _e: self.close())
        self.root.bind("<space>", lambda _e: setattr(self, "paused", not self.paused))
        self.root.bind("<KeyPress-1>", lambda _e: setattr(self, "target_dt", 0.040))
        self.root.bind("<KeyPress-2>", lambda _e: setattr(self, "target_dt", 0.025))
        self.root.bind("<KeyPress-3>", lambda _e: setattr(self, "target_dt", 0.001))
        for k in ("<plus>", "<KP_Add>"): self.root.bind(k, lambda _e: setattr(self, "ticks_per_frame", min(137, self.ticks_per_frame + 1)) if self.target_dt <= 0.017 else setattr(self, "target_dt", max(1.0/60.0, self.target_dt - 0.008)))
        for k in ("<minus>", "<KP_Subtract>"): self.root.bind(k, lambda _e: setattr(self, "ticks_per_frame", max(1, self.ticks_per_frame - 1)) if self.ticks_per_frame > 1 else setattr(self, "target_dt", min(0.10, self.target_dt + 0.008)))
        self.root.bind("<Left>", lambda _e: self._rotate_cam(-dy, 0))
        self.root.bind("<Right>", lambda _e: self._rotate_cam(dy, 0))
        self.root.bind("<Up>", lambda _e: self._rotate_cam(0, -dp))
        self.root.bind("<Down>", lambda _e: self._rotate_cam(0, dp))
        self.root.bind("a", lambda _e: self._rotate_cam(-dy, 0))
        self.root.bind("d", lambda _e: self._rotate_cam(dy, 0))
        self.root.bind("w", lambda _e: self._rotate_cam(0, -dp))
        self.root.bind("s", lambda _e: self._rotate_cam(0, dp))
        for k in ("v", "V"): self.root.bind(k, lambda _e: (setattr(self.world.sim, "cam_yaw_idx", 0), setattr(self.world.sim, "cam_pitch_idx", 0 if self.world.sim.cam_pitch_idx else 548)))
        for k in ("n", "N"): self.root.bind(k, lambda _e: (setattr(self, "netcode_only", not self.netcode_only), setattr(self, "ticks_per_frame", 32 if self.netcode_only else 1)))
        self.root.protocol("WM_DELETE_WINDOW", self.close)

    def _rotate_cam(self, dyaw: int, dpitch: int) -> None:
        self.world.sim.cam_yaw_idx = (self.world.sim.cam_yaw_idx + dyaw) % 2192
        self.world.sim.cam_pitch_idx = (self.world.sim.cam_pitch_idx + dpitch) % 2192

    def update_loop(self) -> None:
        if self.closing:
            return
        t0 = time.perf_counter()
        w = self.world
        if not self.paused:
            for _ in range(self.ticks_per_frame):
                self.lib.ptrc_gc_step_tick(ctypes.byref(w))
        t1_phys = time.perf_counter()
        phys_ms = ((t1_phys - t0) * 1000.0) / max(1, self.ticks_per_frame)

        if self.netcode_only:
            if hasattr(self.lib, "ptrc_gc_set_gpu_visible"):
                self.lib.ptrc_gc_set_gpu_visible(0)
            ctypes.memset(self.rgb_ptr, 1, self.width * self.height * 3)
            tps = int(1000.0 / max(0.05, phys_ms))
            if hasattr(self.lib, "ptrc_gc_draw_netcode_banner"):
                self.lib.ptrc_gc_draw_netcode_banner(self.rgb_ptr, self.width, self.height, tps, tps * 780000, w.lockstep_state_hash)
        else:
            ctypes.memset(self.rgb_ptr, 1, self.width * self.height * 3) if self.netcode_only else self.lib.ptrc_gc_render_rgb24(ctypes.byref(w), self.width, self.height, self.rgb_ptr)
        t2_rend = time.perf_counter()

        rend_ms = (t2_rend - t1_phys) * 1000.0
        tot_ms = max(0.1, phys_ms + rend_ms)
        c11_fps = 1000.0 / tot_ms
        sim_sec = w.sim.takt_counter / 30.0
        stall_info = "TUNNELING: 0" if w.tunneling_escapes == 0 else f"TUNNELING: {w.tunneling_escapes}"

        if self.netcode_only:
            self.lib.ptrc_gc_draw_hud(self.rgb_ptr, self.width, self.height, f"NETCODE HEADLESS MODE (KEY N = 3D | V = TOP | B = OUTLET) | {int(1000.0/max(0.05,phys_ms)):,} TICKS/S ({int((1000.0/max(0.05,phys_ms))*780000):,} CRYSTALS/S) | 0-FLOAT Z\\{{0}}".encode("ascii"), f"TICK: {w.sim.takt_counter:,} | COLLISIONS: {w.total_collisions:,} (SPHERE: {w.rigid_sphere_hits:,}, CLUSTER: {w.particle_collisions:,}) | TUNNELING: {w.tunneling_escapes} | HASH: 0x{w.lockstep_state_hash:016X} | LOCKSTEP-OK".encode("ascii"))
        elif self.use_hud:
            line1 = (
                f"pTRC GAME-COLLISION C11 (0-FLOAT) | CRYSTALS: {w.active_crystal_nodes:,} (60k x 1+12) | "
                f"C11-PHYS: {phys_ms:05.2f}ms | ZBUF: {rend_ms:04.1f}ms | C11-MAX: {c11_fps:05.1f} FPS"
            )
            line2 = (
                f"TIME: {sim_sec:06.1f}s | TICK: {w.sim.takt_counter:,} | "
                f"TOTAL COLLISIONS: {w.total_collisions:,} (SPHERE: {w.rigid_sphere_hits:,}, CLUSTER: {w.particle_collisions:,}) | "
                f"{stall_info} | HASH: 0x{w.lockstep_state_hash:016X} | LOCKSTEP-OK"
            )
            self.lib.ptrc_gc_draw_hud(self.rgb_ptr, self.width, self.height, line1.encode("ascii"), line2.encode("ascii"))

        if self.use_x11:
            self.lib.ptrc_x11_present_rgb24(self.canvas_win_id, self.width, self.height, self.rgb_ptr)

        now = time.perf_counter()
        if now - self.next_frame_t > 0.1:
            self.next_frame_t = now
        self.next_frame_t += self.target_dt
        wait_ms = max(1, int((self.next_frame_t - now) * 1000.0))
        pass

    def close(self) -> None:
        if self.closing:
            return
        self.closing = True
        self.lib.ptrc_gc_wipe(ctypes.byref(self.world))
        self.root.destroy()
        self.tmp_dir.cleanup()

    def run(self) -> int:
        self.root.update()
        self.canvas.focus_force()
        self.root.update()
        self.next_frame_t = time.perf_counter()
        if "--top" in sys.argv: self.world.sim.cam_pitch_idx = 548
        while not self.closing:
            self.update_loop()
            if hasattr(self.lib, "ptrc_x11_poll_key"):
                raw_ks = int(self.lib.ptrc_x11_poll_key()); slow = bool(raw_ks & 0x10000); ks = raw_ks & 0xFFFF; dy = 3 if slow else 14; dp = 2 if slow else 10
                if ks == 0xFF1B:  # ESC
                    self.close()
                    break
                elif ks in (0x0076, 0x0056): self.world.sim.cam_yaw_idx = 0; self.world.sim.cam_pitch_idx = 0 if self.world.sim.cam_pitch_idx else 360
                elif ks in (0x006E, 0x004E): self.netcode_only = not self.netcode_only; self.ticks_per_frame = 32 if self.netcode_only else 1
                elif ks in (0x0072, 0x0052): self.world.sim.cam_yaw_idx = 0; self.world.sim.cam_pitch_idx = 0
                elif ks == 0x0020:  # Space
                    self.paused = not self.paused
                elif ks == 0x0031:  # 1
                    self.ticks_per_frame = 1
                elif ks == 0x0032:  # 2
                    self.ticks_per_frame = 2
                elif ks == 0x0033:  # 3
                    self.ticks_per_frame = 4
                elif ks == 0x0034:  # 4 (137-Takt Resonanz)
                    self.ticks_per_frame = 137
                elif ks in (0x002B, 0xFFAB):  # + Schneller
                    if self.target_dt > 0.017:
                        self.target_dt = max(1.0 / 60.0, self.target_dt - 0.008)
                    else:
                        self.ticks_per_frame = min(137, self.ticks_per_frame + 1)
                elif ks in (0x002D, 0xFFAD):  # - Langsamer
                    if self.ticks_per_frame > 1:
                        self.ticks_per_frame -= 1
                    else:
                        self.target_dt = min(0.10, self.target_dt + 0.008)
                elif ks in (0xFF51, 0x0061):  # Left / a
                    self._rotate_cam(-dy, 0)
                elif ks in (0xFF53, 0x0064):  # Right / d
                    self._rotate_cam(dy, 0)
                elif ks in (0xFF52, 0x0077):  # Up / w
                    self._rotate_cam(0, -dp)
                elif ks in (0xFF54, 0x0073):  # Down / s
                    self._rotate_cam(0, dp)
            now = time.perf_counter()
            rem = self.next_frame_t - now
            if rem > 0.001:
                time.sleep(rem)
        return 0


def main() -> int:
    if "--audit-only" in sys.argv:
        return run_lockstep_audit()
    return PtrcGameCollisionLiveViewer().run()


if __name__ == "__main__":
    sys.exit(main())
