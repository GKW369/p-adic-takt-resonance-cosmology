/* ==============================================================================
 * pTRC Framework - Self-Learning 144-Facet Light Universe AI
 * Copyright (c) 2026 Kurt Guido Wirminghaus. All Rights Reserved.
 * Licensed under GNU Affero General Public License v3.0 (AGPL-3.0).
 * ============================================================================== */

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

#ifdef __cplusplus
}
#endif

#endif /* PTRC_LIGHT_UNIVERSE_AI_H */
