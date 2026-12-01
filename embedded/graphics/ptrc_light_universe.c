/* ==============================================================================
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

#define _GNU_SOURCE
#include "ptrc_light_universe.h"
#include <dlfcn.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int8_t dx;
    int8_t dy;
    int8_t dz;
} ptrc_dir3_t;

#define PTRC_MAX_ZBUF_PIXELS (3840U * 2160U)
static int16_t PTRC_STATIC_ZBUF[PTRC_MAX_ZBUF_PIXELS];

static const uint32_t PTRC_GFX_RINGS[PTRC_GFX_PRIME_RINGS] = {
    11U, 13U, 17U, 19U, 23U, 29U, 37U, 41U,
    43U, 47U, 53U, 59U, 61U, 67U, 71U, 73U
};

static const ptrc_dir3_t __attribute__((unused)) PTRC_SHELL_12_DIRS[PTRC_GFX_SHELL_12] = {
    { 1,  1, -1}, { 1, -1, -1}, {-1,  1, -1}, {-1, -1, -1},
    { 1,  1,  1}, { 1, -1,  1}, {-1,  1,  1}, {-1, -1,  1},
    { 2,  1, -1}, {-2, -1,  1}, {-1,  2,  1}, { 1, -2, -1}
};

static const ptrc_dir3_t PTRC_JUNCTION_DIRS_24[PTRC_GFX_JUNCTIONS] = {
    { 1,  1, -1}, { 1, -1, -1}, {-1,  1, -1}, {-1, -1, -1},
    { 1,  1,  1}, { 1, -1,  1}, {-1,  1,  1}, {-1, -1,  1},
    { 2,  1, -1}, { 2, -1, -1}, {-2,  1, -1}, {-2, -1, -1},
    {-1,  2,  1}, {-1,  2, -1}, {-1, -2,  1}, {-1, -2, -1},
    { 1, -1,  2}, {-1, -1,  2}, { 1, -1, -2}, {-1, -1, -2},
    { 2,  1,  1}, {-2, -1,  1}, { 1,  2,  1}, {-1, -2, -1}
};

static const int32_t PTRC_CLOCK24_U[PTRC_GFX_JUNCTIONS] = {
    1000,  966,  866,  707,  500,  259,
      -1, -259, -500, -707, -866, -966,
   -1000, -966, -866, -707, -500, -259,
       1,  259,  500,  707,  866,  966
};

static const int32_t PTRC_CLOCK24_V[PTRC_GFX_JUNCTIONS] = {
       1,  259,  500,  707,  866,  966,
    1000,  966,  866,  707,  500,  259,
      -1, -259, -500, -707, -866, -966,
   -1000, -966, -866, -707, -500, -259
};

static inline int32_t ptrc_z_no_zero(int32_t v) {
    return (v == 0) ? -1 : v;
}

static inline int32_t ptrc_z_sym_no_zero(int32_t v, uint32_t parity) {
    if (v != 0) return v;
    return ((parity & 1U) == 0U) ? 1 : -1;
}

static inline uint8_t ptrc_u8_no_zero(uint8_t v) {
    return (v == 0U) ? 0xFFU : v;
}

/* Strenger 53-Bit-Exakt-Ueberlaufschutz fuer GPU/OpenCL-Register (<= 9,007,199,254,740,991) */
#define PTRC_GPU_53BIT_MAX 0x1FFFFFFFFFFFFFULL
static inline uint64_t ptrc_guard_53bit(uint64_t v) {
    return (v <= PTRC_GPU_53BIT_MAX) ? v : ((v % 9699690ULL) + 1ULL);
}

static inline uint64_t ptrc_u64_no_zero(uint64_t v) {
    return (v == 0ULL) ? 1ULL : v;
}

static inline int32_t ptrc_abs32(int32_t x) {
    return (x < 0) ? -x : x;
}

static inline int32_t ptrc_plichta_move(int32_t pos, int32_t delta) {
    int32_t nxt = pos + delta;
    if (nxt == 0) {
        nxt = (delta >= 0) ? 1 : -1;
    }
    return nxt;
}

/* Prueft zur Laufzeit, ob OpenCL int32-GPU-ALUs auf dem System vorhanden sind (0 Floats) */
static uint32_t ptrc_probe_integer_gpu_hardware(void) {
    void *ocl_handle = dlopen("libOpenCL.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!ocl_handle) {
        ocl_handle = dlopen("libOpenCL.so", RTLD_LAZY | RTLD_LOCAL);
    }
    if (!ocl_handle) {
        return 0U;
    }
    typedef int32_t (*clGetPlatformIDs_fn)(uint32_t, void **, uint32_t *);
    clGetPlatformIDs_fn get_platforms = NULL;
    *(void **)(&get_platforms) = dlsym(ocl_handle, "clGetPlatformIDs");
    uint32_t num_platforms = 0U;
    uint32_t found = 0U;
    if (get_platforms && get_platforms(0U, NULL, &num_platforms) == 0 && num_platforms > 0U) {
        found = 1U;
    }
    dlclose(ocl_handle);
    return found;
}

static inline void ptrc_get_smooth_rotation(uint32_t angle_step, int32_t *rot_u, int32_t *rot_v) {
    uint32_t step = angle_step % PTRC_PYRAMID_ROT_CYCLE;
    uint32_t phase = (step / PTRC_GFX_TAKT_137) % PTRC_GFX_JUNCTIONS;
    uint32_t next_phase = (phase + 1U) % PTRC_GFX_JUNCTIONS;
    int32_t sub = (int32_t)(step % PTRC_GFX_TAKT_137);
    int32_t inv_sub = (int32_t)PTRC_GFX_TAKT_137 - sub;

    *rot_u = (PTRC_CLOCK24_U[phase] * inv_sub + PTRC_CLOCK24_U[next_phase] * sub) / (int32_t)PTRC_GFX_TAKT_137;
    *rot_v = (PTRC_CLOCK24_V[phase] * inv_sub + PTRC_CLOCK24_V[next_phase] * sub) / (int32_t)PTRC_GFX_TAKT_137;
}

static inline uint32_t ptrc_fcc_slot_hash(int32_t x, int32_t y, int32_t z) {
    uint32_t qx = (uint32_t)((x + 1024) / 4);
    uint32_t qy = (uint32_t)((y + 1024) / 4);
    uint32_t qz = (uint32_t)((z + 1024) / 4);
    uint32_t h = (qx * 73856093U) ^ (qy * 19349663U) ^ (qz * 83492791U);
    return h & (PTRC_OCCUPANCY_SLOTS - 1U);
}

static inline uint8_t ptrc_encode_1byte_cascade(
    uint8_t cohesion_anchor,
    uint8_t optics_mode,
    uint8_t wavelength_id
) {
    uint8_t wl = (uint8_t)(((wavelength_id - 1U) & 30U) + 1U);
    uint8_t opt = (uint8_t)(optics_mode & 3U);
    uint8_t anc = (uint8_t)(cohesion_anchor & 1U);
    return ptrc_u8_no_zero((uint8_t)((anc << 7U) | (opt << 5U) | wl));
}

static void ptrc_get_pyramid_dual_axes(uint32_t angle_idx, int32_t *rot_u, int32_t *rot_v, int32_t *tilt_u, int32_t *tilt_v) {
    uint32_t norm_idx = angle_idx % PTRC_PYRAMID_ROT_CYCLE;
    uint32_t rev_idx = (PTRC_PYRAMID_ROT_CYCLE - norm_idx) % PTRC_PYRAMID_ROT_CYCLE;

    /* 1. Propeller-Hauptachse nahe der Waagerechten (volle 360-Grad-Rotor-Drehung) */
    ptrc_get_smooth_rotation(rev_idx, tilt_u, tilt_v);

    /* 2. Sanfter, formtreuer Anstellwinkel der Rotorachse (~18 Grad +/- 6 Grad, 0 Sprung) */
    uint32_t pitch_idx = (norm_idx + (PTRC_PYRAMID_ROT_CYCLE >> 2U)) % PTRC_PYRAMID_ROT_CYCLE;
    int32_t raw_pu = 1024, raw_pv = 0;
    ptrc_get_smooth_rotation(pitch_idx, &raw_pu, &raw_pv);
    int32_t mod_u = 1018 + ((raw_pu - 1024) >> 7);
    int32_t mod_v = raw_pv >> 3;
    *rot_u = (316 * mod_u - 974 * mod_v) >> 10;
    *rot_v = (316 * mod_v + 974 * mod_u) >> 10;
}

static int ptrc_point_in_square_pyramid(int32_t px,int32_t py,int32_t pz,int32_t rot_u,int32_t rot_v,int32_t tilt_u,int32_t tilt_v){int32_t dx=px-PTRC_PYRAMID_CENTER_X,dy=py,dz=pz-PTRC_PYRAMID_CENTER_Z;if(ptrc_abs32(dx)>350||ptrc_abs32(dy)>350||ptrc_abs32(dz)>350)return 0;int32_t ty=(dy*tilt_u-dz*tilt_v)>>10,tz=(dy*tilt_v+dz*tilt_u)>>10,lx=(dx*rot_u-tz*rot_v)>>10,lz=(dx*rot_v+tz*rot_u)>>10,hh=PTRC_PYRAMID_HEIGHT>>1;if(ty<-hh||ty>hh)return 0;int32_t aw=((ty+hh)*PTRC_PYRAMID_HALF_BASE)/PTRC_PYRAMID_HEIGHT;return(ptrc_abs32(lx)<=aw&&ptrc_abs32(lz)<=aw)?1:0;}

static inline int ptrc_point_in_winglet_airfoil(int32_t x, int32_t y, int32_t z) {
    /* Hauptfluegel Z in [-220..+120], Winglet knickt exakt bei Z=+120 nach oben (-Y) bis Z=+195 ab */
    if (z < -220 || z > 195) return 0;
    int32_t wdz = (z > 120) ? (z - 120) : 0;
    /* Elliptische Vorder- & Hinterkante laufen am Winglet-Ende (Z=195) sauber zusammen */
    int32_t span_t = (z + 220); /* 0..415 */
    int32_t x_lead = -340 + ((span_t * 2) / 3) + wdz;
    int32_t chord = 540 - span_t - (wdz << 1);
    if (chord < 55) chord = 55;
    int32_t dx = x - x_lead;
    if (dx < 0 || dx > chord) return 0;

    /* Anstellwinkel (Nase Y=-40, Hinterkante Y=+55) + 60-Grad-Winglet nach oben (-Y) */
    int32_t y_camber = -40 + ((dx * 95) / chord) - ((wdz * 11) >> 2);
    int32_t t_nose = chord >> 2;
    int32_t ht = (dx < t_nose) ? (5 + ((dx * 24) / t_nose)) : (29 - (((dx - t_nose) * 26) / (chord - t_nose)));
    if (wdz > 0) ht = (ht >> 1) + 2;
    if (ht < 3) ht = 3;
    return (y >= (y_camber - ht) && y <= (y_camber + (ht >> 2))) ? 1 : 0;
}

static inline int ptrc_point_in_crystal_sphere(int32_t px, int32_t py, int32_t pz) {
    int32_t dx = px - PTRC_SPHERE_CENTER_X;
    int32_t dy = py - PTRC_SPHERE_CENTER_Y;
    int32_t dz = pz - PTRC_SPHERE_CENTER_Z;
    if (ptrc_abs32(dx) > PTRC_SPHERE_RADIUS ||
        ptrc_abs32(dy) > PTRC_SPHERE_RADIUS ||
        ptrc_abs32(dz) > PTRC_SPHERE_RADIUS) {
        return 0;
    }
    int32_t q = dx * dx + dy * dy + dz * dz;
    return (q <= (PTRC_SPHERE_RADIUS * PTRC_SPHERE_RADIUS)) ? 1 : 0;
}

