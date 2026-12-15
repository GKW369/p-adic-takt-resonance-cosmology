<!--
# ==============================================================================
# pTRC Framework - Discrete 1-Bit Integer Physics Engine
# Copyright (c) 2026 Kurt Guido Wirminghaus. All Rights Reserved.
#
# LICENSE & LIABILITY NOTICE:
# Academic, non-commercial research and evaluation is permitted strictly under 
# the terms of the GNU Affero General Public License version 3 (AGPLv3).
# For the complete, unedited license text see: https://gnu.org
#
# ANY COMMERCIAL DEPLOYMENT, production utilization, or proprietary enterprise 
# integration requires a separate, individually negotiated commercial infrastructure 
# waiver issued directly by the author.
#
# WARRANTY DISCLAIMER: THIS SOFTWARE IS PROVIDED "AS IS" AND ANY EXPRESS OR
# IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
# MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE SYSTEMATICALLY DISCLAIMED.
# ==============================================================================
-->

# pTRC Game-Collision / Near-Field Interaction Engine (`ptrc_game_collision`)

**Deterministic 1-Bit Integer Physics, Zero-Tunneling Guarantee & Lockstep Multiplayer Verification**  
Copyright (c) 2026 Kurt Guido Wirminghaus. All Rights Reserved.  
License: GNU Affero General Public License v3.0 (AGPL-3.0).

---

## 1. Motivation: Deterministic Near-Field Interaction for Real-Time Simulation

Conventional game physics engines rely on IEEE-754 floating-point arithmetic (`float`/`double`), continuous time deltas (`dt`), and axis-aligned octrees. In high-density or networked environments, this introduces three fundamental failure modes:
1. **Geometric Tunneling:** High-velocity projectiles or particles pass through thin boundaries between discrete integration steps.
2. **Multiplayer Desynchronization:** Differences in CPU instruction sets, FMA contractions, or compiler optimizations cause floating-point state drift across clients.
3. **Cubic Lattice Artifacts:** Axis-aligned spatial grids introduce directional bias and diagonal aliasing.

**`ptrc_game_collision` resolves these limitations architecturally as a self-contained C11 module (`embedded/game_collision/`):**
* **Zero-Tunneling Invariant (`tunneling_escapes == 0`):** Up to `60,000` dynamic `1+12` clusters (`780,000` space crystals) evolve on a discrete, positive-only `3+6+3` Isotropic Vector Matrix lattice (\(\mathbb{Z}_+^3\), `0xFF` = empty). No entity can skip a lattice site or penetrate a solid boundary without triggering a deterministic field deflection.
* **100% Bit-Identical Lockstep (`lockstep_state_hash`):** Every tick resolves updates symmetrically in a `-1` mirror sector (with `120`-facet ring memory) before committing to `+1`, verified via a deterministic 64-bit FNV-1a checksum across all active bodies.
* **Real-Time Near-Field Classification:** Separates every tick's interactions into **rigid-body near-field deflections** (rotating `3+6+3` IVM crystal sphere with directional 3D integer shading in a `1920 × 1080 × 1080` wind tunnel) and **cluster-to-cluster shell interactions** (with persistent cyan-to-magenta field excitation through the wake).

---

## 2. Core C11 API (`embedded/game_collision/ptrc_game_collision.h`)

The module is completely self-contained inside `embedded/game_collision/` (zero external dependencies beyond standard C11 and `pthread`):

| Function | Purpose |
| :--- | :--- |
| `ptrc_gc_init(world, seed)` | Initializes the `1920 × 1080 × 1080` positive-only IVM domain (`0xFF` empty), seeds `60,000` `1+12` clusters (`780,000` nodes) via SplitMix64, and mounts the rotating `3+6+3` IVM crystal sphere. |
| `ptrc_gc_step_tick(world)` | Executes one deterministic physics tick across 8 parallel pTRC worker threads with dual `+1 / -1` mirror synchronization, continuous left-inlet flow, and near-field shell repulsion. |
| `ptrc_gc_render_rgb24(world, w, h, rgb)` | Renders the integer-only perspective Z-buffer across 8 horizontal thread bands with directional 3D integer shading on the crystal sphere and persistent cyan-to-magenta wake trails. |
| `ptrc_gc_compute_lockstep_hash(world)` | Computes a deterministic 64-bit FNV-1a checksum over all `780,000` crystal nodes and interaction counters for bit-exact multiplayer/replay lockstep verification. |
| `ptrc_gc_wipe(world)` | Overwrites the entire world context with `0xFF` (`PTRC_GC_WIPE_FF`) upon shutdown. |

