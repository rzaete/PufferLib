#ifndef RCSSFULL_H
#define RCSSFULL_H

#define TIME_REFEREE_ENABLED 0
#define BALL_STUCK_REFEREE_ENABLED 0
#define OFFSIDE_REFEREE_ENABLED 0
#define FREE_KICK_REFEREE_ENABLED 1
#define TOUCH_REFEREE_ENABLED 1
#define CATCH_REFEREE_ENABLED 1
#define FOUL_REFEREE_ENABLED 1
#define PENALTY_REFEREE_ENABLED 0

#define MY_VEC_INIT
#define MY_VEC_RESET
#define MY_VEC_STEP
#define MY_VEC_CLOSE

#define NUM_LEFT 3
#define NUM_RIGHT 3
#define LEFT_GOALIE_ENABLED true
#define RIGHT_GOALIE_ENABLED true
#define NUM_PLAYERS (NUM_LEFT + NUM_RIGHT)
#define NUM_AGENTS NUM_PLAYERS

typedef float obs_t;

#ifdef __cplusplus
// rcss_flash is compiled as C via clang (ocean/rcsscommon/rcss_env_api.c) so it keeps
// full AVX2 vectorization instead of going through nvcc/g++.
#define puf_init puf_init_cxx_decl
#define puf_reset puf_reset_cxx_decl
#define puf_step puf_step_cxx_decl
#define puf_render puf_render_cxx_decl
#define puf_close puf_close_cxx_decl
#define puf_log puf_log_cxx_decl
#include "pufferenv.h"
#undef puf_init
#undef puf_reset
#undef puf_step
#undef puf_render
#undef puf_close
#undef puf_log
#include "rl_utils/rl_types.h"
typedef struct StadiumTile StadiumTile;
typedef struct Rcss2dActionTile Rcss2dActionTile;
typedef struct RcssVecStorage RcssVecStorage;
#else
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pufferenv.h"
#include "rl_utils/task.h"
#include "rl_utils/rl_types.h"
#include "rl_utils/env_utils.h"
#include "rl_utils/obs_utils.h"
#include "bots/bots.h"
#endif

#define OBS_TIME_STRIDE 1
#define OBS_SIZE (OBS_COMMON_STRIDE + OBS_TIME_STRIDE)

struct Log {
    CommonLog common_log;
    float success_rate;
    float n;
};

struct Env {
    Agent agents[NUM_AGENTS];
    StadiumTile *tile;
    Rcss2dActionTile *action_tile;
    int stadium_index;
    int owns_tile;
    RcssVecStorage *vec_storage;
    unsigned int rng;
    int num_agents;
    Log log;
    int tag;

    CommonEpisodeStats episode_stats;
    CommonEpisodeSettings episode_settings;
    Task task;

    int bot_eval;
    float bot_difficulty;
    float success_update_rate;
};

typedef Env RcssFull;

#ifdef __cplusplus

extern "C" {
void puf_init(Env* env, Dict* kwargs);
void puf_reset(Env* env);
void puf_step(Env* env);
void puf_render(Env* env);
void puf_close(Env* env);
void puf_log(Log* log, Dict* out);
Env* my_vec_init(int* num_envs_out, int* env_starts, int* env_counts,
                 Dict* vec_kwargs, Dict* env_kwargs);
void my_vec_reset(Env* envs, int num_envs, int num_workers);
void my_vec_step(Env* envs, int env_start, int env_count, int num_workers);
void my_vec_close(Env* envs);
}

#else

RCSS_FN void compute_observations_and_action_mask(StadiumTile *stadium_tile, int stadium_index, Agent *agents, int num_agents,
    int current_tick, int end_time) {
    (void)current_tick;
    float player_cos[NUM_PLAYERS];
    float player_sin[NUM_PLAYERS];
    precompute_player_headings(stadium_tile, stadium_index, player_cos, player_sin);
    float time_obs = (float)stadium_tile->time[stadium_index] * (1.0f / (float)end_time);
    for (int a = 0; a < num_agents; a++) {
        float *obs = agents[a].observations;
        int obs_idx = 0;
        obs[obs_idx++] = time_obs;
        pack_observations_common_with_headings(stadium_tile, stadium_index, a,
            player_cos, player_sin, obs, &obs_idx);
        compute_action_mask(stadium_tile, stadium_index, a, agents[a].action_mask);
    }
}

static inline void reset_episode_after_stadium_reset(RcssFull* env) {
    memset(&env->episode_stats, 0, sizeof(CommonEpisodeStats));
    setup_field_full_match(env->tile, env->stadium_index, env->num_agents);
    compute_observations_and_action_mask(env->tile, env->stadium_index, env->agents, env->num_agents,
        env->episode_stats.tick, env->task.end_time);
}

void puf_reset(RcssFull* env) {
    reset_stadium_in_tile(env->tile, env->stadium_index);
    reset_episode_after_stadium_reset(env);
}