int ptrc_gfx_init(ptrc_gfx_ctx_t *ctx, uint64_t seed) {
    if (!ctx) return PTRC_GFX_ERR;

    uint64_t rng = ptrc_u64_no_zero(seed ^ 614889782588491410ULL);

    for (uint32_t r = 0U; r < PTRC_GFX_PRIME_RINGS; r++) {
        ctx->prime_rings[r] = PTRC_GFX_RINGS[r];
    }

    for (uint32_t f = 0U; f < PTRC_GFX_FACETS; f++) {
        rng = ptrc_u64_no_zero((rng * 137ULL + (uint64_t)(f + 1U) * 211ULL) ^ (rng >> 13U));
        int32_t raw = (int32_t)(rng % PTRC_GFX_PRIMORIAL_210) - 105;
        ctx->sponge[f] = ptrc_z_no_zero(raw);
    }

    for (uint32_t s = 0U; s < PTRC_OCCUPANCY_SLOTS; s++) {
        ctx->cell_impulse[s] = 1U;
        ctx->cell_density[s] = 1U;
        ctx->cell_cohesion[s] = 1U;
    }

    for (uint32_t a = 0U; a < PTRC_WIND_AGENTS; a++) {
        uint64_t rx_u = ptrc_u64_no_zero((rng ^ ((uint64_t)a * 11400714819323198485ULL)) * 2862933555777941757ULL + 3037000493ULL);
        uint64_t ry_u = ptrc_u64_no_zero((rx_u ^ ((uint64_t)a * 3202034522624059733ULL)) * 3935559000370003845ULL + 2691343689449507681ULL);
        uint64_t rz_u = ptrc_u64_no_zero((ry_u ^ ((uint64_t)a * 6364136223846793005ULL)) * 1442695040888963407ULL + 1013904223ULL);
        rng = rz_u;
        uint32_t x = 1U + (uint32_t)((rx_u >> 16U) % 1920ULL);
        uint32_t y = 1U + (uint32_t)((ry_u >> 16U) % 1080ULL);
        uint32_t z = 1U + (uint32_t)((rz_u >> 16U) % 1080ULL);
        if (((x + y + z) & 1U) != 0U) x = (x < 1920U) ? (x + 1U) : (x - 1U);
        ctx->agents[a] = (ptrc_wind_agent_t){(int16_t)x, (int16_t)y, (int16_t)z, 1, (int16_t)((a & 1U) ? -1 : 1), (int16_t)(((a >> 1U) & 1U) ? -1 : 1), ptrc_encode_1byte_cascade(0U, PTRC_OPTICS_TRANSLUCENT, (uint8_t)((a % 7U) + 1U)), (uint8_t)(64U + (a % 160U))};
    }
    ctx->takt_counter = 1ULL;
    ctx->clock_phase_24 = 1U;
    ctx->observer_sub_takt = 1U;
    ctx->pyramid_angle_idx = 0U;
    ctx->tunnel_geometry_mode = 0U;
    ctx->cam_yaw_idx = 0U;
    ctx->cam_pitch_idx = 0U;
    ctx->active_load = 1024U;
    ctx->assigned_engines = PTRC_DEFAULT_ENGINES;
    ctx->bound_clusters = 1U;
    ctx->gpu_int32_active = ptrc_probe_integer_gpu_hardware();
    ctx->render_interval_takts = PTRC_GFX_TAKT_137;
    ctx->last_render_takt = 1U;
    ctx->deflection_count = 1U;
    ctx->mirror_pulses = 1U;
    ctx->render_status = PTRC_RENDER_READY;
    return PTRC_GFX_OK;
}

typedef struct {
    ptrc_gfx_ctx_t *ctx;
    uint32_t start_idx;
    uint32_t end_idx;
    int32_t  rot_u;
    int32_t  rot_v;
    int32_t         tilt_u;
    int32_t         tilt_v;
    uint32_t p_ring;
    uint32_t collisions_out;
    uint32_t obstacle_hits_out;
    uint32_t bound_out;
} ptrc_worker_args_t;

