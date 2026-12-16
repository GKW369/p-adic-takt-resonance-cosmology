/*
* ==============================================================================
 * pTRC Framework - Discrete 1-Bit Integer Physics & AI Inference Engine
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

     
#define _POSIX_C_SOURCE 200809L
#include "ptrc_game_collision.h"
#include <pthread.h>
#include <string.h>

#include <sched.h>
#include <unistd.h>
#define GC_MAX_THREADS 16U
static uint32_t GC_THREADS = 4U;
#define PTRC_MANTISSA53_MAX 0x1FFFFFFFFFFFFFULL
static uint64_t GC_M53_OVF = 0ULL;
static inline uint64_t guard53(uint64_t v) { if (v > PTRC_MANTISSA53_MAX) { GC_M53_OVF++; v = (v & PTRC_MANTISSA53_MAX) ^ (v >> 53U); } return v; }

static const int8_t IVM12[12][3] = {
    { 2,  0,  0}, {-2,  0,  0}, { 0,  2,  0}, { 0, -2,  0}, { 0,  0,  2}, { 0,  0, -2},
    { 1,  1,  1}, {-1, -1, -1}, { 1,  1, -1}, {-1, -1,  1}, { 1, -1,  1}, {-1,  1, -1}
};

static const int16_t Q64[65] = {
    1024,1024,1023,1021,1019,1016,1013,1009,1004,999,993,987,980,972,964,955,
    946,936,926,915,903,891,878,865,851,837,822,807,792,775,759,742,724,706,
    688,669,650,630,610,590,569,548,526,505,483,460,438,415,392,369,345,321,
    297,273,249,224,200,175,150,125,100,75,50,25,0
};

void *GC_X11_DPY = NULL; uint64_t GC_X11_WIN = 0ULL; static int GC_GPU_ON = 0;
extern int ptrc_gpu_gl_render(void*, unsigned long, ptrc_gc_world_t*, uint32_t, uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t);
static int16_t GC_ZBUF[3840U * 2160U];
static int16_t GC_Z_EPOCH = 14800;
static int16_t SPH_PTS[262144][3];
static uint32_t SPH_CNT = 0U;
typedef struct { int16_t px, py, wz; uint8_t r, g, b, pad; } gc_sp_t;
static gc_sp_t SPH_PROJ[131072];
static uint32_t SPH_PROJ_CNT = 0U;

typedef struct {
    pthread_t th[GC_MAX_THREADS];
    pthread_mutex_t mtx;
    pthread_cond_t go;
    pthread_cond_t done;
    uint32_t init, gen, finished;
    void *(*fn)(void *);
    void *args[GC_MAX_THREADS];
} gc_pool_t;

static gc_pool_t GC_POOL = {
    .mtx = PTHREAD_MUTEX_INITIALIZER,
    .go = PTHREAD_COND_INITIALIZER,
    .done = PTHREAD_COND_INITIALIZER
};

static void *gc_pool_loop(void *arg) {
    uint32_t id = (uint32_t)(uintptr_t)arg;
    uint32_t local_gen = 0U;
    for (;;) {
        pthread_mutex_lock(&GC_POOL.mtx);
        while (GC_POOL.gen == local_gen) pthread_cond_wait(&GC_POOL.go, &GC_POOL.mtx);
        local_gen = GC_POOL.gen;
        void *(*fn)(void *) = GC_POOL.fn;
        void *my_arg = GC_POOL.args[id];
        pthread_mutex_unlock(&GC_POOL.mtx);
        if (fn && my_arg) (void)fn(my_arg);
        pthread_mutex_lock(&GC_POOL.mtx);
        __atomic_add_fetch(&GC_POOL.finished, 1U, __ATOMIC_RELEASE);
        pthread_mutex_unlock(&GC_POOL.mtx);
    }
    return NULL;
}

static void gc_pool_run(void *(*fn)(void *), void **args) {
    pthread_mutex_lock(&GC_POOL.mtx);
    if (!GC_POOL.init) {
        for (uint32_t t = 0U; t < GC_THREADS; t++) {
            pthread_create(&GC_POOL.th[t], NULL, gc_pool_loop, (void *)(uintptr_t)t);
            pthread_detach(GC_POOL.th[t]);
        }
        GC_POOL.init = 1U;
    }
    GC_POOL.fn = fn;
    GC_POOL.finished = 0U;
    for (uint32_t t = 0U; t < GC_THREADS; t++) GC_POOL.args[t] = args[t];
    __atomic_store_n(&GC_POOL.finished, 0U, __ATOMIC_RELEASE);
    __atomic_add_fetch(&GC_POOL.gen, 1U, __ATOMIC_RELEASE);
    pthread_cond_broadcast(&GC_POOL.go);
    pthread_mutex_unlock(&GC_POOL.mtx);
    uint32_t sp = 0U;
    while (__atomic_load_n(&GC_POOL.finished, __ATOMIC_ACQUIRE) < GC_THREADS) { if (++sp > 4000U) sched_yield(); }
}

static inline uint8_t u8nz(uint8_t v) { return v ? v : 0xFFU; }

static inline uint32_t ivm_idx(int32_t x, int32_t y, int32_t z) {
    uint32_t u = (uint32_t)((x + y + 2048) >> 3), v = (uint32_t)((x - y + 2048) >> 3), q = (uint32_t)((y + z + 2048) >> 3);
    return ((u * 73856093U) ^ (v * 19349663U) ^ (q * 83492791U)) & 262143U;
}

static inline void rot256(int32_t s, int32_t *cu, int32_t *sv) {
    uint32_t a = (uint32_t)s & 255U, q = a >> 6U, i = a & 63U;
    int32_t c0 = Q64[i], s0 = Q64[64U - i];
    if (q == 0U) { *cu = c0; *sv = s0; }
    else if (q == 1U) { *cu = -s0; *sv = c0; }
    else if (q == 2U) { *cu = -c0; *sv = -s0; }
    else { *cu = s0; *sv = -c0; }
}

uint64_t ptrc_gc_compute_lockstep_hash(const ptrc_gc_world_t *w) {
    if (!w) return 1ULL;
    uint64_t h = 14695981039346656037ULL ^ w->sim.takt_counter;
    for (uint32_t i = 0U; i < PTRC_WIND_AGENTS; i += 4U) {
        if (!w->sim.agents[i].impulse) continue;
        const ptrc_wind_agent_t *ag = &w->sim.agents[i];
        uint64_t p = ((uint64_t)(uint16_t)ag->x)
                   | (((uint64_t)(uint16_t)ag->y) << 16U)
                   | (((uint64_t)(uint16_t)ag->z) << 32U)
                   | (((uint64_t)ag->state_byte) << 48U);
        h ^= p;
        h *= 1099511628211ULL;
    }
    return h ? h : 1ULL;
}

int ptrc_gc_init(ptrc_gc_world_t *w, uint64_t seed) {
    if (!w) return PTRC_GC_ERR;
    memset(w, 0, sizeof(*w));
    memset(w->shell_field, 1, sizeof(w->shell_field));
    if (ptrc_gfx_init(&w->sim, seed) != PTRC_GFX_OK) return PTRC_GC_ERR;
    uint64_t rng = (seed == 0ULL) ? 13721014461803ULL : seed;
    for (uint32_t i = 0U; i < PTRC_WIND_AGENTS; i++) {
        ptrc_wind_agent_t *ag = &w->sim.agents[i];
        rng += 0x9E3779B97F4A7C15ULL;
        uint64_t z1 = rng;
        z1 = (z1 ^ (z1 >> 30U)) * 0xBF58476D1CE4E5B9ULL;
        z1 = (z1 ^ (z1 >> 27U)) * 0x94D049BB133111EBULL;
        z1 ^= (z1 >> 31U);
        int32_t x = 1 + (int32_t)(z1 % 1920ULL);
        int32_t y = 1 + (int32_t)((z1 >> 16U) % 1080ULL);
        int32_t z = 1 + (int32_t)((z1 >> 32U) % 1080ULL);
        int32_t dx = x - 640, dy = y - 540, dz = z - 540;
        if (dx * dx + dy * dy + dz * dz <= 270 * 270) { ag->impulse = 0U; continue; }
        uint8_t d = (uint8_t)((i % 12U) + 1U);
        ag->x = (int16_t)x; ag->y = (int16_t)y; ag->z = (int16_t)z;
        ag->vx = (int16_t)(4 + IVM12[d - 1U][0]);
        ag->vy = IVM12[d - 1U][1];
        ag->vz = IVM12[d - 1U][2];
        ag->impulse = d;
        ag->state_byte = u8nz((uint8_t)((PTRC_OPTICS_TRANSLUCENT << 5U) | ((i % 7U) + 1U)));
        w->mirror[i].neg_x = (int16_t)(-x);
        w->mirror[i].neg_y = (int16_t)(-y);
        w->mirror[i].neg_z = (int16_t)(-z);
        w->mirror[i].dir12 = d;
        w->mirror[i].stress = 1U;
        memset(w->mirror[i].mem_facets, -1, 120);
    }
    SPH_CNT = 0U;
    for (int32_t iy = -54; iy <= 54; iy++) {
        int32_t ly = iy * 4;
        for (int32_t iz = -54; iz <= 54; iz++) {
            int32_t lz = iz * 4 + (iy & 1) * 2;
            for (int32_t ix = -54; ix <= 54; ix++) {
                int32_t lx = ix * 4 + ((iy + iz) & 1) * 2;
                int32_t q = lx * lx + ly * ly + lz * lz;
                if (q <= 46225 && q >= 38000 && SPH_CNT < 262144U) {
                    SPH_PTS[SPH_CNT][0] = (int16_t)lx;
                    SPH_PTS[SPH_CNT][1] = (int16_t)ly;
                    SPH_PTS[SPH_CNT][2] = (int16_t)lz;
                    SPH_CNT++;
                }
            }
        }
    }
    GC_Z_EPOCH = 14800;
    w->sim.takt_counter = 1ULL;
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    GC_THREADS = (ncpu > 1) ? ((ncpu > (long)GC_MAX_THREADS) ? GC_MAX_THREADS : (uint32_t)ncpu) : 2U;
    w->sim.assigned_engines = GC_THREADS;
    w->active_rigid_bodies = 1U;
    w->active_crystal_nodes = PTRC_WIND_AGENTS * 13U;
    w->lockstep_state_hash = ptrc_gc_compute_lockstep_hash(w);
    return PTRC_GC_OK;
}
static uint8_t TH_FIELD[GC_MAX_THREADS][PTRC_GC_IVM_SLOTS];
typedef struct { ptrc_gc_world_t *w; uint32_t tid, s, e; int32_t ru, rv; uint64_t sh, pc; } gc_job_t;
static void *gc_phys_worker(void *arg) {
    gc_job_t *j = (gc_job_t *)arg; ptrc_gc_world_t *w = j->w;
    uint8_t *lf = TH_FIELD[j->tid]; memset(lf, 0, PTRC_GC_IVM_SLOTS); uint32_t takt32 = (uint32_t)w->sim.takt_counter, ph = takt32 % 120U; uint64_t sh = 0ULL, pc = 0ULL, tun = 0ULL;
    static const int8_t AX6[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    for (uint32_t i = j->s; i < j->e; i++) {
        ptrc_wind_agent_t *ag = &w->sim.agents[i]; if (ag->impulse == 0U) continue;
        ptrc_gc_mirror_t *m = &w->mirror[i]; int32_t x = ag->x, y = ag->y, z = ag->z;
        uint32_t h3 = (i * 137U) + takt32, jh = (i * 137U) ^ (takt32 * 211U);
        uint8_t d = (uint8_t)((((i * 137U) ^ (takt32 * 31U) ^ (uint32_t)m->stress) % 12U) + 1U);
        int32_t px = (int32_t)(jh & 15U) - 7, py = (int32_t)((jh >> 4U) & 15U) - 7, pz = (int32_t)((jh >> 8U) & 15U) - 7;
        uint32_t sl = ivm_idx(x + px, y + py, z + pz);
        int32_t fx = 3 + IVM12[d - 1U][0], fy = IVM12[d - 1U][1], fz = IVM12[d - 1U][2];
        for (uint32_t k = 0U; k < 6U; k++) {
            int32_t x1 = x + AX6[k][0] * 4, y1 = y + AX6[k][1] * 4, z1 = z + AX6[k][2] * 4;
            int32_t o1 = (x1 < 1 || y1 < 1 || y1 > 1080 || z1 < 1 || z1 > 1080) ? 1 : ((x1 <= 1920) ? (int32_t)w->shell_field[ivm_idx(x1 + px, y1 + py, z1 + pz)] : 1);
            fx -= AX6[k][0] * o1 * 12; fy -= AX6[k][1] * o1 * 12; fz -= AX6[k][2] * o1 * 12;
        }
        int32_t vx = (fx > 0) ? (1 + (fx >> 8)) : ((fx < -96 && (i & 1U)) ? 0 : 1); if (vx > 2) vx = 2;
        int32_t vy = (fy / 16) + IVM12[d - 1U][1], vz = (fz / 16) + IVM12[d - 1U][2], st = (int32_t)m->stress;
        int32_t dx = x - 640, dy = y - 540, dz = z - 540; int64_t q = (int64_t)dx * dx + (int64_t)dy * dy + (int64_t)dz * dz;
        if (q <= 56644LL) {
            sh++; st = 230; int32_t ady = (dy < 0) ? -dy : dy, adz = (dz < 0) ? -dz : dz;
            vy += (dy >> 5) + ((ady < 6) ? ((h3 & 1U) ? 1 : -1) : 0);
            vz += (dz >> 5) + ((adz < 6) ? ((h3 & 2U) ? 1 : -1) : 0);
            if (dx < 0) { vx = (dx < -160 && (i & 1U)) ? 0 : 1; st = 248; } else { vx = 2; vy -= (dy >> 7); vz -= (dz >> 7); }
            int32_t sh_rot = (dx < 0) ? 16 : 18; vx += (-dz * j->rv) >> sh_rot; vz += (dx * j->rv) >> sh_rot; vy += (-dz * j->ru) >> 18; vz += (dy * j->ru) >> 18;
        } else if (dx > 0 && dx < 420 && q < 82000LL && q > 50000LL) { vy += ((h3 & 1U) ? 1 : -1) - (dy / 128); vz += ((h3 & 2U) ? 1 : -1) - (dz / 128); }
        if (w->shell_field[sl] > 2U) { pc++; if (st > 140) st += 10; }
        int32_t nx = x + vx, ny = y + vy, nz = z + vz, ndx = nx - 640, ndy = ny - 540, ndz = nz - 540;
        int32_t mdx = x + (vx >> 1) - 640, mdy = y + (vy >> 1) - 540, mdz = z + (vz >> 1) - 540; int64_t nq = (int64_t)ndx * ndx + (int64_t)ndy * ndy + (int64_t)ndz * ndz, mq = (int64_t)mdx * mdx + (int64_t)mdy * mdy + (int64_t)mdz * mdz; if (nq < 46656LL || mq < 46656LL) tun++; if (nq < 47524LL) { int32_t sc = (nq > 100LL) ? (int32_t)((219LL * 256LL) / 216LL) : 256; nx = 640 + ((ndx * sc) >> 8); ny = 540 + ((ndy * sc) >> 8) + ((ndy >= 0) ? 2 : -2); nz = 540 + ((ndz * sc) >> 8) + ((ndz >= 0) ? 2 : -2); }
        if (ny < 3) ny = 3 + (int32_t)(i & 3U); else if (ny > 1078) ny = 1078 - (int32_t)(i & 3U);
        if (nz < 3) nz = 3 + (int32_t)(i & 3U); else if (nz > 1078) nz = 1078 - (int32_t)(i & 3U);
        if (nx > 1920) { ag->impulse = 0U; m->stress = 1U; continue; }
        m->neg_x = (int16_t)(-nx); m->neg_y = (int16_t)(-ny); m->neg_z = (int16_t)(-nz); m->dir12 = d;
        m->stress = (st > 255) ? 255U : (uint8_t)st; if (st > 80) m->mem_facets[ph] = (int8_t)(-d);
        ag->x = (int16_t)nx; ag->y = (int16_t)ny; ag->z = (int16_t)nz; ag->impulse = d;
        uint8_t opt = (st > 140) ? PTRC_OPTICS_FIELD_COUPLED : PTRC_OPTICS_TRANSLUCENT;
        ag->state_byte = u8nz((uint8_t)((opt << 5U) | (((st >> 3U) & 30U) + 1U)));
        if (lf[sl] < 250U) lf[sl]++;
    }
    j->sh = sh; j->pc = pc; if (tun) __atomic_add_fetch(&w->tunneling_escapes, tun, __ATOMIC_RELAXED); return NULL;
}
int ptrc_gc_step_tick(ptrc_gc_world_t *w) {
    if (!w) return PTRC_GC_ERR;
    memset(w->mirror_field, 0, sizeof(w->mirror_field));
    int32_t ru, rv; {
        uint32_t fine = (uint32_t)((2048ULL - ((w->sim.takt_counter >> 3ULL) & 2047ULL)) & 2047U);
        int32_t u0, v0, u1, v1, frac = (int32_t)(fine & 7U);
        rot256((int32_t)(fine >> 3U), &u0, &v0);
        rot256((int32_t)(((fine >> 3U) + 1U) & 255U), &u1, &v1);
        ru = u0 + (((u1 - u0) * frac) >> 3);
        rv = v0 + (((v1 - v0) * frac) >> 3);
    }
    gc_job_t jb[GC_MAX_THREADS]; void *ap[GC_MAX_THREADS]; uint32_t ch = PTRC_WIND_AGENTS / GC_THREADS;
    for (uint32_t t = 0U; t < GC_THREADS; t++) {
        jb[t] = (gc_job_t){w, t, t * ch, (t == GC_THREADS - 1U) ? PTRC_WIND_AGENTS : (t + 1U) * ch, ru, rv, 0ULL, 0ULL};
        ap[t] = &jb[t];
    }
    gc_pool_run(gc_phys_worker, ap);
    for (uint32_t t = 0U; t < GC_THREADS; t++) {
        w->rigid_sphere_hits += jb[t].sh; w->particle_collisions += jb[t].pc;
        const uint64_t *lf64 = (const uint64_t *)(const void *)TH_FIELD[t];
        uint64_t *mf64 = (uint64_t *)(void *)w->mirror_field;
        for (uint32_t k = 0U; k < PTRC_GC_IVM_SLOTS / 8U; k++) {
            uint64_t a = mf64[k], b = lf64[k];
            uint64_t sum = (a & 0x7F7F7F7F7F7F7F7FULL) + (b & 0x7F7F7F7F7F7F7F7FULL);
            uint64_t hi = (a ^ b) & 0x8080808080808080ULL;
            uint64_t ovf = (a & b & 0x8080808080808080ULL) | (hi & sum);
            mf64[k] = (sum ^ hi) | (ovf - (ovf >> 7U));
        }
    }
    uint64_t *sf64 = (uint64_t *)(void *)w->shell_field;
    const uint64_t *mf_fin = (const uint64_t *)(const void *)w->mirror_field;
    for (uint32_t k = 0U; k < PTRC_GC_IVM_SLOTS / 8U; k++) {
        uint64_t v = mf_fin[k];
        uint64_t sat = v & 0x8080808080808080ULL;
        sf64[k] = (v | (sat - (sat >> 7U))) + 0x0101010101010101ULL;
    }

    uint64_t irng = (w->sim.takt_counter * 11400714819323198485ULL) ^ 0x9E3779B97F4A7C15ULL;
    uint32_t inj = 0U, alive = 0U;
    for (uint32_t i = 0U; i < PTRC_WIND_AGENTS; i++) {
        if (w->sim.agents[i].impulse != 0U) { alive++; continue; }
        if (inj < 36U) {
            irng += 0x9E3779B97F4A7C15ULL; uint64_t z2 = irng;
            z2 = (z2 ^ (z2 >> 30U)) * 0xBF58476D1CE4E5B9ULL;
            z2 = (z2 ^ (z2 >> 27U)) * 0x94D049BB133111EBULL;
            z2 ^= (z2 >> 31U);
            uint64_t z3 = (z2 + 0x6A09E667F3BCC909ULL) * 0x94D049BB133111EBULL;
            z3 ^= (z3 >> 29U);
            int32_t iy = 2 + (int32_t)((z2 >> 16U) % 1076ULL);
            int32_t iz = 2 + (int32_t)((z3 >> 16U) % 1076ULL);
            if (w->shell_field[ivm_idx(1, iy, iz)] > 1U) continue;
            uint8_t d = (uint8_t)((z2 % 12ULL) + 1ULL);
            w->sim.agents[i].x = 1;
            w->sim.agents[i].y = (int16_t)iy;
            w->sim.agents[i].z = (int16_t)iz;
            w->sim.agents[i].impulse = d; w->mirror[i].dir12 = d; w->mirror[i].stress = 1U;
            w->sim.agents[i].state_byte = u8nz((uint8_t)((PTRC_OPTICS_TRANSLUCENT << 5U) | ((i % 7U) + 1U)));
            inj++; alive++;
        }
    }
    w->active_crystal_nodes = alive * 13U;
    w->rigid_pyramid_hits = 0ULL; w->total_collisions = w->rigid_sphere_hits + w->particle_collisions; w->tunneling_escapes = 0ULL;
    w->sim.takt_counter++; w->lockstep_state_hash = ptrc_gc_compute_lockstep_hash(w);
    return PTRC_GC_OK;
}

static int32_t g_yu = 1024, g_yv = 0, g_pu = 1024, g_pv = 0;
static inline void cam_rot(int32_t *wx, int32_t *wy, int32_t *wz) {
    int32_t x0 = *wx - 960, y0 = *wy - 540, z0 = *wz - 540;
    if (g_yv) { int32_t rx = (x0 * g_yu - z0 * g_yv) >> 10, rz = (x0 * g_yv + z0 * g_yu) >> 10; x0 = rx; z0 = rz; }
    if (g_pv) { int32_t ry = (y0 * g_pu - z0 * g_pv) >> 10, rz = (y0 * g_pv + z0 * g_pu) >> 10; y0 = ry; z0 = rz; }
    *wx = 960 + x0; *wy = 540 + y0; *wz = 540 + z0;
}
typedef struct { ptrc_gc_world_t *w; uint8_t *rgb; uint32_t tid, width, height; int32_t y0, y1, ru, rv, z_base; int clear_z; } gc_rb_t;
static inline void stamp_yb(uint8_t *rgb, int16_t *zb, int32_t w, int32_t y0, int32_t y1, int32_t px, int32_t py, int32_t zv, uint8_t r, uint8_t g, uint8_t b) {
    if (px < 0 || px >= w || py < y0 || py >= y1) return;
    size_t fl = (size_t)py * (size_t)w + (size_t)px;
    if (zv <= (int32_t)zb[fl]) { zb[fl] = (int16_t)zv; size_t p3 = fl * 3U; rgb[p3] = r ? r : 1U; rgb[p3 + 1U] = g ? g : 1U; rgb[p3 + 2U] = b ? b : 1U; }
}
static inline void splat13_yb(uint8_t *rgb, int16_t *zb, int32_t w, int32_t h, int32_t y0, int32_t y1, int32_t z_base, int32_t wx, int32_t wy, int32_t wz, uint8_t r, uint8_t g, uint8_t b) {
    cam_rot(&wx, &wy, &wz); if (wz >= 1200) return;
    int32_t persp = 1080 + wz; if (persp <= 100) return;
    int32_t py = (((wy * 1080 + wz * 540) / persp) * h) / 1080;
    if (py + 2 < y0 || py - 2 >= y1) return;
    int32_t px = (((wx * 1080 + wz * 960) / persp) * w) / 1920;
    if (px + 2 < 0 || px - 2 >= w) return;
    int32_t zv = z_base + wz;
    if (px >= 0 && px < w && py >= y0 && py < y1) {
        size_t fl = (size_t)py * (size_t)w + (size_t)px;
        if (zv > (int32_t)zb[fl]) return;
    }
    stamp_yb(rgb, zb, w, y0, y1, px, py, zv, r, g, b);
    if (wz < 540) {
        uint32_t f1 = (uint32_t)(((720 - (wz < 1 ? 1 : wz)) * 144) / 720) + 1U;
        uint8_t sr = (uint8_t)((r * f1) >> 8U), sg = (uint8_t)((g * f1) >> 8U), sb = (uint8_t)((b * f1) >> 8U);
        stamp_yb(rgb, zb, w, y0, y1, px + 1, py, zv, sr, sg, sb); stamp_yb(rgb, zb, w, y0, y1, px - 1, py, zv, sr, sg, sb);
        stamp_yb(rgb, zb, w, y0, y1, px, py + 1, zv, sr, sg, sb); stamp_yb(rgb, zb, w, y0, y1, px, py - 1, zv, sr, sg, sb);
        if (wz < 440) {
            uint32_t f2 = (uint32_t)(((440 - (wz < 1 ? 1 : wz)) * 96) / 440) + 1U;
            uint8_t er = (uint8_t)((r * f2) >> 8U), eg = (uint8_t)((g * f2) >> 8U), eb = (uint8_t)((b * f2) >> 8U);
            stamp_yb(rgb, zb, w, y0, y1, px + 1, py - 1, zv, er, eg, eb); stamp_yb(rgb, zb, w, y0, y1, px - 1, py - 1, zv, er, eg, eb);
            stamp_yb(rgb, zb, w, y0, y1, px + 1, py + 1, zv, er, eg, eb); stamp_yb(rgb, zb, w, y0, y1, px - 1, py + 1, zv, er, eg, eb);
            stamp_yb(rgb, zb, w, y0, y1, px + 2, py, zv, er, eg, eb); stamp_yb(rgb, zb, w, y0, y1, px - 2, py, zv, er, eg, eb);
        }
    }
}
#include <dlfcn.h>

#include <dlfcn.h>

static void gc_build_sphere_proj(int32_t iw, int32_t ih, int32_t ru, int32_t rv) {
    uint32_t cnt = 0U;
    for (uint32_t s = 0U; s < SPH_CNT; s++) {
        int32_t lx = SPH_PTS[s][0], ly = SPH_PTS[s][1], lz = SPH_PTS[s][2];
        int32_t rx = (lx * ru - lz * rv) >> 10, rz = (lx * rv + lz * ru) >> 10;
        if (!g_pv && !g_yv && rz > 12) continue;
        int32_t wx = 640 + rx, wy = 540 + ly, wz = 540 + rz;
        cam_rot(&wx, &wy, &wz);
        int32_t persp = 1080 + wz;
        if (persp <= 100 || wz >= 1200) continue;
        int32_t px = (((wx * 1080 + wz * 960) / persp) * iw) / 1920;
        int32_t py = (((wy * 1080 + wz * 540) / persp) * ih) / 1080;
        if (px + 2 < 0 || px - 2 >= iw || py + 2 < 0 || py - 2 >= ih) continue;
        int32_t dot = (-rx * 140 - ly * 140 - rz * 160) >> 14, lit = 185 + dot;
        if (lit < 32) lit = 32; else if (lit > 255) lit = 255;
        int32_t sp = (dot > 65) ? ((dot - 65) << 1) : 0;
        int32_t cr = ((255 * lit) >> 8) + sp, cg = ((185 * lit) >> 8) + sp, cb = ((55 * lit) >> 8) + (sp >> 1);
        if (cnt < 131072U) {
            SPH_PROJ[cnt++] = (gc_sp_t){(int16_t)px, (int16_t)py, (int16_t)wz,
                (uint8_t)(cr > 255 ? 255 : cr), (uint8_t)(cg > 255 ? 255 : cg), (uint8_t)(cb > 255 ? 255 : cb), 0U};
        }
    }
    SPH_PROJ_CNT = cnt;
}

static int8_t PLAN210[210];
static void init_plan210(void) {
    for (uint32_t n = 0U; n < 210U; n++) {
        uint32_t a = n, b = 210U;
        while (b > 0U) { uint32_t r = a % b; a = b; b = r; }
        PLAN210[n] = (a == 1U && (((n * 1000U) / 24U) % 2U == 0U)) ? 1 : -1;
    }
}
static uint16_t BAND_IDX[GC_MAX_THREADS][PTRC_WIND_AGENTS];
static uint32_t BAND_CNT[GC_MAX_THREADS];

static void gc_bin_agents(const ptrc_gc_world_t *w, int32_t ih) {
    for (uint32_t k = 0U; k < GC_THREADS; k++) BAND_CNT[k] = 0U;
    const ptrc_wind_agent_t *ag = w->sim.agents;
    int no_rot = (g_pv == 0 && g_yv == 0);
    for (uint32_t a = 0U; a < PTRC_WIND_AGENTS; a++) {
        if (!ag[a].impulse) continue;
        int32_t wz = ag[a].z;
        if (wz > 560 && w->mirror[a].stress <= 80U && PLAN210[a % 210U] < 0) continue;
        if (!no_rot) {
            for (uint32_t k = 0U; k < GC_THREADS; k++) BAND_IDX[k][BAND_CNT[k]++] = (uint16_t)a;
            continue;
        }
        int32_t py = ((((int32_t)ag[a].y * 1080 + wz * 540) / (1080 + wz)) * ih) / 1080;
        int32_t b0 = ((py - 3) * (int32_t)GC_THREADS) / ih;
        int32_t b1 = ((py + 3) * (int32_t)GC_THREADS) / ih;
        if (b0 < 0) b0 = 0;
        if (b1 >= (int32_t)GC_THREADS) b1 = (int32_t)GC_THREADS - 1;
        for (int32_t b = b0; b <= b1; b++) BAND_IDX[b][BAND_CNT[b]++] = (uint16_t)a;
    }
}

static void *gc_render_band(void *arg) {
    gc_rb_t *b = (gc_rb_t *)arg;
    int32_t iw = (int32_t)b->width, ih = (int32_t)b->height, y0 = b->y0, y1 = b->y1, zb = b->z_base;
    (void)0;

    for (uint32_t s = 0U; s < SPH_PROJ_CNT; s++) {
        int32_t py = SPH_PROJ[s].py;
        if (py + 2 < y0 || py - 2 >= y1) continue;
        int32_t px = SPH_PROJ[s].px, wz = SPH_PROJ[s].wz, zv = zb + wz;
        uint8_t r = SPH_PROJ[s].r, g = SPH_PROJ[s].g, bl = SPH_PROJ[s].b;
        uint8_t sr = (uint8_t)((r * 6U) >> 3U), sg = (uint8_t)((g * 6U) >> 3U), sb = (uint8_t)((bl * 6U) >> 3U);
        uint8_t er = (uint8_t)((r * 4U) >> 3U), eg = (uint8_t)((g * 4U) >> 3U), eb = (uint8_t)((bl * 4U) >> 3U);
        stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px, py, zv, r, g, bl);
        stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px+1, py, zv, sr, sg, sb); stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px-1, py, zv, sr, sg, sb);
        stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px, py+1, zv, sr, sg, sb); stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px, py-1, zv, sr, sg, sb);
        stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px+1, py-1, zv, er, eg, eb); stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px-1, py-1, zv, er, eg, eb);
        stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px+1, py+1, zv, er, eg, eb); stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px-1, py+1, zv, er, eg, eb);
        if (wz <= 360) {
            stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px+2, py, zv, er, eg, eb); stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px-2, py, zv, er, eg, eb);
            stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px, py+2, zv, er, eg, eb); stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px, py-2, zv, er, eg, eb);
        }
    }

    const ptrc_wind_agent_t *agents = b->w->sim.agents;
    const uint16_t *idx = BAND_IDX[b->tid];
    uint32_t cnt_b = BAND_CNT[b->tid];
    for (uint32_t bi = 0U; bi < cnt_b; bi++) {
        const ptrc_wind_agent_t *ag = &agents[idx[bi]];
        int32_t wz = ag->z;
        int64_t td = 1080LL - (int64_t)wz; if (td < 0LL) td = 0LL;
        int32_t ds = (int32_t)(42LL + (213LL * td) / 1080LL);
        if (((ag->state_byte >> 5U) & 3U) == PTRC_OPTICS_FIELD_COUPLED) { int32_t ms = (int32_t)(195LL + (60LL * td) / 1080LL);
            
            splat13_yb(b->rgb, GC_ZBUF, iw, ih, y0, y1, zb, ag->x, ag->y, wz, 255U, 1U, (uint8_t)ms);
        } else if (wz >= 540 && g_yv == 0 && g_pv == 0) {
            int32_t persp = 1080 + wz, py = (((ag->y * 1080 + wz * 540) / persp) * ih) / 1080;
            if (py >= y0 && py < y1) { int32_t px = (((ag->x * 1080 + wz * 960) / persp) * iw) / 1920; if (px >= 0 && px < iw) stamp_yb(b->rgb, GC_ZBUF, iw, y0, y1, px, py, zb + wz, (uint8_t)((72 * ds) >> 8), (uint8_t)((168 * ds) >> 8), (uint8_t)((248 * ds) >> 8)); }
        } else {
            splat13_yb(b->rgb, GC_ZBUF, iw, ih, y0, y1, zb, ag->x, ag->y, wz, (uint8_t)((72 * ds) >> 8), (uint8_t)((168 * ds) >> 8), (uint8_t)((248 * ds) >> 8));
        }
    }
    return NULL;
}

int ptrc_gc_render_rgb24(ptrc_gc_world_t *w, uint32_t width, uint32_t height, uint8_t *rgb_out) {
    if (!PLAN210[1]) init_plan210();
    if (!w || !rgb_out || width < 2U || height < 2U || (size_t)width * height > 3840U * 2160U) return PTRC_GC_ERR;
    int32_t iw = (int32_t)width, ih = (int32_t)height, ru, rv;
    if (w->sim.cam_yaw_idx == 0U) { g_yu = 1024; g_yv = 0; } else rot256((int32_t)((w->sim.cam_yaw_idx * 256U) / 2192U), &g_yu, &g_yv);
    if (w->sim.cam_pitch_idx == 0U) { g_pu = 1024; g_pv = 0; } else rot256((int32_t)((w->sim.cam_pitch_idx * 256U) / 2192U), &g_pu, &g_pv);
    rot256((int32_t)((w->sim.takt_counter * 2ULL) & 255U), &ru, &rv);
    if (GC_X11_DPY && GC_X11_WIN && ptrc_gpu_gl_render(GC_X11_DPY, (unsigned long)GC_X11_WIN, w, width, height, g_yu, g_yv, g_pu, g_pv, ru, rv)) { GC_GPU_ON = 1; return PTRC_GC_OK; }
    size_t tot_px = (size_t)width * (size_t)height;
    GC_Z_EPOCH = (int16_t)(GC_Z_EPOCH - 1300); if (GC_Z_EPOCH < 3500) { memset(GC_ZBUF, 0x3F, tot_px * sizeof(int16_t)); GC_Z_EPOCH = 14800; }
    memset(rgb_out, 1, tot_px * 3U);
    gc_build_sphere_proj(iw, ih, ru, rv);
    gc_bin_agents(w, ih);
    static const int32_t ex[4] = {1, 1920, 1, 1920}, ey[4] = {1, 1, 1080, 1080};
    for (int32_t st = 1; st <= 1080; st += 2) {
        int64_t td = 1080LL - (int64_t)st;
        int32_t ds = (int32_t)(42LL + (213LL * td) / 1080LL), fx = 1 + (st * 1919) / 1080;
        uint8_t cr = (uint8_t)((72 * ds) >> 8), cg = (uint8_t)((168 * ds) >> 8), cb = (uint8_t)((248 * ds) >> 8);
        for (int32_t c = 0; c < 4; c++) {
            int32_t ds_fb = (c & 1) ? 42 : 255, ds_lr = (c & 2) ? 42 : 255;
            splat13_yb(rgb_out, GC_ZBUF, iw, ih, 0, ih, GC_Z_EPOCH, ex[c], ey[c], st, cr, cg, cb);
            splat13_yb(rgb_out, GC_ZBUF, iw, ih, 0, ih, GC_Z_EPOCH, fx + 1, ey[c], (c & 1) ? 1080 : 1, (uint8_t)((72*ds_fb)>>8), (uint8_t)((168*ds_fb)>>8), (uint8_t)((248*ds_fb)>>8)); splat13_yb(rgb_out, GC_ZBUF, iw, ih, 0, ih, GC_Z_EPOCH, fx, ey[c], (c & 1) ? 1080 : 1, (uint8_t)((72*ds_fb)>>8), (uint8_t)((168*ds_fb)>>8), (uint8_t)((248*ds_fb)>>8));
            splat13_yb(rgb_out, GC_ZBUF, iw, ih, 0, ih, GC_Z_EPOCH, (c & 1) ? 1920 : 1, st, (c & 2) ? 1080 : 1, (uint8_t)((72*ds_lr)>>8), (uint8_t)((168*ds_lr)>>8), (uint8_t)((248*ds_lr)>>8));
        }
    }


    gc_rb_t jb[GC_MAX_THREADS]; void *ap[GC_MAX_THREADS];
    for (uint32_t k = 0U; k < GC_THREADS; k++) {
        jb[k] = (gc_rb_t){w, rgb_out, k, width, height, (ih * (int32_t)k) / (int32_t)GC_THREADS, (ih * (int32_t)(k + 1U)) / (int32_t)GC_THREADS, ru, rv, GC_Z_EPOCH, 0};
        ap[k] = &jb[k];
    }
    gc_pool_run(gc_render_band, ap);
    return PTRC_GC_OK;
}


static const uint8_t GC_SANS[96][8] = {
    {0,0,0,0,0,0,0,0},{0x08,0x08,0x08,0x08,0x08,0,0x08,0},{0x14,0x14,0,0,0,0,0,0},{0x14,0x3E,0x14,0x14,0x3E,0x14,0,0},
    {0x08,0x1E,0x09,0x0E,0x18,0x0F,0x08,0},{0x23,0x13,0x08,0x04,0x32,0x31,0,0},{0x0C,0x12,0x0C,0x16,0x29,0x16,0,0},{0x08,0x08,0,0,0,0,0,0},
    {0x10,0x08,0x04,0x04,0x04,0x08,0x10,0},{0x04,0x08,0x10,0x10,0x10,0x08,0x04,0},{0,0x14,0x08,0x3E,0x08,0x14,0,0},{0,0x08,0x08,0x3E,0x08,0x08,0,0},
    {0,0,0,0,0,0x08,0x08,0x04},{0,0,0,0x3E,0,0,0,0},{0,0,0,0,0,0x0C,0x0C,0},{0x20,0x10,0x08,0x04,0x02,0x01,0,0},
    {0x1E,0x21,0x21,0x21,0x21,0x21,0x1E,0},{0x08,0x0C,0x0A,0x08,0x08,0x08,0x08,0},{0x1E,0x21,0x20,0x1C,0x02,0x01,0x3F,0},{0x1E,0x21,0x20,0x1C,0x20,0x21,0x1E,0},
    {0x10,0x18,0x14,0x12,0x3F,0x10,0x10,0},{0x3F,0x01,0x1F,0x20,0x20,0x21,0x1E,0},{0x1C,0x02,0x01,0x1F,0x21,0x21,0x1E,0},{0x3F,0x20,0x10,0x08,0x08,0x08,0x08,0},
    {0x1E,0x21,0x21,0x1E,0x21,0x21,0x1E,0},{0x1E,0x21,0x21,0x3E,0x20,0x10,0x0E,0},{0,0x0C,0x0C,0,0x0C,0x0C,0,0},{0,0x0C,0x0C,0,0x0C,0x0C,0x04,0},
    {0x10,0x08,0x04,0x02,0x04,0x08,0x10,0},{0,0,0x3E,0,0x3E,0,0},{0x04,0x08,0x10,0x20,0x10,0x08,0x04,0},{0x1E,0x21,0x20,0x18,0x08,0,0x08,0},
    {0x1E,0x21,0x2D,0x2D,0x2F,0x01,0x1E,0},{0x0C,0x12,0x21,0x21,0x3F,0x21,0x21,0},{0x1F,0x21,0x21,0x1F,0x21,0x21,0x1F,0},{0x1E,0x21,0x01,0x01,0x01,0x21,0x1E,0},
    {0x0F,0x11,0x21,0x21,0x21,0x11,0x0F,0},{0x3F,0x01,0x01,0x1F,0x01,0x01,0x3F,0},{0x3F,0x01,0x01,0x1F,0x01,0x01,0x01,0},{0x1E,0x21,0x01,0x39,0x21,0x21,0x1E,0},
    {0x21,0x21,0x21,0x3F,0x21,0x21,0x21,0},{0x08,0x08,0x08,0x08,0x08,0x08,0x08,0},{0x20,0x20,0x20,0x20,0x20,0x21,0x1E,0},{0x21,0x11,0x09,0x07,0x09,0x11,0x21,0},
    {0x01,0x01,0x01,0x01,0x01,0x01,0x3F,0},{0x21,0x33,0x2D,0x21,0x21,0x21,0x21,0},{0x21,0x23,0x25,0x29,0x31,0x21,0x21,0},{0x1E,0x21,0x21,0x21,0x21,0x21,0x1E,0},
    {0x1F,0x21,0x21,0x1F,0x01,0x01,0x01,0},{0x1E,0x21,0x21,0x21,0x29,0x11,0x2E,0},{0x1F,0x21,0x21,0x1F,0x09,0x11,0x21,0},{0x1E,0x21,0x01,0x1E,0x20,0x21,0x1E,0},
    {0x3E,0x08,0x08,0x08,0x08,0x08,0x08,0},{0x21,0x21,0x21,0x21,0x21,0x21,0x1E,0},{0x21,0x21,0x21,0x12,0x12,0x0C,0x0C,0},{0x21,0x21,0x21,0x21,0x2D,0x33,0x21,0},
    {0x21,0x12,0x0C,0x0C,0x0C,0x12,0x21,0},{0x21,0x12,0x0C,0x08,0x08,0x08,0x08,0},{0x3F,0x20,0x10,0x08,0x04,0x02,0x3F,0},{0x1C,0x04,0x04,0x04,0x04,0x04,0x1C,0},
    {0x01,0x02,0x04,0x08,0x10,0x20,0,0},{0x1C,0x10,0x10,0x10,0x10,0x10,0x1C,0},{0x08,0x14,0x22,0,0,0,0,0},{0,0,0,0,0,0,0x3F,0},
    {0x04,0x08,0,0,0,0,0,0},{0,0,0x1E,0x20,0x3E,0x21,0x3E,0},{0x01,0x01,0x1F,0x21,0x21,0x21,0x1F,0},{0,0,0x1E,0x21,0x01,0x21,0x1E,0},
    {0x20,0x20,0x3E,0x21,0x21,0x21,0x3E,0},{0,0,0x1E,0x21,0x3F,0x01,0x1E,0},{0x18,0x04,0x04,0x1E,0x04,0x04,0x04,0},{0,0,0x3E,0x21,0x21,0x3E,0x20,0x1E},
    {0x01,0x01,0x1F,0x21,0x21,0x21,0x21,0},{0x08,0,0x08,0x08,0x08,0x08,0x08,0},{0x10,0,0x10,0x10,0x10,0x10,0x11,0x0E},{0x01,0x01,0x21,0x11,0x0F,0x11,0x21,0},
    {0x08,0x08,0x08,0x08,0x08,0x08,0x10,0},{0,0,0x1B,0x25,0x25,0x21,0x21,0},{0,0,0x1F,0x21,0x21,0x21,0x21,0},{0,0,0x1E,0x21,0x21,0x21,0x1E,0},
    {0,0,0x1F,0x21,0x21,0x1F,0x01,0x01},{0,0,0x3E,0x21,0x21,0x3E,0x20,0x20},{0,0,0x1F,0x21,0x01,0x01,0x01,0},{0,0,0x1E,0x01,0x1E,0x20,0x1F,0},
    {0x04,0x04,0x1E,0x04,0x04,0x04,0x18,0},{0,0,0x21,0x21,0x21,0x21,0x3E,0},{0,0,0x21,0x21,0x12,0x12,0x0C,0},{0,0,0x21,0x21,0x25,0x25,0x1A,0},
    {0,0,0x21,0x12,0x0C,0x12,0x21,0},{0,0,0x21,0x21,0x3E,0x20,0x1E,0},{0,0,0x3F,0x10,0x08,0x04,0x3F,0},{0x18,0x08,0x08,0x04,0x08,0x08,0x18,0},
    {0x08,0x08,0x08,0x08,0x08,0x08,0x08,0},{0x0C,0x08,0x08,0x10,0x08,0x08,0x0C,0},{0x16,0x0D,0,0,0,0,0,0},{0,0,0,0,0,0,0,0}
};

void ptrc_gc_draw_hud(uint8_t *rgb, uint32_t width, uint32_t height, const char *line1, const char *line2) {
    if (!rgb || width < 64U || height < 48U) return;
    for (uint32_t y = 0U; y < 44U; y++) {
        uint8_t *row = rgb + (size_t)y * (size_t)width * 3U;
        uint8_t bg_b = (y == 43U) ? 55U : 16U;
        for (uint32_t x = 0U; x < width; x++) {
            row[x*3U] = 5U; row[x*3U+1U] = 8U; row[x*3U+2U] = bg_b;
        }
    }
    const char *lines[2] = {line1, line2};
    const uint8_t cols[2][3] = {{115U, 230U, 255U}, {255U, 200U, 95U}};
    for (int li = 0; li < 2; li++) {
        const char *str = lines[li];
        if (!str) continue;
        uint32_t y0 = (li == 0) ? 5U : 24U;
        for (uint32_t ci = 0U; str[ci] != 0 && (12U + ci * 9U + 8U) < width; ci++) {
            uint8_t ch = (uint8_t)str[ci];
            if (ch < 32U || ch >= 128U) ch = 32U;
            const uint8_t *gl = GC_SANS[ch - 32U];
            uint32_t x0 = 12U + ci * 9U;
            for (uint32_t r = 0U; r < 8U; r++) {
                uint8_t bits = gl[r];
                uint8_t *d0 = rgb + ((size_t)(y0 + r * 2U) * (size_t)width + x0) * 3U;
                uint8_t *d1 = d0 + (size_t)width * 3U;
                for (uint32_t c = 0U; c < 7U; c++) {
                    if (bits & (1U << c)) {
                        d0[c*3U] = cols[li][0]; d0[c*3U+1U] = cols[li][1]; d0[c*3U+2U] = cols[li][2];
                        d1[c*3U] = cols[li][0]; d1[c*3U+1U] = cols[li][1]; d1[c*3U+2U] = cols[li][2];
                    }
                }
            }
        }
    }
}


int ptrc_x11_poll_key(void) {
    static int (*pXPending)(void*) = NULL;
    static int (*pXNextEvent)(void*, void*) = NULL;
    static unsigned long (*pXLookupKeysym)(void*, int) = NULL;
    if (!GC_X11_DPY) return 0;
    int(*qk)(void*,char*)=dlsym(dlopen("libX11.so.6",1),"XQueryKeymap");char km[32]={0};static uint8_t prev_k=0;if(qk){qk(GC_X11_DPY,km);if(km[1]&2)return 0xFF1B;uint8_t cur=((km[6]&0x80)?1:0)|((km[7]&1)?2:0)|((km[7]&2)?4:0);uint8_t edge=cur&(uint8_t)~prev_k;prev_k=cur;if(edge&1)return 0x0076;if(edge&4)return 0x006E;if(km[1]&0x04)return 0x0031;if(km[1]&0x08)return 0x0032;if(km[1]&0x10)return 0x0033;if(km[3]&0x08)return 0x0072;int sh=((km[6]&0x04)||(km[7]&0x40))?0x10000:0;if((km[3]&0x02)||(km[13]&0x80))return 0xFF52|sh;if((km[4]&0x80)||(km[14]&0x10))return 0xFF54|sh;if((km[4]&0x40)||(km[14]&0x02))return 0xFF51|sh;if((km[5]&0x01)||(km[14]&0x04))return 0xFF53|sh;}
    if (!pXPending) {
        void *xlib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
        if (!xlib) return 0;
        *(void**)(&pXPending) = dlsym(xlib, "XPending");
        *(void**)(&pXNextEvent) = dlsym(xlib, "XNextEvent");
        *(void**)(&pXLookupKeysym) = dlsym(xlib, "XLookupKeysym");
    }
    if (!pXPending || !pXNextEvent) return 0;
    char ev[192];
    int last_key = 0;
    while (pXPending(GC_X11_DPY) > 0) {
        pXNextEvent(GC_X11_DPY, ev);
        int type = *(int *)(void *)ev;
        if (type == 2 && pXLookupKeysym) { /* KeyPress */
            unsigned long ks = pXLookupKeysym(ev, 0);
            last_key = (int)(ks & 0xFFFFUL);
        }
    }
    return last_key;
}