void end_episode(Env* env) {
    add_common_agents_logs(env->tile, env->stadium_index, &env->episode_stats,
        &env->episode_settings, &env->log.common_log);
    env->log.success_rate += env->task.success_rate;
    float result = episode_success(env->tile, env->stadium_index, &env->episode_settings);
    float rate = env->success_update_rate;
    env->task.success_rate = (1.0f - rate) * env->task.success_rate + rate * result;
    env->log.n += 1;
    puf_reset(env);
}

static void step_tile(RcssFull* tile_envs, int lanes, StadiumTile* tile, Rcss2dActionTile* action_tile) {
    PrevStepState previous[NUM_STADIUM_PER_TILE];
    memset(action_tile, 0, sizeof(Rcss2dActionTile));
    for (int s = 0; s < lanes; s++) {
        RcssFull* env = &tile_envs[s];
        increment_ticks(&env->episode_stats, env->num_agents);
        if (env->bot_eval) {
            apply_actions_for_agents(tile, env->stadium_index, action_tile, env->agents, NUM_LEFT, 0);
            apply_actions_for_bots(tile, env->stadium_index, action_tile, BOT_CHASE_AND_SHOOT,
                NUM_LEFT, 0, env->bot_difficulty);
        } else {
            apply_actions_for_agents(tile, env->stadium_index, action_tile, env->agents,
                env->num_agents, 0);
        }
        previous[s] = capture_prev_step_state(tile, env->stadium_index, env->episode_settings.task_id);
    }

    step_stadium_tile(tile, action_tile);

    for (int s = 0; s < lanes; s++) {
        RcssFull* env = &tile_envs[s];
        AgentReward outcome = calculate_rewards_and_terminals(
            &env->episode_settings, &env->task, &previous[s], tile, env->stadium_index,
            &env->episode_stats, env->num_agents, 0);
        for (int a = 0; a < env->num_agents; a++) {
            env->agents[a].rewards[0] = outcome.reward[a];
            env->agents[a].terminals[0] = outcome.terminal;
            env->episode_stats.agents_return[a] += outcome.reward[a];
        }

        if (outcome.terminal) {
            end_episode(env);
        } else {
            compute_observations_and_action_mask(tile, env->stadium_index, env->agents,
                env->num_agents, env->episode_stats.tick, env->task.end_time);
        }
    }
}

void puf_step(RcssFull* env) {
    step_tile(env, 1, env->tile, env->action_tile);
}

void puf_render(RcssFull* env) {
    common_render(env->tile, env->stadium_index, env->agents, env->num_agents, 0,
        OBS_SIZE, NUM_ATNS, &env->episode_stats,
        &env->episode_settings, &env->log.common_log,
        NULL, env->log.n, NULL);
    puf_web_vsync();
}

void puf_close(RcssFull* env) {
    if (env->owns_tile) {
        free(env->tile);
        free(env->action_tile);
        env->tile = NULL;
        env->action_tile = NULL;
        env->owns_tile = 0;
    }
    if (IsWindowReady()) {
        CloseWindow();
    }
}

void puf_log(Log* log, Dict* out) {
    submit_common_log(&log->common_log, out);
    dict_set(out, "policy_0_score", log->common_log.score);
    dict_set(out, "draw_rate", log->common_log.timeout);
    dict_set(out, "success_rate", log->success_rate);
    dict_set(out, "n", log->n);
}

static void init_env_metadata(Env* env, Dict* kwargs) {
    assert(NUM_AGENTS >= 1 && "NUM_AGENTS cannot be less than 1");
    env->num_agents = NUM_AGENTS;
    init_episode_settings(kwargs, &env->episode_settings);
    env->task.id = TASK_FULL_MATCH;
    env->task.max_start_time = 0;
    env->task.end_time = (int)dict_get(kwargs, "full_match_end_time");
    env->task.success_rate = 0.0f;
    env->success_update_rate = (float)dict_get(kwargs, "success_update_rate");
    env->episode_settings.task_id = TASK_FULL_MATCH;

    DictItem* bot_eval = dict_find(kwargs, "bot_eval");
    env->bot_eval = bot_eval && bot_eval->value != 0.0;
    DictItem* bot_diff = dict_find(kwargs, "bot_difficulty");
    env->bot_difficulty = bot_diff ? (float)bot_diff->value : 1.0f;
    for (int i = 0; i < NUM_LEFT; i++) {
        env->agents[i].policy = 0;
        env->agents[i].action_mask = NULL;
    }
    for (int i = 0; i < NUM_RIGHT; i++) {
        env->agents[NUM_LEFT + i].policy = 1;
        env->agents[NUM_LEFT + i].action_mask = NULL;
    }
}

void puf_init(Env* env, Dict* kwargs) {
    init_env_metadata(env, kwargs);

    env->tile = rcss_alloc_stadium_tiles(1);
    env->action_tile = rcss_alloc_action_tiles(1);
    env->stadium_index = 0;
    env->owns_tile = 1;
    env->vec_storage = NULL;

    u32 seeds[NUM_STADIUM_PER_TILE];
    for (int s = 0; s < NUM_STADIUM_PER_TILE; s++) {
        seeds[s] = (u32)(env->rng + (unsigned int)s);
    }
    init_stadium_tile(env->tile, seeds,
        NUM_LEFT, NUM_RIGHT,
        LEFT_GOALIE_ENABLED, RIGHT_GOALIE_ENABLED);
    reset_stadium_tile(env->tile);
    configure_stadium_paths(env->tile);
}