static uint16_t g_press_grid[32][18][16];
static inline uint64_t ptrc_dish_sqrt(uint64_t n){uint64_t x=n,y=(x+1ULL)>>1;while(y<x){x=y;y=(x+n/x)>>1;}return x;}
static inline int ptrc_in_sphere_with_cone(int32_t x,int32_t y,int32_t z,int32_t cx,int32_t cy,int32_t cz,int32_t r,int32_t ru,int32_t rv,int32_t pad){int32_t dx=x-cx,dy=y-cy,dz=z-cz,ro=r+pad;int64_t q=(int64_t)dx*dx+(int64_t)dy*dy+(int64_t)dz*dz;if(q>(int64_t)ro*ro)return 0;int32_t lx=(dx*ru+dz*rv)>>10,lz=(-dx*rv+dz*ru)>>10;int64_t prj=(int64_t)lx*(-55LL)+(int64_t)dy*(-22LL)+(int64_t)lz*(-80LL);if(prj>0LL&&prj*prj>8911LL*q){int64_t da=prj/100LL,p2=q-da*da,pp=(p2>0LL)?(int64_t)ptrc_dish_sqrt((uint64_t)p2):0LL,mp=((int64_t)r*33LL)/100LL,dr=((int64_t)r*944LL)/1000LL,dt=((int64_t)r*740LL)/1000LL,dc=dr-((mp-pp)*(dr-dt))/(mp?mp:1LL);int64_t cr=ptrc_dish_sqrt((uint64_t)(dc*dc+p2))+(int64_t)pad;return(q<=cr*cr)?1:0;}return 1;}
static inline int ptrc_in_concave_dish(int32_t dx,int32_t dy,int32_t dz,int32_t r){int64_t proj=(int64_t)dx*(-75LL)+(int64_t)dy*(-35LL)+(int64_t)dz*(-56LL);if(proj<=0LL)return 0;int64_t d2=(int64_t)dx*dx+(int64_t)dy*dy+(int64_t)dz*dz;if(proj*proj<=8911LL*d2)return 0;int64_t rd=(int64_t)ptrc_dish_sqrt((uint64_t)d2),rh=r,da=proj/100LL,p2=d2-da*da,pp=(p2>0LL)?(int64_t)ptrc_dish_sqrt((uint64_t)p2):0LL,mp=(r*56LL)/100LL;if(mp<1LL)mp=1LL;return rd>(rh-((mp-pp)*(r*10LL))/(100LL*mp))?1:0;}
static void ptrc_process_agent_range(ptrc_worker_args_t *w) {
    ptrc_gfx_ctx_t *ctx = w->ctx;
    uint32_t collisions = 0U;
    uint32_t obstacle_hits = 0U;
    uint32_t bound_cnt = 0U;
    uint32_t phase_24 = ctx->clock_phase_24;
    uint8_t local_impulse[PTRC_OCCUPANCY_SLOTS];
    uint8_t local_density[PTRC_OCCUPANCY_SLOTS];
    uint8_t local_cohesion[PTRC_OCCUPANCY_SLOTS];
    int8_t  local_vx[PTRC_OCCUPANCY_SLOTS];
    int8_t  local_vy[PTRC_OCCUPANCY_SLOTS];
    int8_t  local_vz[PTRC_OCCUPANCY_SLOTS];
    for (uint32_t s = 0U; s < PTRC_OCCUPANCY_SLOTS; s++) {
        local_impulse[s] = 1U;
        local_density[s] = 1U;
        local_cohesion[s] = 1U;
        local_vx[s] = 1;
        local_vy[s] = 1;
        local_vz[s] = 1;
    }

    for (uint32_t a = w->start_idx; a < w->end_idx; a++) {
        ptrc_wind_agent_t *ag = &ctx->agents[a];
        uint32_t sym_bit = a + (uint32_t)ctx->takt_counter;
        if (ag->impulse == 0U) continue;
        uint32_t is_cohesive = (uint32_t)((ag->state_byte >> 7U) & 1U);
        if (is_cohesive != 0U) {
            bound_cnt++;
        }

        /* Luft-Spezies nach realer Zusammensetzung: 78% N2, 21% O2, 1% Edelgase & Spurengase (H2O-Dipol) */
        uint32_t spec_mod = a % 100U;
        uint32_t is_noble_trace = (spec_mod == 0U) ? 1U : 0U;
        uint32_t is_o2 = (!is_noble_trace && spec_mod <= 21U) ? 1U : 0U; (void)is_o2;

        /* Quantisierte Schwerkraft-Schichtung fuer schwerere O2- & Edelgas-Cluster im 24er-Takt */
        int32_t eff_vy = 0;
        int32_t eff_vz = 0;
        if (is_noble_trace != 0U && ((phase_24 + a) % 12U) == 0U) eff_vy = 1;
        

        /* Geordnete Korkenzieher-Wirbelschleppe (Wingtip Vortex) vom abgeknickten Winglet bis zum Kanalende */
        if (ctx->tunnel_geometry_mode == 1U) {
            int32_t ax = (int32_t)ag->x, ay = (int32_t)ag->y, az = (int32_t)ag->z;
            if (ax >= -340 && ax <= 240 && az >= -220 && az <= 140) {
                int32_t span_t = az + 220;
                int32_t x_l = -340 + ((span_t * 2) / 3);
                int32_t ch = 540 - span_t;
                if (ch < 60) ch = 60;
                int32_t dx_w = ax - x_l;
                if (dx_w >= 0 && dx_w <= ch) {
                    int32_t y_surf = -40 + ((dx_w * 95) / ch);
                    /* Coanda-Sog ueber dem Fluegel (zieht Luft eng an die Oberseite + leicht nach innen) */
                    if (ay >= (y_surf - 75) && ay < y_surf) {
                        eff_vy = 1;
                        eff_vz = -1;
                        ag->state_byte = ptrc_encode_1byte_cascade(1U, PTRC_OPTICS_FIELD_COUPLED, 28U);
                    } else if (ay > y_surf && ay <= (y_surf + 65)) {
                        /* Ueberdruck unter dem Fluegel drueckt Luft nach aussen (+Z) zum Winglet -> fuettert Vortex! */
                        eff_vy = 1;
                        eff_vz = 1;
                        ag->state_byte = ptrc_encode_1byte_cascade(1U, PTRC_OPTICS_FIELD_COUPLED, 26U);
                    }
                }
            }
            if ((((ag->state_byte >> 5U) & 3U) != PTRC_OPTICS_TRANSLUCENT) && ax >= -120 && az >= 80) {
                int32_t vy_c = ay + 150;
                int32_t vz_c = az - 165;
                if ((vy_c * vy_c + vz_c * vz_c) <= 13000) {
                    eff_vy = (vz_c >= 0) ? -1 : 1;
                    eff_vz = (vy_c >= 0) ? 1 : -1;
                    ag->vy = (int16_t)eff_vy;
                    ag->vz = (int16_t)eff_vz;
                }
            }
        }

        /* Quantisierte Schwerkraft-Schichtung fuer schwerere O2- & Edelgas-Cluster im 24er-Takt */
        eff_vy = (int32_t)ag->vy;
        eff_vz = (int32_t)ag->vz;
        if (is_noble_trace != 0U && ((phase_24 + a) % 12U) == 0U) eff_vy = 1;
        

        /* Geordnete Korkenzieher-Wirbelschleppe (Wingtip Vortex) vom abgeknickten Winglet bis zum Kanalende */
        if (ctx->tunnel_geometry_mode == 1U && (((ag->state_byte >> 5U) & 3U) != PTRC_OPTICS_TRANSLUCENT)) {
            /* Nur bereits am Fluegel/Winglet gestreute Teilchen unterliegen der Wirbel-Scherung (keine Initialzuendung!) */
            int32_t vy_c = (int32_t)ag->y + 135;
            int32_t vz_c = (int32_t)ag->z - 155;
            if ((vy_c * vy_c + vz_c * vz_c) <= 11000) {
                eff_vy = (vz_c >= 0) ? -1 : 1;
                eff_vz = (vy_c >= 0) ? 1 : -1;
                ag->vy = (int16_t)eff_vy;
                ag->vz = (int16_t)eff_vz;
            }
        }

        if(((ag->state_byte>>5U)&3U)==PTRC_OPTICS_TRANSLUCENT){uint8_t dec=(uint8_t)(ag->state_byte&0x1FU);ag->state_byte=(dec>2U)?ptrc_encode_1byte_cascade(1U,PTRC_OPTICS_TRANSLUCENT,(uint8_t)(dec-1U)):ptrc_encode_1byte_cascade(1U,PTRC_OPTICS_TRANSLUCENT,10U);}
        int32_t step_x = (ag->vx > 0) ? 3 : (int32_t)ag->vx;
        int32_t nx = ptrc_plichta_move((int32_t)ag->x, step_x);
        int32_t q_y = (int32_t)((a % 9U) + 5U);
        int32_t q_z = (int32_t)(((a >> 3U) % 11U) + 6U);
        int32_t fib_wy = 0, fib_wz = 0, wake_active = 0;
        /* Grenzschicht-Scherung & Rollwelle ueber die Kugel (insb. 3., 4. und 5. Groessenordnung) */
        if (ctx->tunnel_geometry_mode == 2U || ctx->tunnel_geometry_mode == 0U) {
            int32_t s_ox = (ctx->tunnel_geometry_mode == 2U) ? 640 : PTRC_SPHERE_CENTER_X;
            int32_t s_oy = (ctx->tunnel_geometry_mode == 2U) ? 540 : PTRC_SPHERE_CENTER_Y;
            int32_t s_oz = (ctx->tunnel_geometry_mode == 2U) ? 420 : PTRC_SPHERE_CENTER_Z;
            int64_t s_rad = (ctx->tunnel_geometry_mode == 2U) ? 215LL : 165LL;
            int64_t gdx = (int64_t)ag->x - (int64_t)s_ox;
            int64_t gdy = (int64_t)ag->y - (int64_t)s_oy;
            int64_t gdz = (int64_t)ag->z - (int64_t)s_oz;
            int64_t gd2 = gdx * gdx + gdy * gdy + gdz * gdz;
            int64_t outer_r = s_rad + 95LL;
            if (gd2 > s_rad * s_rad && gd2 <= outer_r * outer_r) {
                uint8_t ord_g = (uint8_t)(ag->state_byte & 7U);
                uint32_t hg = (a * 2654435761U) ^ ((uint32_t)ctx->takt_counter * 1597334677U);
                int64_t inner_r = s_rad + 42LL;
                if (gd2 <= inner_r * inner_r) {
                    step_x = 1;
                    if (ord_g >= 2U) {
                                                ag->state_byte = (uint8_t)((ag->state_byte & 0x9FU) | (PTRC_OPTICS_CRYSTALLINE << 5U));
                    }
                } else {
                    step_x = ptrc_abs32(step_x) + 1;
                }
                int32_t roll_dir = (gdx >= 0) ? -1 : 1;
                int32_t wave_osc = (((uint32_t)ctx->takt_counter / 4U + (uint32_t)(gdx / 28LL)) & 1U) ? 1 : -1;
                if ((hg & 1U) == 0U) {
                    fib_wy += roll_dir * ((gdy > 12) ? 1 : ((gdy < -12) ? -1 : 0)) + wave_osc;
                    fib_wz += roll_dir * ((gdz > 12) ? 1 : ((gdz < -12) ? -1 : 0));
                    wake_active = 1;
                }
            }
        }
        if (((ag->state_byte >> 5U) & 3U) == PTRC_OPTICS_CRYSTALLINE) {
            int32_t v_ox = (ctx->tunnel_geometry_mode == 2U) ? 640 : ((ctx->tunnel_geometry_mode == 0U && ag->x > 50) ? PTRC_SPHERE_CENTER_X : PTRC_PYRAMID_CENTER_X);
            int32_t v_oy = (ctx->tunnel_geometry_mode == 2U) ? 540 : ((ctx->tunnel_geometry_mode == 0U && ag->x > 50) ? PTRC_SPHERE_CENTER_Y : 0);
            int32_t v_oz = (ctx->tunnel_geometry_mode == 2U) ? 420 : ((ctx->tunnel_geometry_mode == 0U && ag->x > 50) ? PTRC_SPHERE_CENTER_Z : 0);
            int32_t dy_v = (int32_t)ag->y - v_oy;
            int32_t dz_v = (int32_t)ag->z - v_oz;
            if (ag->x > v_ox) {
                wake_active = 1;
                int32_t dx_w = (int32_t)ag->x - v_ox;
                uint32_t h = (a * 2654435761U) ^ ((uint32_t)ctx->takt_counter * 2246822519U);
                int32_t diff_y = ((h & 3U) == 0U) ? 1 : (((h & 3U) == 1U) ? -1 : 0);
                int32_t diff_z = (((h >> 2U) & 3U) == 0U) ? 1 : ((((h >> 2U) & 3U) == 1U) ? -1 : 0);
                if (dx_w < 310) {
                    int32_t pull_y = (ptrc_abs32(dy_v) > 8 && (((h >> 4U) % 2U) == 0U)) ? ((dy_v > 0) ? -2 : 2) : 0;
                    int32_t pull_z = (ptrc_abs32(dz_v) > 8 && (((h >> 6U) % 2U) == 0U)) ? ((dz_v > 0) ? -2 : 2) : 0;
                    fib_wy = pull_y + diff_y;
                    fib_wz = pull_z + diff_z;
                    step_x = (dx_w < 190) ? 1 : 2;
                } else {
                    int32_t wide_y = (((h >> 8U) & 7U) == 0U) ? 2 : ((((h >> 8U) & 7U) == 1U) ? -2 : diff_y);
                    int32_t wide_z = (((h >> 11U) & 7U) == 0U) ? 2 : ((((h >> 11U) & 7U) == 1U) ? -2 : diff_z);
                    fib_wy = wide_y + ((((uint32_t)ctx->takt_counter + a) % 13U == 0U) ? 1 : 0);
                    fib_wz = wide_z;
                    step_x = 3;
                }
            } else if (ag->x <= v_ox && (ptrc_abs32(dy_v) > 180 || ptrc_abs32(dz_v) > 180)) {
                step_x = ptrc_abs32(step_x) + 1;
            }
        }
        int32_t step_y = wake_active ? fib_wy : ((((uint32_t)ctx->takt_counter + a) % (uint32_t)q_y == 0U) ? (int32_t)ag->vy : 0);
        int32_t step_z = wake_active ? fib_wz : ((((uint32_t)ctx->takt_counter + (a >> 1U)) % (uint32_t)q_z == 0U) ? (int32_t)ag->vz : 0);
        int32_t ny = (step_y != 0) ? ptrc_plichta_move((int32_t)ag->y, step_y) : (int32_t)ag->y;
        int32_t nz = (step_z != 0) ? ptrc_plichta_move((int32_t)ag->z, step_z) : (int32_t)ag->z;

        if (0 && ctx->tunnel_geometry_mode == 2U && nx > -260 && (((ag->state_byte >> 5U) & 3U) != PTRC_OPTICS_TRANSLUCENT) && (((a + (uint32_t)ctx->takt_counter) & 15U) == 0U) && ((ny * ny + nz * nz) < (245 * 245))) {
            collisions++;
            if (((ag->state_byte >> 5U) & 3U) != PTRC_OPTICS_FIELD_COUPLED) ag->state_byte = ptrc_encode_1byte_cascade(1U, (((ag->state_byte >> 5U) & 3U) == PTRC_OPTICS_FIELD_COUPLED) ? PTRC_OPTICS_FIELD_COUPLED : PTRC_OPTICS_TRANSLUCENT, 18U);
        }
        
        
        if (nx > 1920) { ag->impulse = 0U; continue; }
        if (nx < 1) { nx = 1; ag->vx = 1; }
        if (ny > 1080) { ny = 1080; ag->vy = -1; collisions++; }
        else if (ny < 1) { ny = 1; ag->vy = 1; collisions++; }
        if (nz > 1080) { nz = 1080; ag->vz = -1; collisions++; }
        else if (nz < 1) { nz = 1; ag->vz = 1; collisions++; }

        if ((ctx->tunnel_geometry_mode == 0U && ptrc_point_in_square_pyramid(nx, ny, nz, w->rot_u, w->rot_v, w->tilt_u, w->tilt_v)) || (ctx->tunnel_geometry_mode == 1U && ptrc_point_in_winglet_airfoil(nx, ny, nz))) {
            obstacle_hits++;
            collisions++;
            uint32_t facet_144 = (a + (ctx->pyramid_angle_idx / 137U) * 6U + phase_24) % PTRC_GFX_FACETS;
            int32_t aniso_bias = (ctx->sponge[facet_144] >= 0) ? 1 : -1; (void)aniso_bias;
            uint32_t j_dir = (facet_144 + (uint32_t)ctx->takt_counter) % PTRC_GFX_JUNCTIONS;
            int32_t jy = (int32_t)PTRC_JUNCTION_DIRS_24[j_dir].dy;
            int32_t jz = (int32_t)PTRC_JUNCTION_DIRS_24[j_dir].dz;

            ag->vx = (nx <= (PTRC_PYRAMID_CENTER_X + 60)) ? -10 : 1;
            ag->vy = ptrc_z_sym_no_zero(jy + ((ny >= 0) ? 1 : -1) + aniso_bias, sym_bit);
            ag->vz = ptrc_z_sym_no_zero(jz + ((nz >= 0) ? 1 : -1) - aniso_bias, sym_bit >> 1U);
            nx = ptrc_plichta_move((int32_t)ag->x, (int32_t)ag->vx);
            ny = ptrc_plichta_move((int32_t)ag->y, (int32_t)ag->vy);
            nz = ptrc_plichta_move((int32_t)ag->z, (int32_t)ag->vz);
            ag->state_byte = ptrc_encode_1byte_cascade(1U, PTRC_OPTICS_FIELD_COUPLED, (uint8_t)(24U + (a % 7U)));
        } else if (ctx->tunnel_geometry_mode == 2U && ptrc_in_sphere_with_cone(nx,ny,nz,640,540,420,215,w->rot_u,w->rot_v,16)) {
            obstacle_hits++; collisions++;
            uint32_t facet_144 = (a * 3U + phase_24) % PTRC_GFX_FACETS;
            int32_t aniso_bias = (ctx->sponge[facet_144] >= 0) ? 1 : -1; (void)aniso_bias;
            ag->vx = (nx <= 610) ? -2 : 2;
            ag->vy = (int16_t)((ny > 560) ? 2 : ((ny < 520) ? -2 : (((a & 1U) == 0U) ? 1 : -1)));
            ag->vz = (int16_t)((nz > 440) ? 2 : ((nz < 400) ? -2 : (((a & 2U) == 0U) ? 1 : -1)));
            nx = ptrc_plichta_move((int32_t)ag->x, (int32_t)ag->vx);
            ny = ptrc_plichta_move((int32_t)ag->y, (int32_t)ag->vy);
            nz = ptrc_plichta_move((int32_t)ag->z, (int32_t)ag->vz);
            ag->state_byte = ptrc_encode_1byte_cascade(1U, PTRC_OPTICS_FIELD_COUPLED, (uint8_t)(26U + (a % 5U)));
        } else if (ctx->tunnel_geometry_mode == 0U && ptrc_point_in_crystal_sphere(nx, ny, nz)) {
            obstacle_hits++;
            collisions++;
            uint32_t facet_144 = (a * 3U + phase_24) % PTRC_GFX_FACETS;
            int32_t aniso_bias = (ctx->sponge[facet_144] >= 0) ? 1 : -1; (void)aniso_bias;
            int32_t sdy = ny - PTRC_SPHERE_CENTER_Y;
            int32_t sdz = nz - PTRC_SPHERE_CENTER_Z; (void)sdy; (void)sdz;
            ag->vx = (nx <= (PTRC_SPHERE_CENTER_X - 40)) ? -8 : 2;
            ag->vy = (int16_t)(((ny - PTRC_SPHERE_CENTER_Y) >= 0) ? 3 : -3);
            ag->vz = (int16_t)(((nz - PTRC_SPHERE_CENTER_Z) >= 0) ? 2 : -2);
            nx = ptrc_plichta_move((int32_t)ag->x, (int32_t)ag->vx);
            ny = ptrc_plichta_move((int32_t)ag->y, (int32_t)ag->vy);
            nz = ptrc_plichta_move((int32_t)ag->z, (int32_t)ag->vz);
            ag->state_byte = ptrc_encode_1byte_cascade(1U, PTRC_OPTICS_FIELD_COUPLED, (uint8_t)(25U + (a % 6U)));
        } else {
            uint32_t slot = ptrc_fcc_slot_hash(nx, ny, nz);
            uint8_t occ_imp = local_impulse[slot];
            uint8_t dens = local_density[slot];
            uint8_t slot_coh = local_cohesion[slot];
            if (dens < 250U) local_density[slot] = (uint8_t)(dens + 1U);
            if (is_cohesive != 0U && slot_coh < 250U) local_cohesion[slot] = (uint8_t)(slot_coh + 1U);

            if (occ_imp == 1U && (((a + (uint32_t)ctx->takt_counter) & 7U) != 0U)) {
                local_impulse[slot] = ag->impulse;
                local_vx[slot] = (int8_t)ag->vx;
                local_vy[slot] = (int8_t)ag->vy;
                local_vz[slot] = (int8_t)ag->vz;
                if (ag->vx < 0 && ((phase_24 + a) & 3U) == 0U) ag->vx = 1;
                
            } else {
                collisions++; nx = (int32_t)ag->x; ny = (int32_t)ag->y; nz = (int32_t)ag->z;
                if (((ag->state_byte >> 5U) & 3U) == PTRC_OPTICS_TRANSLUCENT && (((a + (uint32_t)ctx->takt_counter) & 15U) == 0U)) if (((ag->state_byte >> 5U) & 3U) != PTRC_OPTICS_FIELD_COUPLED) ag->state_byte = ptrc_encode_1byte_cascade(0U, (((ag->state_byte >> 5U) & 3U) == PTRC_OPTICS_FIELD_COUPLED) ? PTRC_OPTICS_FIELD_COUPLED : PTRC_OPTICS_TRANSLUCENT, (uint8_t)((a % 7U) + 1U));
                /* Elastischer 3D-Impulsuebertrag (Einfallswinkel = Ausfallswinkel + 144-Facetten-Streuung) */
                int32_t p_vx = (int32_t)local_vx[slot];
                int32_t p_vy = (int32_t)local_vy[slot];
                int32_t p_vz = (int32_t)local_vz[slot];
                local_vx[slot] = (int8_t)ag->vx;
                local_vy[slot] = (int8_t)ag->vy;
                local_vz[slot] = (int8_t)ag->vz;

                if ((is_cohesive != 0U || slot_coh >= 2U) && dens >= 3U) {
                    ag->vx = (int16_t)((p_vx >= 0) ? 1 : -1);
                    ag->vy = (int16_t)((p_vy >= 0) ? 1 : -1);
                    ag->vz = (int16_t)((p_vz >= 0) ? 1 : -1);
                    uint8_t cur_opt=(uint8_t)((ag->state_byte>>5U)&3U); if(cur_opt==1U) if (((ag->state_byte >> 5U) & 3U) != PTRC_OPTICS_FIELD_COUPLED) ag->state_byte=ptrc_encode_1byte_cascade(1U,PTRC_OPTICS_TRANSLUCENT,19U);
                } else {
                    uint32_t facet_144 = (slot + occ_imp + phase_24) % PTRC_GFX_FACETS;
                    uint32_t alt_dir = (facet_144 + (uint32_t)ptrc_abs32(ctx->sponge[facet_144])) % PTRC_GFX_JUNCTIONS;
                    int32_t refl_x = (p_vx != (int32_t)ag->vx) ? p_vx : ((int32_t)ag->vx + (int32_t)PTRC_JUNCTION_DIRS_24[alt_dir].dx);
                    int32_t refl_y = (p_vy != (int32_t)ag->vy) ? p_vy : ((int32_t)ag->vy + (int32_t)PTRC_JUNCTION_DIRS_24[alt_dir].dy);
                    int32_t refl_z = (p_vz != (int32_t)ag->vz) ? p_vz : ((int32_t)ag->vz + (int32_t)PTRC_JUNCTION_DIRS_24[alt_dir].dz);
                    uint8_t c_opt=(uint8_t)((ag->state_byte>>5U)&3U); ag->vx=(int16_t)((c_opt==1U||((phase_24+a)&1U)==0U)?1:((ptrc_z_sym_no_zero(refl_x,sym_bit)>=0)?1:-1));
                    ag->vy = (int16_t)((ptrc_z_sym_no_zero(refl_y, sym_bit >> 1U) >= 0) ? 1 : -1);
                    ag->vz = (int16_t)((ptrc_z_sym_no_zero(refl_z, sym_bit >> 2U) >= 0) ? 1 : -1);
                }
                if (ag->impulse > occ_imp) local_impulse[slot] = ag->impulse;
            }
        }

        if (nx > 1920) { ag->impulse = 0U; continue; }
        if (nx < 1) { nx = 1; ag->vx = 1; }
        if (ny > 1080) { ny = 1080; ag->vy = -1; collisions++; }
        else if (ny < 1) { ny = 1; ag->vy = 1; collisions++; }
        if (nz > 1080) { nz = 1080; ag->vz = -1; collisions++; }
        else if (nz < 1) { nz = 1; ag->vz = 1; collisions++; }
        if (ag->vx == 0) ag->vx = 1;
        ag->vy = (ag->vy >= 0) ? 1 : -1;
        ag->vz = (ag->vz >= 0) ? 1 : -1;
        /* Zero-Overhead (-1)-Raum-Spiegelung direkt im CPU-Register beim Speichern */
        int32_t neg_x = -nx, neg_y = -ny, neg_z = -nz;
        uint32_t mirror_ok = (uint32_t)(((nx + neg_x) | (ny + neg_y) | (nz + neg_z)) == 0 && nx >= 1 && ny >= 1 && nz >= 1);
        if (!mirror_ok) collisions++;
        ag->x = (int16_t)nx;
        ag->y = (int16_t)ny;
        ag->z = (int16_t)nz;
    }

    w->collisions_out = collisions;
    w->obstacle_hits_out = obstacle_hits;
    w->bound_out = bound_cnt;
}

