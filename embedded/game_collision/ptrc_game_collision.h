/*
==============================================================================
pTRC Framework - Discrete 1-Bit Integer Physics Engine
Copyright (c) 2026 Kurt Guido Wirminghaus. All Rights Reserved.

LICENSE & LIABILITY NOTICE:
Academic, non-commercial research and evaluation is permitted strictly under 
the terms of the GNU Affero General Public License version 3 (AGPLv3).
For the complete, unedited license text see: https://gnu.org

ANY COMMERCIAL DEPLOYMENT, production utilization, or proprietary enterprise 
integration requires a separate, individually negotiated commercial infrastructure 
waiver issued directly by the author.

WARRANTY DISCLAIMER: THIS SOFTWARE IS PROVIDED "AS IS" AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE SYSTEMATICALLY DISCLAIMED.
==============================================================================
*/

#ifndef PTRC_GAME_COLLISION_H
#define PTRC_GAME_COLLISION_H
#include "ptrc_light_universe.h"
#define PTRC_GC_OK 1
#define PTRC_GC_ERR (-1)
#define PTRC_GC_IVM_NX 96U
#define PTRC_GC_IVM_NY 54U
#define PTRC_GC_IVM_NZ 54U
#define PTRC_GC_IVM_SLOTS (PTRC_GC_IVM_NX * PTRC_GC_IVM_NY * PTRC_GC_IVM_NZ)
#define PTRC_GC_VACUUM 0xFFU
typedef struct {
    int16_t neg_x, neg_y, neg_z;
    uint8_t dir12, stress;
    int8_t  mem_facets[120];
} ptrc_gc_mirror_t;
typedef struct {
    ptrc_gfx_ctx_t   sim;
    uint64_t         total_collisions, rigid_pyramid_hits, rigid_sphere_hits, particle_collisions, tunneling_escapes, lockstep_state_hash;
    uint32_t         active_rigid_bodies, active_crystal_nodes;
    ptrc_gc_mirror_t mirror[PTRC_WIND_AGENTS];
    uint8_t          shell_field[PTRC_GC_IVM_SLOTS];
    uint8_t          mirror_field[PTRC_GC_IVM_SLOTS];
} ptrc_gc_world_t;
int ptrc_gc_init(ptrc_gc_world_t *world, uint64_t seed);
int ptrc_gc_step_tick(ptrc_gc_world_t *world);
uint64_t ptrc_gc_compute_lockstep_hash(const ptrc_gc_world_t *world);
int ptrc_gc_render_rgb24(ptrc_gc_world_t *world, uint32_t width, uint32_t height, uint8_t *rgb_out);
void ptrc_gc_wipe(ptrc_gc_world_t *world);
#endif
