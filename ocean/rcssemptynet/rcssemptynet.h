#ifndef RCSSEMPTYNET_H
#define RCSSEMPTYNET_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#define TIME_REFEREE_ENABLED 0
#define BALL_STUCK_REFEREE_ENABLED 0
#define OFFSIDE_REFEREE_ENABLED 0
#define FREE_KICK_REFEREE_ENABLED 1
#define TOUCH_REFEREE_ENABLED 1
#define CATCH_REFEREE_ENABLED 1
#define FOUL_REFEREE_ENABLED 1
#define PENALTY_REFEREE_ENABLED 0

#define PUF_HAS_BOT_POLICY
#define MY_VEC_INIT
#define MY_VEC_RESET
#define MY_VEC_STEP
#define MY_VEC_CLOSE

#define NUM_BOTS 3
#define NUM_AGENTS 3
#define LEFT_GOALIE_ENABLED true
#define RIGHT_GOALIE_ENABLED true
#define NUM_PLAYERS (NUM_AGENTS + NUM_BOTS)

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
#include "rl_utils/curriculum.h"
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
    CurriculumLog curriculum_log;
    float n;
};

struct Env {
    Agent agents[NUM_AGENTS];
    // assumption: all agents must fill either one side or both sides.
    // we cannot have arbitrary agents mapped to arbitrary players.
    int agent_to_player_index_offset;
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
    Curriculum curriculum;
    int bot_policy;
};

typedef Env RcssEmptyNet;

static inline void puf_set_bot_policy(Env* env, int bot_policy) {
    env->bot_policy = bot_policy;
}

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
    int agent_to_player_index_offset, int end_time) {
    float player_cos[NUM_PLAYERS];
    float player_sin[NUM_PLAYERS];
    precompute_player_headings(stadium_tile, stadium_index, player_cos, player_sin);
    float time_obs = (float)stadium_tile->time[stadium_index] * (1.0f / (float)end_time);
    for (int a = 0; a < num_agents; a++) {
        float *obs = agents[a].observations;
        int obs_idx = 0;
        obs[obs_idx++] = time_obs;
        pack_observations_common_with_headings(stadium_tile, stadium_index, a + agent_to_player_index_offset,
            player_cos, player_sin, obs, &obs_idx);
        compute_action_mask(stadium_tile, stadium_index, a + agent_to_player_index_offset, agents[a].action_mask);
    }
}

static inline void reset_episode_after_stadium_reset(RcssEmptyNet* env) {
    memset(&env->episode_stats, 0, sizeof(CommonEpisodeStats));
    env->episode_settings.task_id = sample_task(&env->curriculum, &env->tile->seed[env->stadium_index]);
    setup_field_for_task(env->tile, env->stadium_index,
        &env->curriculum.tasks[env->episode_settings.task_id],
        (Side)env->episode_settings.primary_side, NUM_PLAYERS, env->num_agents,
        env->agent_to_player_index_offset);
    int end_time = env->curriculum.tasks[env->episode_settings.task_id].end_time;
    compute_observations_and_action_mask(env->tile, env->stadium_index, env->agents, env->num_agents,
        env->agent_to_player_index_offset, end_time);
}

void puf_reset(RcssEmptyNet* env) {
    reset_stadium_in_tile(env->tile, env->stadium_index);
    reset_episode_after_stadium_reset(env);
}

void end_episode(RcssEmptyNet* env) {
    add_common_agents_logs(env->tile, env->stadium_index, &env->episode_stats,
        &env->episode_settings, &env->log.common_log);
    update_curriculum_log(&env->curriculum, &env->log.curriculum_log,
        env->episode_settings.task_id, env->episode_stats.tick);
    env->log.n += 1;
    float result = episode_success(env->tile, env->stadium_index, &env->episode_settings);
    curriculum_update(&env->curriculum, env->episode_settings.task_id, result);
    puf_reset(env);
}