---

## 3. Crossed Holographic Plichta-Mirror & Hardware GLX Renderer (`ptrc_gpu_gl.c`, `v4.9.0`)

To eliminate redundant back-hemisphere and occluded-cluster bus transfers on integrated GPUs (e.g., Intel HD Graphics 4000), `ptrc_gpu_gl.c` mounts a dedicated X11/GLX child viewport beneath the 44 px C11 integer HUD bar and applies **stereo phase cancellation** along the observer vector:
* **1-6-3-3 Cuboctahedral Crystal Lattice (`1 + 6 + 3 + 3 = 13`):** Every active cluster is projected as a compact `1-6-3-3` crystal node (`1` central core + `6` equatorial + `3` upper + `3` lower) with depth-attenuated brightness down to `1×1` hardware pixels in the far field.
* **Atomic Repulsion Shell & 144-Facet Sphere:** Surrounds the rotating `144`-facet crystal sphere with an outer integer crystal repulsion layer (`R_crystal > R_collision`) to prevent visual or physical overlap, using Padé-approximated integer arc-length projection (`0` floats).
* **Headless Multiplayer Netcode Server Mode (`Key N`) & ANSI Fallback (`--ansi`):** Toggling `Key N` unmaps the 3D viewport (`0.0 ms` graphics overhead) and renders a high-contrast C11 developer telemetry banner directly in the framebuffer, while `--ansi` runs a zero-X11 terminal fallback for mobile/SSH environments (Termux, iSH).

---

## 4. Build & Live Interactive Viewer

Run the self-contained real-time 3D wind tunnel simulation from the repository root:

```bash
# 1. Interactive Full-HD 3D / GLX / Headless Netcode Showcase
PYTHONPATH=src python3 src/00_ptrc_game_collision_live.py

# 2. Headless Multi-Instance Lockstep & Zero-Tunneling Audit
PYTHONPATH=src python3 src/00_ptrc_game_collision_live.py --audit-only

# 3. Zero-X11 ANSI Terminal Fallback (SSH / Mobile / Termux)
PYTHONPATH=src python3 src/00_ptrc_game_collision_live.py --ansi
```

* **Controls:** Left-click + drag or `WASD`/Arrow keys to orbit the camera (`yaw`/`pitch`), `V` to toggle top-down orthographic view, `N` to toggle Headless Netcode Server Mode (`0.0 ms` graphics overhead), `Space` to pause/resume, `R` to reset camera, `ESC` to exit cleanly.
* **Verified Live Telemetry (`v4.9.0`, Multi-Core C11 `-O3 -march=native` + OpenGL 3.3 Core GLX):**
  * **Active Nodes:** `780,000` indivisible 144-facet crystals (`60,000` `1-6-3-3` clusters in `Z^3 \ {0}`)
  * **3D & Top-Down Views (`Key V`):** `64 – 75+ FPS` (`~5.9 – 7.4 ms` physics step on Intel HD 4000)
  * **Headless Server Mode (`Key N`):** `0.0 ms` graphics overhead | **`196 ticks/s` (`153,323,166 crystals/s`)**
  * **Tunneling Escapes:** `0` across `25,000,000+` cumulative field interactions
  * **Determinism:** `[LOCKSTEP-OK]` (64-bit deterministic state hash + 53-bit mantissa guard verified every tick)

* **Legacy Hardware Baseline & Modern CPU Scaling:** All `v4.9.0` benchmarks (`196 ticks/s` / `153.3M crystals/s` headless, `64–75+ FPS` GLX) were developed and recorded on a 2013 **Acer Aspire E1-570** living-room laptop (dual-core / 4 threads, Intel HD 4000, no discrete GPU). Scaling this zero-float C11 core to modern 16–64+ core workstation/server CPUs projects into **multi-billion crystal evaluations/s**.