static void *ptrc_worker_thread_entry(void *arg) {
    ptrc_process_agent_range((ptrc_worker_args_t *)arg);
    return NULL;
}

static uint32_t ptrc_compute_required_engines(uint32_t load, uint32_t bound_clusters) {
    uint32_t effective = load + (bound_clusters >> 7U);
    if (effective >= 950U) return 8U;
    if (effective >= 650U) return 4U;
    if (effective >= 350U) return 2U;
    return 1U;
}

static void ptrc_advance_takt_metadata(
    ptrc_gfx_ctx_t *ctx,
    uint32_t collisions,
    uint32_t obstacle_hits,
    uint32_t bound_clusters
) {
    ctx->deflection_count += collisions;
    ctx->bound_clusters = bound_clusters;
    ctx->active_load = (collisions >> 4U) + (obstacle_hits >> 2U) + (bound_clusters >> 8U) + 600U;
    ctx->assigned_engines = ptrc_compute_required_engines(ctx->active_load, bound_clusters);
    (void)ptrc_gfx_evaluate_observer_sync(ctx);

    {
        const uint32_t batch = 48U;
        uint32_t spawned = 0U;
        uint64_t seed_t = ptrc_u64_no_zero(ctx->takt_counter * 11400714819323198485ULL + 1442695040888963407ULL);
        uint32_t scan = (uint32_t)((seed_t >> 17U) % PTRC_WIND_AGENTS);
        for (uint32_t k = 0U; k < PTRC_WIND_AGENTS && spawned < batch; k++) {
            uint32_t idx = (scan + k * 131U) % PTRC_WIND_AGENTS;
            if (ctx->agents[idx].impulse == 0U) {
                uint64_t r1 = ptrc_u64_no_zero(seed_t ^ ((uint64_t)(idx + 1U) * 14029467366897019727ULL));
                uint64_t r2 = ptrc_u64_no_zero(r1 * 1609587929392839161ULL + 2691343689449507681ULL);
                uint32_t ny_s = 1U + (uint32_t)((r1 >> 20U) % 1080ULL);
                uint32_t nz_s = 1U + (uint32_t)((r2 >> 20U) % 1080ULL);
                uint32_t nx_s = 1U;
                if (((nx_s + ny_s + nz_s) & 1U) != 0U) ny_s = (ny_s < 1080U) ? (ny_s + 1U) : (ny_s - 1U);
                ctx->agents[idx] = (ptrc_wind_agent_t){(int16_t)nx_s, (int16_t)ny_s, (int16_t)nz_s, 1, 1, (int16_t)(((idx >> 1U) & 1U) ? -1 : 1), ptrc_encode_1byte_cascade(0U, PTRC_OPTICS_TRANSLUCENT, (uint8_t)((idx % 7U) + 1U)), (uint8_t)(64U + (idx % 160U))};
                spawned++;
            }
        }
    }
    ctx->takt_counter++;
    if (ctx->observer_sub_takt >= PTRC_GFX_TAKT_137) {
        ctx->observer_sub_takt = 1U;
        ctx->clock_phase_24 = (ctx->clock_phase_24 % PTRC_GFX_JUNCTIONS) + 1U;
    } else {
        ctx->observer_sub_takt++;
    }
}