static void step_tile(RcssEmptyNet* tile_envs, int lanes, StadiumTile* tile, Rcss2dActionTile* action_tile) {
    PrevStepState previous[NUM_STADIUM_PER_TILE];
    memset(action_tile, 0, sizeof(Rcss2dActionTile));
    for (int s = 0; s < lanes; s++) {
        RcssEmptyNet* env = &tile_envs[s];
        Task *current_task = &env->curriculum.tasks[env->episode_settings.task_id];
        increment_ticks(&env->episode_stats, env->num_agents);
        apply_actions_for_agents(tile, env->stadium_index, action_tile, env->agents,
            env->num_agents, env->agent_to_player_index_offset);
        apply_actions_for_bots(tile, env->stadium_index, action_tile, env->bot_policy,
            env->num_agents, env->agent_to_player_index_offset,
            current_task->difficulty);
        previous[s] = capture_prev_step_state(tile, env->stadium_index, env->episode_settings.task_id);
    }

    step_stadium_tile(tile, action_tile);

    for (int s = 0; s < lanes; s++) {
        RcssEmptyNet* env = &tile_envs[s];
        Task *current_task = &env->curriculum.tasks[env->episode_settings.task_id];
        AgentReward outcome = calculate_rewards_and_terminals(
            &env->episode_settings, current_task, &previous[s], tile, env->stadium_index,
            &env->episode_stats, env->num_agents,
            env->agent_to_player_index_offset);
        for (int a = 0; a < env->num_agents; a++) {
            env->agents[a].rewards[0] = outcome.reward[a];
            env->agents[a].terminals[0] = outcome.terminal;
            env->episode_stats.agents_return[a] += outcome.reward[a];
        }

        if (outcome.terminal) {
            end_episode(env);
        } else {
            compute_observations_and_action_mask(tile, env->stadium_index, env->agents,
                env->num_agents, env->agent_to_player_index_offset,
                current_task->end_time);
        }
    }
}

void puf_step(RcssEmptyNet* env) {
    step_tile(env, 1, env->tile, env->action_tile);
}

void puf_render(RcssEmptyNet* env) {
    common_render(env->tile, env->stadium_index, env->agents, env->num_agents, env->agent_to_player_index_offset,
        OBS_SIZE, NUM_ATNS, &env->episode_stats,
        &env->episode_settings, &env->log.common_log,
        &env->log.curriculum_log, env->log.n, &env->curriculum);
    puf_web_vsync();
}

void puf_close(RcssEmptyNet* env) {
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
    submit_curriculum_log(&log->curriculum_log, out);
    submit_common_log(&log->common_log, out);
    dict_set(out, "n", log->n);
}

static void init_env_metadata(Env* env, Dict* kwargs, unsigned int* left_players_count, unsigned int* right_players_count) {
    assert(NUM_AGENTS >= 1 && "NUM_AGENTS cannot be less than 1");
    env->num_agents = NUM_AGENTS;
    init_episode_settings(kwargs, &env->episode_settings);
    init_curriculum(kwargs, &env->curriculum);
    env->bot_policy = (int)dict_get(kwargs, "bot_policy");

    for (int i = 0; i < env->num_agents; i++) {
        env->agents[i].policy = 0;
        env->agents[i].action_mask = NULL;
    }

    unsigned int left_count = env->episode_settings.primary_side == LEFT ? NUM_AGENTS : NUM_BOTS;
    unsigned int right_count = env->episode_settings.primary_side == RIGHT ? NUM_AGENTS : NUM_BOTS;
    // if side == left, agents are mapped to [0, left_players_count), otherwise [left_players_count, right_players_count)
    env->agent_to_player_index_offset = env->episode_settings.primary_side == LEFT ? 0 : (int)left_count;
    if (left_players_count) *left_players_count = left_count;
    if (right_players_count) *right_players_count = right_count;
}

void puf_init(Env* env, Dict* kwargs) {
    unsigned int left_players_count = 0;
    unsigned int right_players_count = 0;
    init_env_metadata(env, kwargs, &left_players_count, &right_players_count);

    env->tile = rcss_alloc_stadium_tiles(1);
    env->action_tile = rcss_alloc_action_tiles(1);
    env->stadium_index = 0;
    env->owns_tile = 1;
    env->vec_storage = NULL;

    u32 seeds[NUM_STADIUM_PER_TILE];
    for (int s = 0; s < NUM_STADIUM_PER_TILE; s++) {
        seeds[s] = (u32)(env->rng + (unsigned int)s);
    }
    init_stadium_tile(env->tile, seeds, left_players_count, right_players_count,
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
    unsigned int primary_side = (unsigned int)dict_get(env_kwargs, "side");
    unsigned int left_players_count = primary_side == (unsigned int)LEFT ? NUM_AGENTS : NUM_BOTS;
    unsigned int right_players_count = primary_side == (unsigned int)RIGHT ? NUM_AGENTS : NUM_BOTS;

    int total_slots = storage->stadiums.tile_count * NUM_STADIUM_PER_TILE;
    u32* seeds = (u32*)malloc((size_t)total_slots * sizeof(u32));
    assert(seeds != NULL);
    for (int i = 0; i < total_slots; i++) {
        seeds[i] = (u32)(i + 1);
    }
    init_stadiums(&storage->stadiums, seeds, left_players_count, right_players_count,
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
            init_env_metadata(env, env_kwargs, NULL, NULL);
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

#endif // RCSSEMPTYNET_H