Env* my_vec_init(int* num_envs_out, int* env_starts, int* env_counts,
                 Dict* vec_kwargs, Dict* env_kwargs) {
    int total_agents = (int)dict_get(vec_kwargs, "total_agents");
    int num_buffers = (int)dict_get(vec_kwargs, "num_buffers");
    assert(num_buffers > 0 && total_agents > 0 && total_agents % num_buffers == 0);
    int agents_per_buf = total_agents / num_buffers;
    assert(agents_per_buf % NUM_AGENTS == 0);
    int envs_per_buf = agents_per_buf / NUM_AGENTS;
    int num_envs = num_buffers * envs_per_buf;

    Env* envs = (Env*)calloc((size_t)num_envs, sizeof(Env));
    assert(envs != NULL);

    RcssVecStorage* storage = rcss_alloc_vec_storage(num_buffers, envs_per_buf);
    int total_slots = storage->stadiums.tile_count * NUM_STADIUM_PER_TILE;
    u32* seeds = (u32*)malloc((size_t)total_slots * sizeof(u32));
    assert(seeds != NULL);
    for (int i = 0; i < total_slots; i++) {
        seeds[i] = (u32)(i + 1);
    }
    init_stadiums(&storage->stadiums, seeds,
        NUM_LEFT, NUM_RIGHT,
        LEFT_GOALIE_ENABLED, RIGHT_GOALIE_ENABLED);
    reset_stadiums(&storage->stadiums);
    free(seeds);

    for (int buf = 0; buf < num_buffers; buf++) {
        env_starts[buf] = buf * envs_per_buf;
        env_counts[buf] = envs_per_buf;
        for (int e = 0; e < envs_per_buf; e++) {
            int global_e = buf * envs_per_buf + e;
            int tile_idx = buf * storage->tiles_per_buf + (e / NUM_STADIUM_PER_TILE);
            int lane = e % NUM_STADIUM_PER_TILE;
            Env* env = &envs[global_e];
            env->rng = (unsigned int)(global_e + 1);
            init_env_metadata(env, env_kwargs);
            env->tile = &storage->stadiums.stadium_tiles[tile_idx];
            env->action_tile = &storage->actions.action_tiles[tile_idx];
            env->stadium_index = lane;
            env->owns_tile = 0;
            env->vec_storage = NULL;
            configure_stadium_paths(env->tile);
        }
    }

    envs[0].vec_storage = storage;
    *num_envs_out = num_envs;
    return envs;
}

void my_vec_reset(Env* envs, int num_envs, int num_workers) {
    (void)num_envs;
    RcssVecStorage* storage = envs[0].vec_storage;
    assert(storage != NULL);
    int tiles_per_buf = storage->tiles_per_buf;
    int envs_per_buf = storage->envs_per_buf;
    int total_tiles = storage->stadiums.tile_count;

    #pragma omp parallel for schedule(static) num_threads(num_workers)
    for (int t = 0; t < total_tiles; t++) {
        int buf = t / tiles_per_buf;
        int local_t = t % tiles_per_buf;
        int local_start = local_t * NUM_STADIUM_PER_TILE;
        if (local_start >= envs_per_buf) {
            continue;
        }
        int lanes = envs_per_buf - local_start;
        if (lanes > NUM_STADIUM_PER_TILE) {
            lanes = NUM_STADIUM_PER_TILE;
        }
        StadiumTile* tile = &storage->stadiums.stadium_tiles[t];
        reset_stadium_tile(tile);
        int base_env = buf * envs_per_buf + local_start;
        for (int s = 0; s < lanes; s++) {
            reset_episode_after_stadium_reset(&envs[base_env + s]);
        }
    }
}

void my_vec_step(Env* envs, int env_start, int env_count, int num_workers) {
    int tile_count = (env_count + NUM_STADIUM_PER_TILE - 1) / NUM_STADIUM_PER_TILE;
    #pragma omp parallel for schedule(static) num_threads(num_workers)
    for (int t = 0; t < tile_count; t++) {
        int offset = t * NUM_STADIUM_PER_TILE;
        int lanes = env_count - offset;
        if (lanes > NUM_STADIUM_PER_TILE) {
            lanes = NUM_STADIUM_PER_TILE;
        }
        Env* tile_envs = &envs[env_start + offset];
        step_tile(tile_envs, lanes, tile_envs[0].tile, tile_envs[0].action_tile);
    }
}

void my_vec_close(Env* envs) {
    if (!envs) {
        return;
    }
    rcss_free_vec_storage(envs[0].vec_storage);
    envs[0].vec_storage = NULL;
    free(envs);
}

#endif // __cplusplus

#endif // RCSSFULL_H