static void ptrc_prepare_takt_fields(ptrc_gfx_ctx_t *ctx, int32_t *rot_u, int32_t *rot_v, int32_t *tilt_u, int32_t *tilt_v, uint32_t *p_ring) {
    if(ctx->takt_counter<=2U){ uint32_t t360=(ctx->takt_counter*2U)&1023U,q=t360>>8U,s256=t360&255U; int64_t t2=(int64_t)s256*s256,dn=65536LL+t2; int32_t c0=(int32_t)((1024LL*(65536LL-t2))/dn),s0=(int32_t)((524288LL*s256)/dn); int32_t su=(q==0U)?c0:((q==1U)?-s0:((q==2U)?-c0:s0)),sv=(q==0U)?s0:((q==1U)?c0:((q==2U)?-s0:-c0)); (void)su; (void)sv; for(uint32_t i=0U;i<PTRC_WIND_AGENTS;++i){ptrc_wind_agent_t *ag=&ctx->agents[i]; if(!ag->impulse)continue; int in_b=0; if(ctx->tunnel_geometry_mode==0U)in_b=ptrc_in_sphere_with_cone(ag->x,ag->y,ag->z,PTRC_SPHERE_CENTER_X,PTRC_SPHERE_CENTER_Y,PTRC_SPHERE_CENTER_Z,165,1024,0,12); else if(ctx->tunnel_geometry_mode==2U){int64_t dx=(int64_t)ag->x-640LL,dy=(int64_t)ag->y-540LL,dz=(int64_t)ag->z-420LL;if(dx*dx+dy*dy+dz*dz<=245LL*245LL)in_b=1;} if(in_b){uint64_t r_e=ptrc_u64_no_zero(((uint64_t)(i+1U)*11400714819323198485ULL)^ctx->takt_counter);ag->x=(int16_t)(1+(int32_t)((r_e>>8U)%40ULL));ag->y=(int16_t)(1+(int32_t)((r_e>>20U)%1080ULL));ag->z=(int16_t)(1+(int32_t)((r_e>>32U)%1080ULL));ag->vx=1;ag->vy=1;ag->vz=1;ag->state_byte=ptrc_encode_1byte_cascade(1U,PTRC_OPTICS_TRANSLUCENT,4U);}}} uint32_t phase_idx = (ctx->clock_phase_24 - 1U) % PTRC_GFX_JUNCTIONS;
    *p_ring = ctx->prime_rings[phase_idx & 15U];

    for (uint32_t j = 0U; j < PTRC_GFX_JUNCTIONS; j++) {
        uint32_t jf = PTRC_GFX_MEM_FACETS + j;
        uint32_t mf = (j * 5U + phase_idx) % PTRC_GFX_MEM_FACETS;
        int32_t coupled = ctx->sponge[jf] ^ ctx->sponge[mf];
        ctx->sponge[jf] = ptrc_z_no_zero(coupled + (int32_t)(*p_ring));
    }

    if ((ctx->takt_counter % PTRC_GFX_TAKT_137) == 0ULL) {
        for (uint32_t f = 0U; f < PTRC_GFX_FACETS; f++) {
            ctx->sponge[f] = ptrc_z_no_zero(~ctx->sponge[f]);
        }
        ctx->mirror_pulses++;
    }

    ctx->pyramid_angle_idx = (uint32_t)((ctx->takt_counter * 3ULL) % PTRC_PYRAMID_ROT_CYCLE);
    ptrc_get_pyramid_dual_axes(ctx->pyramid_angle_idx, rot_u, rot_v, tilt_u, tilt_v);

    for (uint32_t s = 0U; s < PTRC_OCCUPANCY_SLOTS; s++) {
        ctx->cell_impulse[s] = 1U;
        ctx->cell_density[s] = 1U;
        ctx->cell_cohesion[s] = 1U;
    }
}

static uint16_t g_press_grid[32][18][16];
static void ptrc_build_pressure_grid(const ptrc_gfx_ctx_t *ctx){
    memset(g_press_grid,0,sizeof(g_press_grid));uint32_t n=PTRC_WIND_AGENTS;for(uint32_t a=0U;a<n;a++){int32_t x=ctx->agents[a].x,y=ctx->agents[a].y,z=ctx->agents[a].z;int32_t ix=(x<-1750)?-1:((x+1750)*24)/3500,iy=(y<-540)?-1:((y+540)*14)/1080,iz=(z<-240)?-1:((z+240)*12)/480;if(ix>=0&&ix<32&&iy>=0&&iy<18&&iz>=0&&iz<16&&g_press_grid[ix][iy][iz]<250U)g_press_grid[ix][iy][iz]++;}}
int ptrc_gfx_step_takt(ptrc_gfx_ctx_t *ctx) {
    if (!ctx) return PTRC_GFX_ERR;
    int32_t rot_u, rot_v, tilt_u, tilt_v;
    uint32_t p_ring;
    ptrc_prepare_takt_fields(ctx, &rot_u, &rot_v, &tilt_u, &tilt_v, &p_ring); ptrc_build_pressure_grid(ctx);

    ptrc_worker_args_t single = {ctx, 0U, PTRC_WIND_AGENTS, rot_u, rot_v, tilt_u, tilt_v, p_ring, 0U, 0U, 0U};
    ptrc_process_agent_range(&single);
    ptrc_advance_takt_metadata(ctx, single.collisions_out, single.obstacle_hits_out, single.bound_out);
    return PTRC_GFX_OK;
}

/* Dynamically assigns 1..8 parallel pTRC sector engines to each observer cluster */
typedef struct { pthread_t th[PTRC_MAX_ENGINES]; pthread_mutex_t m; pthread_cond_t g, d; uint32_t ini, gen, act, cmp; void *(*fn)(void*); void *a[PTRC_MAX_ENGINES]; } ptrc_pool_t;
static ptrc_pool_t g_pool = {.m=PTHREAD_MUTEX_INITIALIZER,.g=PTHREAD_COND_INITIALIZER,.d=PTHREAD_COND_INITIALIZER};
static void *ptrc_pl(void *x) { uint32_t id=(uint32_t)(uintptr_t)x, l=0U; for(;;){ pthread_mutex_lock(&g_pool.m); while(g_pool.gen==l) pthread_cond_wait(&g_pool.g,&g_pool.m); l=g_pool.gen; void*(*f)(void*)=g_pool.fn; void*ja=(id<g_pool.act)?g_pool.a[id]:NULL; pthread_mutex_unlock(&g_pool.m); if(ja&&f){(void)f(ja); pthread_mutex_lock(&g_pool.m); if(++g_pool.cmp>=g_pool.act) pthread_cond_signal(&g_pool.d); pthread_mutex_unlock(&g_pool.m);} } return NULL; }
static void ptrc_pr(uint32_t n, void*(*f)(void*), void**ap) { pthread_mutex_lock(&g_pool.m); if(!g_pool.ini){for(uint32_t t=0;t<PTRC_MAX_ENGINES;t++){pthread_create(&g_pool.th[t],NULL,ptrc_pl,(void*)(uintptr_t)t);pthread_detach(g_pool.th[t]);} g_pool.ini=1U;} g_pool.act=n; g_pool.cmp=0U; g_pool.fn=f; for(uint32_t t=0;t<n;t++) g_pool.a[t]=ap[t]; g_pool.gen++; pthread_cond_broadcast(&g_pool.g); while(g_pool.cmp<n) pthread_cond_wait(&g_pool.d,&g_pool.m); pthread_mutex_unlock(&g_pool.m); }
int ptrc_gfx_step_takt_adaptive(ptrc_gfx_ctx_t *ctx) {
    if (ctx) ptrc_build_pressure_grid(ctx);
    if (!ctx) return PTRC_GFX_ERR;
    int32_t rot_u, rot_v, tilt_u, tilt_v;
    uint32_t p_ring;
    ptrc_prepare_takt_fields(ctx, &rot_u, &rot_v, &tilt_u, &tilt_v, &p_ring);

    uint32_t n_eng = ctx->assigned_engines;
    if (n_eng < PTRC_MIN_ENGINES) n_eng = PTRC_MIN_ENGINES;
    if (n_eng > PTRC_MAX_ENGINES) n_eng = PTRC_MAX_ENGINES;

    if (n_eng == 1U) {
        ptrc_worker_args_t single = {ctx, 0U, PTRC_WIND_AGENTS, rot_u, rot_v, tilt_u, tilt_v, p_ring, 0U, 0U, 0U};
        ptrc_process_agent_range(&single);
        ptrc_advance_takt_metadata(ctx, single.collisions_out, single.obstacle_hits_out, single.bound_out);
        return PTRC_GFX_OK;
    }

    ptrc_worker_args_t args[PTRC_MAX_ENGINES]; void *ap[PTRC_MAX_ENGINES];
    uint32_t chunk = PTRC_WIND_AGENTS / n_eng;

    for (uint32_t t = 0U; t < n_eng; t++) {
        args[t].ctx = ctx;
        args[t].start_idx = t * chunk;
        args[t].end_idx = (t == (n_eng - 1U)) ? PTRC_WIND_AGENTS : ((t + 1U) * chunk);
        args[t].rot_u = rot_u;
        args[t].rot_v = rot_v;
        args[t].tilt_u = tilt_u;
        args[t].tilt_v = tilt_v;
        args[t].p_ring = p_ring;
        args[t].collisions_out = 0U;
        args[t].obstacle_hits_out = 0U;
        args[t].bound_out = 0U;
        ap[t] = &args[t];
    }
    ptrc_pr(n_eng, ptrc_worker_thread_entry, ap);
    uint32_t tot_col = 0U, tot_hits = 0U, tot_bound = 0U;
    for (uint32_t t = 0U; t < n_eng; t++) {
        tot_col += args[t].collisions_out;
        tot_hits += args[t].obstacle_hits_out;
        tot_bound += args[t].bound_out;
    }

    ptrc_advance_takt_metadata(ctx, tot_col, tot_hits, tot_bound);
    return PTRC_GFX_OK;
}

int ptrc_gfx_evaluate_observer_sync(ptrc_gfx_ctx_t *ctx) {
    if (!ctx) return PTRC_GFX_ERR;

    if (ctx->active_load >= 2600U) {
        ctx->render_interval_takts = 0U;
        ctx->render_status = PTRC_RENDER_STALL;
        return PTRC_RENDER_STALL;
    } else if (ctx->active_load >= 950U) {
        ctx->render_interval_takts = PTRC_GFX_TAKT_137 * 4U;
    } else if (ctx->active_load >= 650U) {
        ctx->render_interval_takts = PTRC_GFX_TAKT_137 * 2U;
    } else {
        ctx->render_interval_takts = PTRC_GFX_TAKT_137;
    }

    if ((ctx->takt_counter % (uint64_t)ctx->render_interval_takts) == 0ULL) {
        ctx->last_render_takt = (uint32_t)ctx->takt_counter;
        ctx->render_status = PTRC_RENDER_READY;
    } else {
        ctx->render_status = PTRC_RENDER_WAIT;
    }
    return ctx->render_status;
}

static void ptrc_transpose_wavelength_to_rgb(
    uint8_t state_byte,
    int32_t depth_shade,
    uint8_t *r_out,
    uint8_t *g_out,
    uint8_t *b_out
) {
    uint32_t wl = (uint32_t)(state_byte & 0x1FU);
    uint32_t opt = (uint32_t)((state_byte >> 5U) & 3U);
    uint32_t br, bg, bb;

    if (opt == PTRC_OPTICS_FIELD_COUPLED) {
        br = 255U;
        bg = 30U + (wl & 15U);
        bb = 215U + (wl & 15U);
        if (depth_shade < 225) depth_shade = 225;
    } else if (opt == PTRC_OPTICS_CRYSTALLINE) {
        br = 255U;
        bg = 30U + (wl & 15U);
        bb = 215U + (wl & 15U);
        if (depth_shade < 225) depth_shade = 225;
    } else {
        br = 72U;
        bg = 168U;
        bb = 248U;
    }

    uint32_t r = (br * (uint32_t)depth_shade) >> 8U;
    uint32_t g = (bg * (uint32_t)depth_shade) >> 8U;
    uint32_t b = (bb * (uint32_t)depth_shade) >> 8U;

    *r_out = (r == 0U) ? 1U : (uint8_t)r;
    *g_out = (g == 0U) ? 1U : (uint8_t)g;
    *b_out = (b == 0U) ? 1U : (uint8_t)b;
}