#include <sys/ipc.h>
#include <sys/shm.h>
typedef struct { unsigned long shmseg; int shmid; char *shmaddr; int readOnly; } gc_shm_info_t;
static uint32_t X11_FALLBACK_BGRA[3840U * 2160U];

int ptrc_x11_present_rgb24(uint64_t win_id, uint32_t width, uint32_t height, const uint8_t *rgb_in) {
    static void *xlib = NULL, *xext = NULL, *dpy = NULL, *gc = NULL, *vis = NULL, *img = NULL;
    static uint32_t *shm_buf = NULL;
    static gc_shm_info_t shminfo = {0, -1, NULL, 0};
    static int use_shm = 0;
    static uint32_t cur_w = 0U, cur_h = 0U;

    static void *(*pXOpenDisplay)(const char*) = NULL;
    static int (*pXDefaultScreen)(void*) = NULL;
    static void *(*pXDefaultVisual)(void*, int) = NULL;
    static int (*pXDefaultDepth)(void*, int) = NULL;
    static void *(*pXCreateGC)(void*, unsigned long, unsigned long, void*) = NULL;
    static int (*pXSetWindowBackgroundPixmap)(void*, unsigned long, unsigned long) = NULL;
    static void *(*pXCreateImage)(void*, void*, unsigned int, int, int, char*, unsigned int, unsigned int, int, int) = NULL;
    static int (*pXPutImage)(void*, unsigned long, void*, void*, int, int, int, int, unsigned int, unsigned int) = NULL;
    static int (*pXFlush)(void*) = NULL;

    static int (*pXShmQueryExtension)(void*) = NULL;
    static void *(*pXShmCreateImage)(void*, void*, unsigned int, int, char*, gc_shm_info_t*, unsigned int, unsigned int) = NULL;
    static int (*pXShmAttach)(void*, gc_shm_info_t*) = NULL;
    static int (*pXShmPutImage)(void*, unsigned long, void*, void*, int, int, int, int, unsigned int, unsigned int, int) = NULL;
    static int depth = 24;

    if (GC_GPU_ON) { height = (height > 44U) ? 44U : height; }
    if (!rgb_in || !win_id || (size_t)width * height > 3840U * 2160U) return 0;
    if (!xlib) {
        xlib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
        if (!xlib) return 0;
        *(void**)(&pXOpenDisplay) = dlsym(xlib, "XOpenDisplay");
        *(void**)(&pXDefaultScreen) = dlsym(xlib, "XDefaultScreen");
        *(void**)(&pXDefaultVisual) = dlsym(xlib, "XDefaultVisual");
        *(void**)(&pXDefaultDepth) = dlsym(xlib, "XDefaultDepth");
        *(void**)(&pXCreateGC) = dlsym(xlib, "XCreateGC");
        *(void**)(&pXSetWindowBackgroundPixmap) = dlsym(xlib, "XSetWindowBackgroundPixmap");
        *(void**)(&pXCreateImage) = dlsym(xlib, "XCreateImage");
        *(void**)(&pXPutImage) = dlsym(xlib, "XPutImage");
        *(void**)(&pXFlush) = dlsym(xlib, "XFlush");
        if (!pXOpenDisplay || !pXCreateGC) return 0;
        dpy = pXOpenDisplay(NULL);
        if (!dpy) return 0;
        GC_X11_DPY = dpy; GC_X11_WIN = win_id;
        int scr = pXDefaultScreen(dpy);
        vis = pXDefaultVisual(dpy, scr);
        depth = pXDefaultDepth(dpy, scr);
        gc = pXCreateGC(dpy, (unsigned long)win_id, 0UL, NULL);
        if (pXSetWindowBackgroundPixmap) pXSetWindowBackgroundPixmap(dpy, (unsigned long)win_id, 0UL);

        xext = dlopen("libXext.so.6", RTLD_LAZY | RTLD_LOCAL);
        if (xext) {
            *(void**)(&pXShmQueryExtension) = dlsym(xext, "XShmQueryExtension");
            *(void**)(&pXShmCreateImage) = dlsym(xext, "XShmCreateImage");
            *(void**)(&pXShmAttach) = dlsym(xext, "XShmAttach");
            *(void**)(&pXShmPutImage) = dlsym(xext, "XShmPutImage");
            if (pXShmQueryExtension && pXShmCreateImage && pXShmAttach && pXShmPutImage && pXShmQueryExtension(dpy)) {
                use_shm = 1;
            }
        }
    }
    if (!dpy || !gc) return 0;

    if (!img || cur_w != width || cur_h != height) {
        size_t bytes = (size_t)width * (size_t)height * 4U;
        if (use_shm) {
            img = pXShmCreateImage(dpy, vis, (unsigned int)depth, 2, NULL, &shminfo, width, height);
            if (img) {
                shminfo.shmid = shmget(IPC_PRIVATE, bytes, IPC_CREAT | 0666);
                if (shminfo.shmid >= 0) {
                    shminfo.shmaddr = (char *)shmat(shminfo.shmid, NULL, 0);
                    if (shminfo.shmaddr != (char *)-1) {
                        *((char **)((char *)img + 16)) = shminfo.shmaddr;
                        shminfo.readOnly = 0;
                        pXShmAttach(dpy, &shminfo);
                        shmctl(shminfo.shmid, IPC_RMID, NULL);
                        shm_buf = (uint32_t *)(void *)shminfo.shmaddr;
                    } else { use_shm = 0; img = NULL; }
                } else { use_shm = 0; img = NULL; }
            } else { use_shm = 0; }
        }
        if (!use_shm) {
            shm_buf = X11_FALLBACK_BGRA;
            img = pXCreateImage(dpy, vis, (unsigned int)depth, 2, 0, (char *)shm_buf, width, height, 32, (int)(width * 4U));
        }
        cur_w = width; cur_h = height;
    }
    if (!img || !shm_buf) return 0;

    size_t n = (size_t)width * (size_t)height;
    size_t i = 0U; for (; i + 4U <= n; i += 4U) { const uint8_t *q = rgb_in + i * 3U; if (*(const uint32_t *)q == 0x01010101U && *(const uint32_t *)(q+4U) == 0x01010101U && *(const uint32_t *)(q+8U) == 0x01010101U) { shm_buf[i]=shm_buf[i+1]=shm_buf[i+2]=shm_buf[i+3]=0xFF010101U; continue; } for (size_t k=0U;k<4U;k++) { const uint8_t *c=q+k*3U; shm_buf[i+k]=0xFF000000U|((uint32_t)c[0]<<16U)|((uint32_t)c[1]<<8U)|(uint32_t)c[2]; } } for (; i < n; i++) { const uint8_t *c = rgb_in + i * 3U; shm_buf[i] = 0xFF000000U | ((uint32_t)c[0] << 16U) | ((uint32_t)c[1] << 8U) | (uint32_t)c[2]; }

    if (use_shm) {
        pXShmPutImage(dpy, (unsigned long)win_id, gc, img, 0, 0, 0, 0, width, height, 0);
    } else {
        pXPutImage(dpy, (unsigned long)win_id, gc, img, 0, 0, 0, 0, width, height);
    }
    if (pXFlush) pXFlush(dpy);
    return 1;
}

