/*
* ==============================================================================
 * pTRC Framework - Discrete 1-Bit Integer Physics & Cryptographic Engine v4.0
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


#include "ptrc_light_universe_ai.h"
#include <string.h>

static const int8_t k_ai_cub12[36] = {
    -1, -2, -1,   1, -2, -1,   1, -2,  1,
    -2,  1, -1,   2,  1, -1,  -2,  1,  1,   2,  1,  1,  -1, -1,  2,   1, -1, -2,
    -1,  2,  1,   1,  2,  1,   1,  2, -1
};

static inline int32_t ptrc_ai_no_zero(int32_t v, uint32_t sym) {
    if (v != 0) return v;
    return ((sym & 1U) == 0U) ? 1 : -1;
}

static inline uint32_t ptrc_ai_slot(int32_t x, int32_t y, int32_t z) {
    uint32_t ux = (uint32_t)(x + 4096);
    uint32_t uy = (uint32_t)(y + 4096);
    uint32_t uz = (uint32_t)(z + 4096);
    uint32_t h = (ux * 73856093U) ^ (uy * 19349663U) ^ (uz * 83492791U);
    return h & (PTRC_OCCUPANCY_SLOTS - 1U);
}

uint64_t ptrc_lu_ai_compute_hash(const ptrc_lu_ai_ctx_t *ai) {
    if (!ai) return 1ULL;
    uint64_t h = 14695981039346656037ULL ^ (uint64_t)ai->adaptive_threshold ^ ai->learning_updates;
    for (uint32_t f = 0U; f < PTRC_AI_FACETS; f++) {
        uint8_t w = ai->policy_weights[f];
        if (w == 0U) w = 1U;
        h ^= ((uint64_t)w << ((f & 7U) * 8U));
        h *= 1099511628211ULL;
    }
    return (h == 0ULL) ? 1ULL : h;
}

int ptrc_lu_ai_init(ptrc_lu_ai_ctx_t *ai, uint64_t seed) {
    if (!ai) return PTRC_AI_ERR;
    memset(ai->facet_memory, 0x80, sizeof(ai->facet_memory));
    for (uint32_t f = 0U; f < PTRC_AI_FACETS; f++) {
        uint32_t v = (uint32_t)(((seed ^ (uint64_t)(f + 1U)) * 137ULL) % 64ULL) + 96U;
        ai->policy_weights[f] = (uint8_t)v;
    }
    ai->adaptive_threshold = 96U;
    ai->total_drag_impulse = 1ULL;
    ai->learning_updates = 1ULL;
    ai->evasions_triggered = 1ULL; memset(ai->viewport_sieve, 1, sizeof(ai->viewport_sieve)); ai->culled_edge_clusters = 0U;
    ai->lockstep_ai_hash = ptrc_lu_ai_compute_hash(ai);
    return PTRC_AI_OK;
}

uint32_t ptrc_lu_ai_self_calibrate(ptrc_lu_ai_ctx_t *ai, const ptrc_gfx_ctx_t *sim) {
    if (!ai || !sim) return 96U;
    uint64_t active_load = 1ULL;
    for (uint32_t s = 0U; s < PTRC_OCCUPANCY_SLOTS; s += 16U) {
        active_load += (uint64_t)sim->cell_density[s] + (uint64_t)sim->cell_cohesion[s];
    }
    ai->total_drag_impulse += active_load;
    uint32_t target = (uint32_t)((active_load / 128ULL) + 48ULL);
    if (target < 32U) target = 32U;
    if (target > 220U) target = 220U;
    if (ai->adaptive_threshold < target) ai->adaptive_threshold += 1U;
    else if (ai->adaptive_threshold > target) ai->adaptive_threshold -= 1U;
    return ai->adaptive_threshold;
}

int ptrc_lu_ai_predict_collision_12(
    const ptrc_lu_ai_ctx_t *ai,
    const ptrc_gfx_ctx_t *sim,
    const ptrc_wind_agent_t *agent,
    ptrc_ai_prediction_t *pred_out
) {
    if (!ai || !sim || !agent || !pred_out) return PTRC_AI_ERR;
    int32_t bx = (int32_t)agent->x + (int32_t)agent->vx;
    int32_t by = (int32_t)agent->y + (int32_t)agent->vy;
    int32_t bz = (int32_t)agent->z + (int32_t)agent->vz;

    uint32_t min_cost = 0xFFFFFFFFU, max_risk = 1U, best_k = 1U;
    for (uint32_t k = 0U; k < PTRC_AI_SHELL_12; k++) {
        int32_t nx = bx + (int32_t)k_ai_cub12[k * 3U];
        int32_t ny = by + (int32_t)k_ai_cub12[k * 3U + 1U];
        int32_t nz = bz + (int32_t)k_ai_cub12[k * 3U + 2U];
        uint32_t slot = ptrc_ai_slot(nx, ny, nz);
        uint32_t facet = PTRC_AI_FREE_FACET_START + (((k * 10U) + (uint32_t)(agent->state_byte & 31U) + (uint32_t)sim->clock_phase_24) % PTRC_AI_FREE_FACET_COUNT);

        uint32_t occ = (uint32_t)sim->cell_density[slot] + (uint32_t)sim->cell_cohesion[slot];
        uint32_t mem_penalty = 256U - (uint32_t)ai->facet_memory[slot];
        uint32_t pol_bonus = (uint32_t)ai->policy_weights[facet];
        uint32_t cost = (occ * 2U) + mem_penalty + (256U - pol_bonus);

        if (occ > max_risk) max_risk = occ;
        if (cost < min_cost) { min_cost = cost; best_k = k; }
    }

    pred_out->evasion_vx = (int16_t)ptrc_ai_no_zero((int32_t)agent->vx + (int32_t)k_ai_cub12[best_k * 3U], best_k);
    pred_out->evasion_vy = (int16_t)ptrc_ai_no_zero((int32_t)agent->vy + (int32_t)k_ai_cub12[best_k * 3U + 1U], best_k >> 1U);
    pred_out->evasion_vz = (int16_t)ptrc_ai_no_zero((int32_t)agent->vz + (int32_t)k_ai_cub12[best_k * 3U + 2U], best_k >> 2U);
    pred_out->predicted_risk = (max_risk > 255U) ? 255U : ((max_risk == 0U) ? 1U : (uint8_t)max_risk);
    pred_out->best_facet = (uint8_t)(((best_k * 12U) % PTRC_AI_FACETS) + 1U);
    return PTRC_AI_OK;
}

int ptrc_lu_ai_step_learn(ptrc_lu_ai_ctx_t *ai, ptrc_gfx_ctx_t *sim) {
    if (!ai || !sim) return PTRC_AI_ERR;
    uint32_t thresh = ptrc_lu_ai_self_calibrate(ai, sim);

    for (uint32_t a = 0U; a < PTRC_WIND_AGENTS; a += 4U) {
        ptrc_wind_agent_t *ag = &sim->agents[a];
        if (ag->impulse == 0U) continue;
        uint32_t slot = ptrc_ai_slot((int32_t)ag->x, (int32_t)ag->y, (int32_t)ag->z);
        uint32_t facet = PTRC_AI_FREE_FACET_START + ((a + (uint32_t)ag->state_byte + (uint32_t)sim->takt_counter) % PTRC_AI_FREE_FACET_COUNT);
        uint8_t opt = (uint8_t)((ag->state_byte >> 5U) & 3U);

        if (opt == PTRC_OPTICS_OPAQUE || sim->cell_density[slot] > thresh) {
            if (ai->facet_memory[slot] > 2U) ai->facet_memory[slot] -= 2U;
            if (ai->policy_weights[facet] > 2U) ai->policy_weights[facet] -= 1U;
            ptrc_ai_prediction_t pred;
            if (ptrc_lu_ai_predict_collision_12(ai, sim, ag, &pred) == PTRC_AI_OK) {
                ag->vy = pred.evasion_vy;
                ag->vz = pred.evasion_vz;
                ai->evasions_triggered += 1ULL;
            }
        } else {
            if (ai->facet_memory[slot] < 254U) ai->facet_memory[slot] += 1U;
            if (ai->policy_weights[facet] < 254U) ai->policy_weights[facet] += 1U;
        }
        ai->learning_updates += 1ULL;
    }

    uint32_t culled = 0U;
    for (uint32_t a = 0U; a < PTRC_WIND_AGENTS; a++) {
        const ptrc_wind_agent_t *ag = &sim->agents[a]; int32_t persp = 1414 + (int32_t)ag->z;
        if (ag->impulse == 0U || persp <= 120) { ai->viewport_sieve[a] = 0U; culled++; continue; }
        int32_t py_norm = (((int32_t)ag->y * 1414) / persp), margin = 18 + (5200 / persp);
        if (py_norm > (528 - margin) || py_norm < (-528 + margin)) { ai->viewport_sieve[a] = 0U; culled++; } else { ai->viewport_sieve[a] = 1U; }
    }
    ai->culled_edge_clusters = culled;
    ai->lockstep_ai_hash = ptrc_lu_ai_compute_hash(ai);
    return PTRC_AI_OK;
}

void ptrc_lu_ai_wipe(ptrc_lu_ai_ctx_t *ai) {
    if (!ai) return;
    volatile uint8_t *p = (volatile uint8_t *)ai;
    for (size_t i = 0U; i < sizeof(*ai); i++) p[i] = 0xFFU;
}


void ptrc_ai_mirror_verify_and_learn(ptrc_ai_mirror_state_t *ms, int32_t pos_x, int32_t pos_y, int32_t pos_z, uint8_t state_byte, uint64_t takt) {
    if (!ms) return;
    /* (-1)-Sektor Spiegelung: Alle realen Raumkoordinaten muessen strikt positiv (>= 1) sein */
    int32_t mir_x = -pos_x;
    int32_t mir_y = -pos_y;
    int32_t mir_z = -pos_z;
    if (pos_x < 1 || pos_y < 1 || pos_z < 1 || (mir_x + pos_x) != 0 || (mir_y + pos_y) != 0 || (mir_z + pos_z) != 0) {
        ms->mirror_parity_errors++;
        return;
    }
    /* Diskrete Pi-Quadratur-Phase (Primorial 210, Takt 24, Invariante 156) */
    uint32_t phase_210 = (uint32_t)(((uint64_t)(pos_x + pos_y + pos_z) * 1000ULL + takt) % 210ULL);
    if (((phase_210 * 5U) % 24U) == 12U || (phase_210 % PTRC_AI_WIRMINGHAUS_LIMIT) == 0U) {
        ms->resonance_156_hits++;
    }
    uint32_t f_pos = (uint32_t)((pos_x * 7 + pos_y * 13 + pos_z * 17) % 120);
    uint32_t f_neg = 120U + f_pos; /* (-1)-Spiegelfacette */
    int32_t delta = ((state_byte >> 5U) & 3U) == 2U ? 2 : -1;
    ms->mirror_facets[f_pos] += delta;
    ms->mirror_facets[f_neg] -= delta;
    if (ms->mirror_facets[f_pos] > 156) ms->mirror_facets[f_pos] = 156;
    if (ms->mirror_facets[f_pos] < -156) ms->mirror_facets[f_pos] = -156;
    if (ms->mirror_facets[f_neg] > 156) ms->mirror_facets[f_neg] = 156;
    if (ms->mirror_facets[f_neg] < -156) ms->mirror_facets[f_neg] = -156;
}

uint8_t ptrc_ai_decide_direction_12(const ptrc_ai_mirror_state_t *ms, int32_t pos_x, int32_t pos_y, int32_t pos_z, uint8_t current_dir) {
    if (!ms) return (uint8_t)(current_dir % PTRC_AI_DIRECTIONS_12);
    uint8_t best_dir = (uint8_t)(current_dir % PTRC_AI_DIRECTIONS_12);
    int32_t best_score = -100000;
    for (uint8_t d = 0U; d < PTRC_AI_DIRECTIONS_12; d++) {
        uint32_t f_idx = (uint32_t)((pos_x + pos_y + pos_z + (int32_t)d * 19) % 120);
        int32_t score = ms->mirror_facets[f_idx] - ms->mirror_facets[120U + f_idx];
        if (score > best_score) {
            best_score = score;
            best_dir = d;
        }
    }
    return best_dir;
}