static int32_t g_cam_yu = 1024, g_cam_yv = 0, g_cam_pu = 1024, g_cam_pv = 0;

static inline void ptrc_apply_cam_rot(int32_t *wx, int32_t *wy, int32_t *wz) {
    int32_t x0 = *wx - 960, y0 = *wy - 540, z0 = *wz - 540;
    if (g_cam_yv != 0) {
        int32_t rx = (x0 * g_cam_yu - z0 * g_cam_yv) >> 10;
        int32_t rz = (x0 * g_cam_yv + z0 * g_cam_yu) >> 10;
        x0 = rx; z0 = rz;
    }
    if (g_cam_pv != 0) {
        int32_t ry = (y0 * g_cam_pu - z0 * g_cam_pv) >> 10;
        int32_t rz = (y0 * g_cam_pv + z0 * g_cam_pu) >> 10;
        y0 = ry; z0 = rz;
    }
    *wx = 960 + x0; *wy = 540 + y0; *wz = 540 + z0;
}

static inline void ptrc_project_single_crystal(
    uint8_t *rgb_out,
    int16_t *z_buf,
    uint32_t width,
    uint32_t height,
    int32_t y_min,
    int32_t y_max,
    int32_t wx,
    int32_t wy,
    int32_t wz,
    uint8_t r,
    uint8_t g,
    uint8_t b,
    int32_t blend_mode
) {
    ptrc_apply_cam_rot(&wx, &wy, &wz);
    int32_t persp = 1080 + wz;
    if (persp <= 100) return;

    int32_t sx = ((wx - 960) * 1080) / persp;
    int32_t sy = ((wy - 540) * 1080) / persp;

    int32_t px = ((sx + 960) * (int32_t)width) / 1920;
    int32_t py = ((sy + 540) * (int32_t)height) / 1080;

    if (px < 0 || px >= (int32_t)width || py < y_min || py >= y_max) {
        return;
    }

    size_t p_flat = (size_t)py * (size_t)width + (size_t)px;
    if (wz < (int32_t)z_buf[p_flat] || (wz == (int32_t)z_buf[p_flat] && blend_mode == 0)) {
        z_buf[p_flat] = (int16_t)wz;
        size_t pix = p_flat * 3U;
        if (blend_mode == 0 || (rgb_out[pix + 0U] == 1U && rgb_out[pix + 1U] == 1U && rgb_out[pix + 2U] == 1U)) {
            rgb_out[pix + 0U] = r;
            rgb_out[pix + 1U] = g;
            rgb_out[pix + 2U] = b;
        } else {
            uint8_t mr = (uint8_t)((rgb_out[pix + 0U] + r) >> 1U);
            uint8_t mg = (uint8_t)((rgb_out[pix + 1U] + g) >> 1U);
            uint8_t mb = (uint8_t)((rgb_out[pix + 2U] + b) >> 1U);
            rgb_out[pix + 0U] = (mr == 0U) ? 1U : mr;
            rgb_out[pix + 1U] = (mg == 0U) ? 1U : mg;
            rgb_out[pix + 2U] = (mb == 0U) ? 1U : mb;
        }
    }
}

static inline void ptrc_stamp_pixel_z(
    uint8_t *rgb_out, int16_t *z_buf, int32_t width, int32_t y_min, int32_t y_max,
    int32_t px, int32_t py, int32_t wz, uint8_t r, uint8_t g, uint8_t b, int32_t blend_mode
) {
    if (wz >= 1000 || px < 0 || px >= width || py < y_min || py >= y_max) return;
    size_t p_flat = (size_t)py * (size_t)width + (size_t)px;
    if (wz < (int32_t)z_buf[p_flat] || (wz == (int32_t)z_buf[p_flat] && blend_mode == 0)) {
        z_buf[p_flat] = (int16_t)wz;
        size_t pix = p_flat * 3U;
        if (blend_mode == 0 || (rgb_out[pix + 0U] == 1U && rgb_out[pix + 1U] == 1U)) {
            rgb_out[pix + 0U] = r; rgb_out[pix + 1U] = g; rgb_out[pix + 2U] = b;
        } else {
            uint8_t mr = (uint8_t)((rgb_out[pix + 0U] + r) >> 1U);
            uint8_t mg = (uint8_t)((rgb_out[pix + 1U] + g) >> 1U);
            uint8_t mb = (uint8_t)((rgb_out[pix + 2U] + b) >> 1U);
            rgb_out[pix + 0U] = (mr == 0U) ? 1U : mr;
            rgb_out[pix + 1U] = (mg == 0U) ? 1U : mg;
            rgb_out[pix + 2U] = (mb == 0U) ? 1U : mb;
        }
    }
}

static inline void ptrc_splat_cluster_1_plus_12(
    uint8_t *rgb_out, int16_t *z_buf, uint32_t width, uint32_t height,
    int32_t y_min, int32_t y_max, int32_t wx, int32_t wy, int32_t wz,
    uint8_t r, uint8_t g, uint8_t b, int32_t blend_mode
) {
    ptrc_apply_cam_rot(&wx, &wy, &wz);
    int32_t persp = 1080 + wz;
    if (persp <= 100) return;

    int32_t sx = ((wx - 960) * 1080) / persp;
    int32_t sy = ((wy - 540) * 1080) / persp;
    int32_t w = (int32_t)width, h = (int32_t)height;
    int32_t px = ((sx + 960) * w) / 1920;
    int32_t py = ((sy + 540) * h) / 1080;

    if (py < (y_min - 8) || py >= (y_max + 8)) return;
        ptrc_stamp_pixel_z(rgb_out, z_buf, w, y_min, y_max, px, py, wz, r, g, b, blend_mode);
    if (blend_mode == 0 && width <= 640U) return;

    int32_t f_opt = (width <= 640U) ? 707 : 1080; (void)f_opt;
    if (persp > 1800) return;
    uint8_t sr = (uint8_t)((r * 6U) >> 3U); if (!sr) sr = 1U;
    uint8_t sg = (uint8_t)((g * 6U) >> 3U); if (!sg) sg = 1U;
    uint8_t sb = (uint8_t)((b * 6U) >> 3U); if (!sb) sb = 1U;
    ptrc_stamp_pixel_z(rgb_out, z_buf, w, y_min, y_max, px + 1, py, wz, sr, sg, sb, blend_mode);
    ptrc_stamp_pixel_z(rgb_out, z_buf, w, y_min, y_max, px - 1, py, wz, sr, sg, sb, blend_mode);
    ptrc_stamp_pixel_z(rgb_out, z_buf, w, y_min, y_max, px, py + 1, wz, sr, sg, sb, blend_mode);
    ptrc_stamp_pixel_z(rgb_out, z_buf, w, y_min, y_max, px, py - 1, wz, sr, sg, sb, blend_mode);
    if (persp <= 1440) {
        uint8_t er = (uint8_t)((r * 4U) >> 3U); if (!er) er = 1U;
        uint8_t eg = (uint8_t)((g * 4U) >> 3U); if (!eg) eg = 1U;
        uint8_t eb = (uint8_t)((b * 4U) >> 3U); if (!eb) eb = 1U;
        ptrc_stamp_pixel_z(rgb_out, z_buf, w, y_min, y_max, px + 1, py - 1, wz, er, eg, eb, blend_mode);
        ptrc_stamp_pixel_z(rgb_out, z_buf, w, y_min, y_max, px - 1, py - 1, wz, er, eg, eb, blend_mode);
        ptrc_stamp_pixel_z(rgb_out, z_buf, w, y_min, y_max, px + 1, py + 1, wz, er, eg, eb, blend_mode);
        ptrc_stamp_pixel_z(rgb_out, z_buf, w, y_min, y_max, px - 1, py + 1, wz, er, eg, eb, blend_mode);
        ptrc_stamp_pixel_z(rgb_out, z_buf, w, y_min, y_max, px + 2, py, wz, er, eg, eb, blend_mode);
        ptrc_stamp_pixel_z(rgb_out, z_buf, w, y_min, y_max, px - 2, py, wz, er, eg, eb, blend_mode);
    }
}

static void ptrc_render_crystal_pyramid(
    uint8_t *rgb_out,
    int16_t *z_buf,
    uint32_t width,
    uint32_t height,
    int32_t y_min,
    int32_t y_max,
    int32_t rot_u,
    int32_t rot_v,
    int32_t tilt_u,
    int32_t tilt_v
) {
    int32_t half_h = PTRC_PYRAMID_HEIGHT >> 1;
    const int32_t step = 4;

    for (int32_t ty = -half_h; ty <= half_h; ty += step) {
        int32_t ny = ptrc_z_no_zero(ty);
        int32_t hw = ((ty + half_h) * PTRC_PYRAMID_HALF_BASE) / PTRC_PYRAMID_HEIGHT;
        if (hw < 1) hw = 1;
        int32_t fcc_shift = ((ty >> 1) & 1);

        for (int32_t s = -hw + fcc_shift; s <= hw; s += step) {
            int32_t ns = ptrc_z_no_zero(s);
            int32_t is_edge = (ptrc_abs32(ptrc_abs32(s) - hw) <= step || ty <= (-half_h + step) || ty >= (half_h - step));

            for (int32_t wall = 0; wall < 4; wall++) {
                int32_t lx, lz;
                uint8_t wr, wg, wb;
                if (wall == 0) { lx = ns; lz = -hw; }
                else if (wall == 1) { lx = hw; lz = ns; }
                else if (wall == 2) { lx = ns; lz = hw; }
                else { lx = -hw; lz = ns; }

                int32_t rx = (lx * rot_u + lz * rot_v) >> 10;
                int32_t rz = (-lx * rot_v + lz * rot_u) >> 10;
                int32_t wy = (ny * tilt_u + rz * tilt_v) >> 10;
                int32_t wz = ((-ny * tilt_v + rz * tilt_u) >> 10) + PTRC_PYRAMID_CENTER_Z;
                int32_t wx = rx + PTRC_PYRAMID_CENTER_X;

                /* Logische Tiefenstaffelung: Je weiter vorne (wz klein), desto heller; weiter hinten dunkler */
                int32_t z_rel = wz - PTRC_PYRAMID_CENTER_Z;
                int32_t d_shade = 210 - ((z_rel * 110) / 260);
                if (d_shade < 65) d_shade = 65;
                if (d_shade > 250) d_shade = 250;
                if (is_edge) {
                    wr = (uint8_t)d_shade;
                    wg = (uint8_t)((d_shade * 225) >> 8);
                    wb = (uint8_t)((d_shade * 115) >> 8);
                } else {
                    wr = (uint8_t)((d_shade * 235) >> 8);
                    wg = (uint8_t)((d_shade * 180) >> 8);
                    wb = (uint8_t)((d_shade * 60) >> 8);
                }

                ptrc_project_single_crystal(rgb_out, z_buf, width, height, y_min, y_max, wx, wy, wz, wr, wg, wb, 0); ptrc_project_single_crystal(rgb_out, z_buf, width, height, y_min, y_max, wx+1, wy+1, wz, wr, wg, wb, 0);
            }
        }
    }

    int32_t base_hw = PTRC_PYRAMID_HALF_BASE;
    for (int32_t bz = -base_hw; bz <= base_hw; bz += step) {
        int32_t nbz = ptrc_z_no_zero(bz);
        int32_t fcc_shift = ((bz >> 1) & 1);
        for (int32_t bx = -base_hw + fcc_shift; bx <= base_hw; bx += step) {
            int32_t nbx = ptrc_z_no_zero(bx);
            int32_t is_border = (ptrc_abs32(ptrc_abs32(bx) - base_hw) <= step ||
                                 ptrc_abs32(ptrc_abs32(bz) - base_hw) <= step);
            int32_t rx = (nbx * rot_u + nbz * rot_v) >> 10;
            int32_t rz = (-nbx * rot_v + nbz * rot_u) >> 10;
            int32_t wy = (half_h * tilt_u + rz * tilt_v) >> 10;
            int32_t wz = ((-half_h * tilt_v + rz * tilt_u) >> 10) + PTRC_PYRAMID_CENTER_Z;
            int32_t wx = rx + PTRC_PYRAMID_CENTER_X;
            int32_t bz_rel = wz - PTRC_PYRAMID_CENTER_Z;
            int32_t bd_shade = 210 - ((bz_rel * 110) / 260);
            if (bd_shade < 65) bd_shade = 65;
            if (bd_shade > 250) bd_shade = 250;
            uint8_t br = is_border ? (uint8_t)bd_shade : (uint8_t)((bd_shade * 235) >> 8);
            uint8_t bg = is_border ? (uint8_t)((bd_shade * 225) >> 8) : (uint8_t)((bd_shade * 180) >> 8);
            uint8_t bb = is_border ? (uint8_t)((bd_shade * 115) >> 8) : (uint8_t)((bd_shade * 60) >> 8);

            ptrc_splat_cluster_1_plus_12(rgb_out, z_buf, width, height, y_min, y_max, wx, wy, wz, br, bg, bb, 0);
        }
    }
}