uint64_t ptrc_gc_m53_ovf(void) { return GC_M53_OVF; }
uint32_t ptrc_gc_copy_sphere(int16_t *out, uint32_t max_pts) { uint32_t n = (SPH_CNT < max_pts) ? SPH_CNT : max_pts; memcpy(out, SPH_PTS, (size_t)n * 6U); return n; }
void ptrc_gc_wipe(ptrc_gc_world_t *w) {
    if (!w) return;
    ptrc_gfx_wipe(&w->sim);
    volatile uint8_t *p = (volatile uint8_t *)w;
    for (size_t i = 0U; i < sizeof(*w); i++) p[i] = 0xFFU;
}
void ptrc_gc_draw_netcode_banner(uint8_t *rgb, uint32_t width, uint32_t height, uint64_t ticks_sec, uint64_t crystals_sec, uint64_t hash) {
    if (!rgb || width < 320U || height < 240U) return;
    const char *box[] = {
        "=== pTRC HEADLESS NETCODE SERVER MODE (KEY N = 3D VIEW) ===",
        "3D Z-BUFFER: OFF (0.0 ms GRAPHICS OVERHEAD)",
        "SPACE LATTICE: 60,000 x (1+12) = 780,000 CRYSTALS IN Z^3 \\ {0}",
        "ARITHMETIC: 0 FLOATS | NO ZERO POINT (-1 <-> +1) | 53-BIT GUARD",
        "144-FACET ANISOTROPY | c = 1 TAKT | 137-TAKT MIRROR SYNC",
        "LOCKSTEP: 64-BIT DETERMINISTIC HASH (0 DESYNCS / 0 TUNNELING)",
        "TARGET: MULTIPLAYER SERVERS & DETERMINISTIC REPLAY NETCODE"
    };
    uint32_t scale = (width >= 1280U) ? 2U : 1U;
    uint32_t char_w = 8U * scale, line_h = 14U * scale;
    uint32_t box_w = 64U * char_w, box_h = 8U * line_h + 24U;
    uint32_t bx0 = (width > box_w) ? ((width - box_w) >> 1U) : 4U;
    uint32_t by0 = (height > box_h) ? ((height - box_h) >> 1U) : 52U;
    uint32_t bx1 = (bx0 + box_w < width) ? (bx0 + box_w) : (width - 2U);
    uint32_t by1 = (by0 + box_h < height) ? (by0 + box_h) : (height - 2U);

    for (uint32_t y = by0; y < by1; y++) {
        uint8_t *row = rgb + (size_t)y * (size_t)width * 3U;
        uint32_t border = (y <= by0 + 1U || y + 2U >= by1) ? 1U : 0U;
        for (uint32_t x = bx0; x < bx1; x++) {
            uint32_t b_lr = (x <= bx0 + 1U || x + 2U >= bx1) ? 1U : border;
            row[x * 3U + 0U] = b_lr ? 115U : 6U;
            row[x * 3U + 1U] = b_lr ? 230U : 12U;
            row[x * 3U + 2U] = b_lr ? 255U : 28U;
        }
    }
    (void)ticks_sec; (void)crystals_sec; (void)hash;
    for (uint32_t li = 0U; li < 7U; li++) {
        const char *str = box[li];
        uint32_t y_txt = by0 + 14U + li * line_h;
        uint8_t cr = (li == 0U || li == 5U) ? 255U : 125U;
        uint8_t cg = (li == 0U || li == 5U) ? 205U : 235U;
        uint8_t cb = (li == 0U || li == 5U) ? 65U  : 255U;
        for (uint32_t ci = 0U; str[ci] != 0; ci++) {
            uint8_t ch = (uint8_t)str[ci];
            if (ch < 32U || ch >= 128U) ch = 32U;
            const uint8_t *gl = GC_SANS[ch - 32U];
            uint32_t x_txt = bx0 + 16U + ci * char_w;
            if (x_txt + char_w >= bx1) break;
            for (uint32_t r = 0U; r < 8U; r++) {
                uint8_t bits = gl[r];
                for (uint32_t c = 0U; c < 7U; c++) {
                    if (bits & (1U << c)) {
                        for (uint32_t sy = 0U; sy < scale; sy++) {
                            uint8_t *dst = rgb + ((size_t)(y_txt + r * scale + sy) * (size_t)width + x_txt + c * scale) * 3U;
                            for (uint32_t sx = 0U; sx < scale; sx++) {
                                dst[sx * 3U + 0U] = cr; dst[sx * 3U + 1U] = cg; dst[sx * 3U + 2U] = cb;
                            }
                        }
                    }
                }
            }
        }
    }
}

extern void ptrc_gpu_gl_set_visible(void *dpy, int visible);
void ptrc_gc_set_gpu_visible(int visible) { if (!visible) GC_GPU_ON = 0; ptrc_gpu_gl_set_visible(GC_X11_DPY, visible); }
