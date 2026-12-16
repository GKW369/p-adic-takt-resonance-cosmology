/* 
* ==============================================================================
 * pTRC Framework - Discrete 1-Bit Integer Physics & Observer Windtunnel v4.6.0
 * Copyright (c) 2026 Kurt Guido Wirminghaus. All Rights Reserved.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Affero General Public License for more details.
 *
 * You should have received a copy of the GNU Affero General Public License
 * along with this program (see the LICENSE file in the root directory).
 * If not, see <https://gnu.org>.
 * ============================================================================== */

#ifndef PTRC_LIGHT_UNIVERSE_H
#define PTRC_LIGHT_UNIVERSE_H
#include <stdint.h>
#define PTRC_GFX_OK 1
#define PTRC_GFX_ERR (-1)
#define PTRC_RENDER_READY 1
#define PTRC_RENDER_WAIT 0
#define PTRC_RENDER_STALL (-2)
#define PTRC_GFX_PRIMORIAL_210 210U
#define PTRC_GFX_FACETS 144U
#define PTRC_GFX_MEM_FACETS 120U
#define PTRC_GFX_JUNCTIONS 24U
#define PTRC_GFX_SHELL_12 12U
#define PTRC_GFX_CLUSTER_13 13U
#define PTRC_GFX_PRIME_RINGS 16U
#define PTRC_GFX_TAKT_137 137U
#define PTRC_PYRAMID_ROT_CYCLE (PTRC_GFX_JUNCTIONS * PTRC_GFX_TAKT_137)
#define PTRC_MIN_ENGINES 1U
#define PTRC_MAX_ENGINES 8U
#define PTRC_DEFAULT_ENGINES 4U
#define PTRC_WIND_AGENTS 60000U
#define PTRC_OCCUPANCY_SLOTS 32768U
#define PTRC_OPTICS_OPAQUE 1U
#define PTRC_OPTICS_TRANSLUCENT 2U
#define PTRC_OPTICS_CRYSTALLINE 3U
#define PTRC_OPTICS_FIELD_COUPLED 0U
#define PTRC_PYRAMID_CENTER_X 640
#define PTRC_PYRAMID_CENTER_Z 420
#define PTRC_PYRAMID_HEIGHT 216
#define PTRC_PYRAMID_HALF_BASE 132
#define PTRC_SPHERE_CENTER_X 1420
#define PTRC_SPHERE_CENTER_Y 540
#define PTRC_SPHERE_CENTER_Z 660
#define PTRC_SPHERE_RADIUS 144
#define PTRC_TUNNEL_HALF_Z 1660
typedef struct { int16_t x, y, z, vx, vy, vz; uint8_t impulse, state_byte; } ptrc_wind_agent_t;
typedef struct {
    uint64_t takt_counter; uint32_t clock_phase_24, observer_sub_takt, pyramid_angle_idx, tunnel_geometry_mode;
    uint32_t cam_yaw_idx, cam_pitch_idx, active_load, assigned_engines, bound_clusters, gpu_int32_active;
    uint32_t render_interval_takts, last_render_takt, deflection_count, mirror_pulses; int32_t render_status;
    uint32_t prime_rings[PTRC_GFX_PRIME_RINGS]; int32_t sponge[PTRC_GFX_FACETS];
    uint8_t cell_impulse[PTRC_OCCUPANCY_SLOTS], cell_density[PTRC_OCCUPANCY_SLOTS], cell_cohesion[PTRC_OCCUPANCY_SLOTS]; int8_t cell_vx[PTRC_OCCUPANCY_SLOTS], cell_vy[PTRC_OCCUPANCY_SLOTS], cell_vz[PTRC_OCCUPANCY_SLOTS];
    ptrc_wind_agent_t agents[PTRC_WIND_AGENTS];
} ptrc_gfx_ctx_t;
int ptrc_gfx_init(ptrc_gfx_ctx_t *ctx, uint64_t seed);
int ptrc_gfx_step_takt(ptrc_gfx_ctx_t *ctx);
int ptrc_gfx_step_takt_adaptive(ptrc_gfx_ctx_t *ctx);
int ptrc_gfx_evaluate_observer_sync(ptrc_gfx_ctx_t *ctx);
int ptrc_gfx_render_observer_rgb24(ptrc_gfx_ctx_t *ctx, uint32_t width, uint32_t height, uint8_t *rgb_out);
void ptrc_gfx_wipe(ptrc_gfx_ctx_t *ctx);
#endif