static const int16_t PTRC_Q64[65] = {1024, 1024, 1023, 1021, 1019, 1016, 1013, 1009, 1004, 999, 993, 987, 980, 972, 964, 955, 946, 936, 926, 915, 903, 891, 878, 865, 851, 837, 822, 807, 792, 775, 759, 742, 724, 706, 688, 669, 650, 630, 610, 590, 569, 548, 526, 505, 483, 460, 438, 415, 392, 369, 345, 321, 297, 273, 249, 224, 200, 175, 150, 125, 100, 75, 50, 25, 0};
static inline void ptrc_eq_circle(int32_t idx256, int32_t *cu, int32_t *sv) {
    uint32_t a = (uint32_t)idx256 & 255U;
    uint32_t q = a >> 6U, idx = a & 63U;
    int32_t c0 = PTRC_Q64[idx], s0 = PTRC_Q64[64U - idx];
    if (q == 0U) { *cu = c0; *sv = s0; }
    else if (q == 1U) { *cu = -s0; *sv = c0; }
    else if (q == 2U) { *cu = -c0; *sv = -s0; }
    else { *cu = s0; *sv = -c0; }
}
static inline uint32_t ptrc_isqrt32(uint32_t v) {
    uint32_t r = 0U, b = 1U << 30;
    while (b > v) b >>= 2;
    while (b != 0U) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else { r >>= 1; } b >>= 2; }
    return r;
}
static void ptrc_render_big_front_sphere(uint8_t *rgb_out, int16_t *z_buf, uint32_t width, uint32_t height, int32_t y_min, int32_t y_max, int32_t rot_u, int32_t rot_v) {
    const int32_t r = 215, r_sq = r * r;
    int32_t cx = 640, cy = 540, cz = 420; ptrc_apply_cam_rot(&cx, &cy, &cz);
    int32_t persp0 = 1080 + cz; if (persp0 <= 200) return;
    int32_t ax = (-563 * rot_u - (-819) * rot_v) >> 10, ay = -225, az = (-563 * rot_v + (-819) * rot_u) >> 10;
    int32_t sx_c = ((((cx - 960) * 1080) / persp0 + 960) * (int32_t)width) / 1920;
    int32_t sy_c = ((((cy - 540) * 1080) / persp0 + 540) * (int32_t)height) / 1080;
    int32_t rx_px = (r * 1080 * (int32_t)width) / (persp0 * 1920) + 36;
    int32_t ry_px = (r * 1080 * (int32_t)height) / (persp0 * 1080) + 36;
    int32_t py0 = (sy_c - ry_px < y_min) ? y_min : (sy_c - ry_px);
    int32_t py1 = (sy_c + ry_px > y_max) ? y_max : (sy_c + ry_px);
    int32_t px0 = (sx_c - rx_px < 0) ? 0 : (sx_c - rx_px);
    int32_t px1 = (sx_c + rx_px > (int32_t)width) ? (int32_t)width : (sx_c + rx_px);
for (int32_t py = py0; py < py1; py++) {
        int32_t ny = (((py * 1080) / (int32_t)height - 540) * persp0) / 1080 - (cy - 540), y_sq = ny * ny;
        if (y_sq >= r_sq) continue;
        int32_t max_x_sq = r_sq - y_sq; size_t row_off = (size_t)py * (size_t)width;
        for (int32_t px = px0; px < px1; px++) {
            int32_t nx_w = (((px * 1920) / (int32_t)width - 960) * persp0) / 1080 - (cx - 960), x_sq = nx_w * nx_w;
            if (x_sq >= max_x_sq) continue;
            int32_t rem = max_x_sq - x_sq, nz_front = -(int32_t)ptrc_isqrt32((uint32_t)rem), nz_back = -nz_front, nz_hit = nz_front, in_cone = 0, is_rim = 0, cone_depth = 0;
            int64_t prj = (int64_t)nx_w * ax + (int64_t)ny * ay + (int64_t)nz_front * az;
            if (prj > 0LL && prj * prj > 934000LL * (int64_t)r_sq) {
                int32_t found = 0;
                for (int32_t z_t = nz_front + 2; z_t <= nz_back; z_t += 2) {
                    int64_t d_ax = ((int64_t)nx_w * ax + (int64_t)ny * ay + (int64_t)z_t * az) >> 10;
                    if (d_ax < 140) break;
                    int64_t p_sq = (int64_t)nx_w * nx_w + (int64_t)ny * ny + (int64_t)z_t * z_t, r_cone = ((d_ax - 140) * 76) / 77;
                    if (r_cone >= 0 && (p_sq - d_ax * d_ax) >= r_cone * r_cone) { nz_hit = z_t; in_cone = 1; cone_depth = (int32_t)(217 - d_ax); found = 1; break; }
                }
                if (!found) continue;
            } else if (prj > 0LL && prj * prj > 915000LL * (int64_t)r_sq) is_rim = 1;
            int32_t z_depth = cz + nz_hit; size_t idx = row_off + (size_t)px;
            if (z_depth >= (int32_t)z_buf[idx]) continue;
            z_buf[idx] = (int16_t)z_depth;
            int32_t light = in_cone ? (135 - cone_depth + ((nz_hit * 45) / r)) : (195 + ((nz_hit * 120) / r) + (is_rim ? 28 : 0));
            if (!in_cone && rem < 1600) light = (light * (32 + (rem >> 5))) >> 6;
            light = (light < 22) ? 22 : ((light > 250) ? 250 : light);
            uint8_t cr = (uint8_t)((light * (in_cone ? 195 : 226)) >> 8), cg = (uint8_t)((light * (in_cone ? 220 : 236)) >> 8), cb = (uint8_t)light;
            size_t p3 = idx * 3U; rgb_out[p3] = cr ? cr : 1U; rgb_out[p3 + 1U] = cg ? cg : 1U; rgb_out[p3 + 2U] = cb ? cb : 1U;
        }
    }
}

static void ptrc_render_crystal_sphere(
    uint8_t *rgb_out,
    int16_t *z_buf,
    uint32_t width,
    uint32_t height,
    int32_t y_min,
    int32_t y_max,
    int32_t rot_u,
    int32_t rot_v
) {
    const int32_t r_sph = PTRC_SPHERE_RADIUS;
    const int32_t r_sq = r_sph * r_sph;
    const int32_t r_inner_sq = (r_sph - 4) * (r_sph - 4);
    const int32_t step = 4;

    for (int32_t ly = -r_sph; ly <= r_sph; ly += step) {
        int32_t ny = ptrc_z_no_zero(ly);
        int32_t fcc_y = ((ly >> 1) & 1);
        for (int32_t lz = -r_sph + fcc_y; lz <= r_sph; lz += step) {
            int32_t nz = ptrc_z_no_zero(lz);
            int32_t yz_sq = ny * ny + nz * nz;
            if (yz_sq > r_sq) continue;
            

            for (int32_t lx = -r_sph; lx <= r_sph; lx += step) {
                int32_t nx = ptrc_z_no_zero(lx);
                int32_t q = yz_sq + nx * nx;
                if (q > r_sq || q < r_inner_sq) continue;

                int32_t rx = (nx * rot_u - nz * rot_v) >> 10;
                int32_t rz = (nx * rot_v + nz * rot_u) >> 10;

                int32_t light = 175 - ((rz * 95) / 145);
                if (light < 55) light = 55;
                if (light > 250) light = 250;

                int32_t is_ring = 0;
                uint8_t cr = is_ring ? 140U : (uint8_t)((light * 3) >> 3);
                uint8_t cg = is_ring ? 245U : (uint8_t)((light * 7) >> 3);
                uint8_t cb = is_ring ? 255U : (uint8_t)light;

                ptrc_splat_cluster_1_plus_12(
                    rgb_out, z_buf, width, height, y_min, y_max,
                    rx + PTRC_SPHERE_CENTER_X,
                    ny + PTRC_SPHERE_CENTER_Y,
                    rz + PTRC_SPHERE_CENTER_Z,
                    cr, cg, cb, 0
                );
            }
        }
    }
}

typedef struct {
    const ptrc_gfx_ctx_t *ctx; uint8_t *rgb_out; int16_t *z_buf;
    uint32_t width, height; int32_t y_min, y_max, rot_u, rot_v, tilt_u, tilt_v;
} ptrc_render_band_args_t;

static void ptrc_render_winglet_airfoil(uint8_t *rgb_out, int16_t *z_buf, uint32_t width, uint32_t height, int32_t y_min, int32_t y_max) {
    const int32_t step = 4;
    for (int32_t lz = -220; lz <= 195; lz += step) {
        int32_t z = ptrc_z_no_zero(lz);
        int32_t fcc_z = (lz >> 1) & 1;
        int32_t wdz = (z > 120) ? (z - 120) : 0;
        int32_t span_t = z + 220;
        int32_t x_lead = -340 + ((span_t * 2) / 3) + wdz;
        int32_t chord = 540 - span_t - (wdz << 1);
        if (chord < 55) chord = 55;
        int32_t t_nose = chord >> 2;
        for (int32_t ldx = fcc_z; ldx <= chord; ldx += step) {
            int32_t x = ptrc_z_no_zero(x_lead + ldx);
            int32_t fcc_x = ((ldx >> 1) ^ fcc_z) & 1;
            int32_t y_cam = -40 + ((ldx * 95) / chord) - ((wdz * 11) >> 2);
            int32_t ht = (ldx < t_nose) ? (5 + ((ldx * 24) / t_nose)) : (29 - (((ldx - t_nose) * 26) / (chord - t_nose)));
            if (wdz > 0) ht = (ht >> 1) + 2;
            if (ht < 3) ht = 3;
            int32_t y_up = y_cam - ht, y_lo = y_cam + (ht >> 2);
            for (int32_t ly = y_up + fcc_x; ly <= y_lo; ly += step) {
                int32_t y = ptrc_z_no_zero(ly);
                int32_t is_rim = (ldx <= 9 || ldx >= (chord - 9) || z >= 188 || (z >= 117 && z <= 123) || ly <= (y_up + 3)) ? 1 : 0;
                ptrc_splat_cluster_1_plus_12(rgb_out, z_buf, width, height, y_min, y_max, x, y, z, is_rim ? 165U : 28U, is_rim ? 245U : 122U, 255U, 0);
            }
        }
    }
}

