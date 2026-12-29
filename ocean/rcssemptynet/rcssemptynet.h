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
#define NUM_STADIUMS 1
#define NUM_BOTS 3
#define NUM_AGENTS 3
#define LEFT_GOALIE_ENABLED true
#define RIGHT_GOALIE_ENABLED true
#define NUM_PLAYERS (NUM_AGENTS + NUM_BOTS)

typedef float obs_t;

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
    Stadiums stadium;
    Rcss2dActions rcss_actions;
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

RCSS_FN void compute_observations_and_action_mask(Stadiums *stadiums, int stadium_index, Agent *agents, int num_agents,
    int agent_to_player_index_offset, int end_time) {
    for (int a = 0; a < num_agents; a++) {
        float *obs = agents[a].observations;
        int obs_idx = 0;
        pack_stadium_time_obs(stadiums, stadium_index, end_time, obs, &obs_idx);
        pack_observations_common(stadiums, stadium_index, a + agent_to_player_index_offset, obs, &obs_idx);
        compute_action_mask(stadiums, stadium_index, a + agent_to_player_index_offset, agents[a].action_mask);
    }
}

void puf_reset(RcssEmptyNet* env) {
    memset(&env->episode_stats, 0, sizeof(CommonEpisodeStats));
    stadium_reset(&env->stadium, 0);
    env->episode_settings.task_id = sample_task(&env->curriculum, &env->stadium.seed[0]);
    setup_field_for_task(&env->stadium, 0, &env->curriculum.tasks[env->episode_settings.task_id],
        (Side)env->episode_settings.primary_side, NUM_PLAYERS, env->num_agents,
        env->agent_to_player_index_offset);
    int end_time = env->curriculum.tasks[env->episode_settings.task_id].end_time;
    compute_observations_and_action_mask(&env->stadium, 0, env->agents, env->num_agents,
        env->agent_to_player_index_offset, end_time);
}

void end_episode(RcssEmptyNet* env) {
    add_common_agents_logs(&env->stadium, 0, &env->episode_stats,
        &env->episode_settings, &env->log.common_log);
    update_curriculum_log(&env->curriculum, &env->log.curriculum_log,
        env->episode_settings.task_id, env->episode_stats.tick);
    env->log.n += 1;
    float result = episode_success(&env->stadium, 0, &env->episode_settings);
    curriculum_update(&env->curriculum, env->episode_settings.task_id, result);
    puf_reset(env);
}

void puf_step(RcssEmptyNet* env) {
    Task *current_task = &env->curriculum.tasks[env->episode_settings.task_id]; 
    increment_ticks(&env->episode_stats, env->num_agents);
    apply_actions_for_agents(&env->stadium, 0, &env->rcss_actions, env->agents,
        env->num_agents, env->agent_to_player_index_offset);
    apply_actions_for_bots(&env->stadium, 0, &env->rcss_actions, env->bot_policy,
        env->num_agents, env->agent_to_player_index_offset,
        current_task->difficulty);

    Stadiums previous = env->stadium;
    stadiums_step(&env->stadium, &env->rcss_actions, 0, NUM_STADIUMS);

    AgentReward outcome = calculate_rewards_and_terminals(
        &env->episode_settings, current_task, &previous, &env->stadium, 0,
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
        compute_observations_and_action_mask(&env->stadium, 0, env->agents,
            env->num_agents, env->agent_to_player_index_offset,
            current_task->end_time);
    }
}

void puf_render(RcssEmptyNet* env) {
    common_render(&env->stadium, 0, env->agents, env->num_agents, env->agent_to_player_index_offset,
        OBS_SIZE, NUM_ATNS, &env->episode_stats, 
        &env->episode_settings, &env->log.common_log, 
        &env->log.curriculum_log, env->log.n, &env->curriculum);
    puf_web_vsync();
}

void puf_close(RcssEmptyNet* env) {
    if (IsWindowReady()) {
        CloseWindow();
    }
}

void puf_log(Log* log, Dict* out) {
    submit_curriculum_log(&log->curriculum_log, out);
    submit_common_log(&log->common_log, out);
    dict_set(out, "n", log->n);
}

void puf_init(Env* env, Dict* kwargs) {
    assert(NUM_AGENTS >= 1 && "NUM_AGENTS cannot be less than 1");
    env->num_agents = NUM_AGENTS;
    init_episode_settings(kwargs, &env->episode_settings);
    init_curriculum(kwargs, &env->curriculum);
    env->bot_policy = (int)dict_get(kwargs, "bot_policy");
    
    for (int i = 0; i < env->num_agents; i++) {
        env->agents[i].policy = 0;
        env->agents[i].action_mask = NULL;
    }

    memset(&env->stadium, 0, sizeof(Stadiums));
    memset(&env->rcss_actions, 0, sizeof(Rcss2dActions));
    unsigned int left_players_count = env->episode_settings.primary_side == LEFT ? NUM_AGENTS : NUM_BOTS;
    unsigned int right_players_count = env->episode_settings.primary_side == RIGHT ? NUM_AGENTS : NUM_BOTS;
    stadium_init(&env->stadium, 0, env->rng, left_players_count, right_players_count, 
        LEFT_GOALIE_ENABLED, RIGHT_GOALIE_ENABLED);
    configure_stadium_paths(&env->stadium);

    // if side == left, agents are mapped to [0, left_players_count), otherwise [left_players_count, right_players_count)
    env->agent_to_player_index_offset = env->episode_settings.primary_side == LEFT ? 0 : left_players_count;
}

#endif // RCSSEMPTYNET_H
