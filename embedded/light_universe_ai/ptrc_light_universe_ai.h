/* # ==============================================================================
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
# ============================================================================== */

#ifndef PTRC_LIGHT_UNIVERSE_AI_H
#define PTRC_LIGHT_UNIVERSE_AI_H

#include <stddef.h>
#include <stdint.h>
#include "../graphics/ptrc_light_universe.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PTRC_AI_OK                  1
#define PTRC_AI_ERR                 (-1)
#define PTRC_AI_FACETS              144U
#define PTRC_AI_SHELL_12            12U
#define PTRC_AI_FREE_FACET_START    24U
#define PTRC_AI_FREE_FACET_COUNT    120U

typedef struct {
    int16_t  evasion_vx;
    int16_t  evasion_vy;
    int16_t  evasion_vz;
    uint8_t  predicted_risk;
    uint8_t  best_facet;
} ptrc_ai_prediction_t;

typedef struct {
    uint8_t  facet_memory[PTRC_OCCUPANCY_SLOTS];
    uint8_t  policy_weights[PTRC_AI_FACETS];
    uint32_t adaptive_threshold;
    uint64_t total_drag_impulse;
    uint64_t learning_updates;
    uint64_t evasions_triggered;
    uint8_t  viewport_sieve[PTRC_WIND_AGENTS];
    uint32_t culled_edge_clusters;
    uint64_t lockstep_ai_hash;
} ptrc_lu_ai_ctx_t;

int      ptrc_lu_ai_init(ptrc_lu_ai_ctx_t *ai, uint64_t seed);
uint32_t ptrc_lu_ai_self_calibrate(ptrc_lu_ai_ctx_t *ai, const ptrc_gfx_ctx_t *sim);
int      ptrc_lu_ai_predict_collision_12(
             const ptrc_lu_ai_ctx_t *ai,
             const ptrc_gfx_ctx_t *sim,
             const ptrc_wind_agent_t *agent,
             ptrc_ai_prediction_t *pred_out);
int      ptrc_lu_ai_step_learn(ptrc_lu_ai_ctx_t *ai, ptrc_gfx_ctx_t *sim);
uint64_t ptrc_lu_ai_compute_hash(const ptrc_lu_ai_ctx_t *ai);
void     ptrc_lu_ai_wipe(ptrc_lu_ai_ctx_t *ai);


#define PTRC_AI_MIRROR_FACETS       240U  /* 120 positive + 120 (-1)-mirrored facets */
#define PTRC_AI_DIRECTIONS_12       12U   /* NO, SO, SW, NW, OZ, WZ, NZ, SZ, ON, WN, NN, SN */
#define PTRC_AI_WIRMINGHAUS_LIMIT   156U  /* Discrete crystallization invariant limit */

typedef struct {
    int32_t  mirror_facets[PTRC_AI_MIRROR_FACETS];
    uint32_t mirror_parity_errors;
    uint32_t resonance_156_hits;
    uint32_t associative_decisions;
} ptrc_ai_mirror_state_t;

void ptrc_ai_mirror_verify_and_learn(ptrc_ai_mirror_state_t *ms, int32_t pos_x, int32_t pos_y, int32_t pos_z, uint8_t state_byte, uint64_t takt);
uint8_t ptrc_ai_decide_direction_12(const ptrc_ai_mirror_state_t *ms, int32_t pos_x, int32_t pos_y, int32_t pos_z, uint8_t current_dir);

#ifdef __cplusplus
}
#endif

#endif /* PTRC_LIGHT_UNIVERSE_AI_H */