static void *ptrc_render_band_worker(void *arg) {
    ptrc_render_band_args_t *b = (ptrc_render_band_args_t *)arg;
    if (b->ctx->tunnel_geometry_mode == 2U) {
        { uint32_t t360 = (b->ctx->takt_counter * 2U) & 1023U, q = t360 >> 8U, s256 = t360 & 255U; int64_t t2 = (int64_t)s256 * (int64_t)s256, dn = 65536LL + t2; int32_t c0 = (int32_t)((1024LL * (65536LL - t2)) / dn), s0 = (int32_t)((524288LL * (int64_t)s256) / dn); int32_t su = (q==0U)?c0:((q==1U)?-s0:((q==2U)?-c0:s0)), sv = (q==0U)?s0:((q==1U)?c0:((q==2U)?-s0:-c0)); ptrc_render_big_front_sphere(b->rgb_out, b->z_buf, b->width, b->height, b->y_min, b->y_max, su, sv); } } else if (b->ctx->tunnel_geometry_mode == 1U) {
        ptrc_render_winglet_airfoil(b->rgb_out, b->z_buf, b->width, b->height, b->y_min, b->y_max);
    } else {
        ptrc_render_crystal_pyramid(b->rgb_out, b->z_buf, b->width, b->height, b->y_min, b->y_max, b->rot_u, b->rot_v, b->tilt_u, b->tilt_v);
        ptrc_render_crystal_sphere(b->rgb_out, b->z_buf, b->width, b->height, b->y_min, b->y_max, b->rot_u, b->rot_v);
    }

    
        for (uint32_t a = 0U; a < PTRC_WIND_AGENTS; a++) {
        const ptrc_wind_agent_t *ag = &b->ctx->agents[a];
        if (ag->impulse == 0U) continue;
        int32_t rx_a = (int32_t)ag->x, ry_a = (int32_t)ag->y, z_depth = (int32_t)ag->z;
        ptrc_apply_cam_rot(&rx_a, &ry_a, &z_depth);
        int32_t persp = 1080 + z_depth;
        if (persp <= 100) continue;
        int64_t t_d = 1080LL - (int64_t)z_depth; if (t_d < 0LL) t_d = 0LL; if (t_d > 1080LL) t_d = 1080LL; int32_t ds = (int32_t)(78LL + (177LL * t_d * t_d) / 1166400LL);
        if (ag->impulse == 0U) continue;
        if (b->ctx->tunnel_geometry_mode == 1U && (((ag->state_byte >> 5U) & 3U) == PTRC_OPTICS_TRANSLUCENT)) ds >>= 1;
        uint8_t r, g, bc; ptrc_transpose_wavelength_to_rgb(ag->state_byte, ds, &r, &g, &bc);
        ptrc_splat_cluster_1_plus_12(b->rgb_out, b->z_buf, b->width, b->height, b->y_min, b->y_max, (int32_t)ag->x, (int32_t)ag->y, (int32_t)ag->z, r, g, bc, 0);
    }
    return NULL;
}


static const uint8_t * const PTRC_GKW_GLYPHS = (const uint8_t[]){
    0x0E,0x11,0x10,0x17,0x11,0x11,0x0F, 0x11,0x12,0x14,0x18,0x14,0x12,0x11,
    0x11,0x11,0x11,0x15,0x15,0x1B,0x11, 0x0E,0x11,0x01,0x06,0x01,0x11,0x0E,
    0x06,0x08,0x10,0x1E,0x11,0x11,0x0E, 0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C,
    0x04,0x0C,0x04,0x04,0x04,0x04,0x0E, 0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E
};
static inline void ptrc_eq_circle_1024(int32_t a1024, int32_t *cu, int32_t *sv) {
    uint32_t a = (uint32_t)a1024 & 1023U, idx = a >> 2U, rem = a & 3U;
    int32_t c0, s0, c1, s1;
    ptrc_eq_circle((int32_t)idx, &c0, &s0);
    ptrc_eq_circle((int32_t)(idx + 1U), &c1, &s1);
    *cu = c0 + (((c1 - c0) * (int32_t)rem) >> 2);
    *sv = s0 + (((s1 - s0) * (int32_t)rem) >> 2);
}
static void ptrc_render_gkw369_orbit_and_fan(uint8_t *rgb_out, int16_t *z_buf, uint32_t width, uint32_t height, uint64_t takt, int32_t cx_sph) {
    const int32_t r_band = 248;
    const uint8_t *seq1 = (const uint8_t[]){0, 1, 2, 3, 4, 5}, *seq2 = (const uint8_t[]){6, 7, 4};
    int32_t base1024 = (int32_t)((1792ULL - (takt & 1023ULL)) & 1023ULL);
    for (int32_t pass = 0; pass < 2; pass++) {
        int32_t len = (pass == 0) ? 6 : 3, off = (pass == 0) ? 0 : 512;
        uint8_t cr = (pass == 0) ? 20U : 255U, cg = (pass == 0) ? 90U : 195U, cb = (pass == 0) ? 235U : 25U;
        for (int32_t i = 0; i < len; i++) {
            uint8_t g_id = (pass == 0) ? seq1[i] : seq2[i];
            for (int32_t col = 0; col < 5; col++) {
                int32_t a1024 = (base1024 + off + (i * 28 + col * 4)) & 1023;
                int32_t cu, sv; ptrc_eq_circle_1024(a1024, &cu, &sv);
                int32_t dx_o = (r_band * cu) >> 10, dz_o = (r_band * sv) >> 10, wz = 420 + dz_o;
                int32_t wx = cx_sph + dx_o;
                for (int32_t row = 0; row < 7; row++) {
                    if (PTRC_GKW_GLYPHS[g_id * 7 + row] & (1U << (4 - col))) {
                        int32_t wy = 540 + (row - 3) * 5;
                        if (dz_o > 0 && (dx_o * dx_o + (wy - 540) * (wy - 540)) < (215 * 215)) continue;
                        for (int32_t ox = 0; ox <= 1; ox++) {
                            for (int32_t oy = 0; oy <= 1; oy++) {
                                ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, wx + ox, wy + oy, wz, cr, cg, cb, 0);
                                ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, wx + ox, wy + oy, wz - 1, (uint8_t)((cr * 3) >> 2), (uint8_t)((cg * 3) >> 2), (uint8_t)((cb * 3) >> 2), 0);
                            }
                        }
                    }
                }
            }
        }
    }
}

int ptrc_gfx_render_observer_rgb24(ptrc_gfx_ctx_t *ctx, uint32_t width, uint32_t height, uint8_t *rgb_out) {
    if (!ctx || !rgb_out || width < 2U || height < 2U || (size_t)width * height > PTRC_MAX_ZBUF_PIXELS) return PTRC_GFX_ERR;
    size_t total = (size_t)width * (size_t)height;
    int16_t *z_buf = PTRC_STATIC_ZBUF;
    memset(z_buf, 0x3F, total * sizeof(int16_t));
    memset(rgb_out, 1, total * 3U);
    if (ctx->render_status == PTRC_RENDER_STALL) return PTRC_RENDER_STALL;
    int32_t rot_u, rot_v, tilt_u, tilt_v, dummy_u, dummy_v;
    ptrc_get_pyramid_dual_axes(ctx->pyramid_angle_idx, &rot_u, &rot_v, &tilt_u, &tilt_v);
    if(ctx->cam_yaw_idx==0U){g_cam_yu=1024;g_cam_yv=0;}else{ptrc_get_pyramid_dual_axes(ctx->cam_yaw_idx%PTRC_PYRAMID_ROT_CYCLE,&g_cam_yu,&g_cam_yv,&dummy_u,&dummy_v);}
    if(ctx->cam_pitch_idx==0U){g_cam_pu=1024;g_cam_pv=0;}else{ptrc_get_pyramid_dual_axes(ctx->cam_pitch_idx%PTRC_PYRAMID_ROT_CYCLE,&g_cam_pu,&g_cam_pv,&dummy_u,&dummy_v);}
    {
        const int32_t st = 5;
        for (int32_t x = 1; x <= 1920; x += st) {
            ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, x, 1,    1,    115U, 235U, 255U, 0);
            ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, x, 1080, 1,    115U, 235U, 255U, 0);
            ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, x, 1,    1080, 32U,  72U,  110U, 0);
            ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, x, 1080, 1080, 32U,  72U,  110U, 0);
        }
        for (int32_t y = 1; y <= 1080; y += st) {
            ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, 1,    y, 1,    115U, 235U, 255U, 0);
            ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, 1920, y, 1,    115U, 235U, 255U, 0);
            ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, 1,    y, 1080, 32U,  72U,  110U, 0);
            ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, 1920, y, 1080, 32U,  72U,  110U, 0);
        }
        for (int32_t z = 1; z <= 1080; z += st) {
            int32_t rem = 1080 - z;
            uint8_t cr = (uint8_t)(32 + (rem * 83) / 1080);
            uint8_t cg = (uint8_t)(72 + (rem * 163) / 1080);
            uint8_t cb = (uint8_t)(110 + (rem * 145) / 1080);
            ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, 1,    1,    z, cr, cg, cb, 0);
            ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, 1920, 1,    z, cr, cg, cb, 0);
            ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, 1,    1080, z, cr, cg, cb, 0);
            ptrc_project_single_crystal(rgb_out, z_buf, width, height, 0, (int32_t)height, 1920, 1080, z, cr, cg, cb, 0);
        }
    }
    uint32_t n_workers = 8U;
    ptrc_render_band_args_t bd[8]; void *ap[8]; uint32_t bh = height / n_workers;
    for (uint32_t t = 0U; t < n_workers; t++) {
        bd[t] = (ptrc_render_band_args_t){ctx, rgb_out, z_buf, width, height, (int32_t)(t * bh), (t == n_workers - 1U) ? (int32_t)height : (int32_t)((t + 1U) * bh), rot_u, rot_v, tilt_u, tilt_v};
        ap[t] = &bd[t];
    }
    ptrc_pr(n_workers, ptrc_render_band_worker, ap);
    if (ctx->tunnel_geometry_mode == 2U) ptrc_render_gkw369_orbit_and_fan(rgb_out, z_buf, width, height, ctx->takt_counter, 647);
    return PTRC_GFX_OK;
}

void ptrc_gfx_wipe(ptrc_gfx_ctx_t *ctx) {
    if (!ctx) return;
    volatile uint8_t *p = (volatile uint8_t *)ctx;
    for (size_t i = 0U; i < sizeof(*ctx); i++) {
        p[i] = 0xFFU;
    }
}
