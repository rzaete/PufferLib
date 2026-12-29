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

#define NUM_STADIUMS 1
#define NUM_LEFT 3
#define NUM_RIGHT 3
#define LEFT_GOALIE_ENABLED true
#define RIGHT_GOALIE_ENABLED true
#define NUM_PLAYERS (NUM_LEFT + NUM_RIGHT)
#define NUM_AGENTS NUM_PLAYERS

typedef float obs_t;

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

#define OBS_TIME_STRIDE 1
#define OBS_SIZE (OBS_COMMON_STRIDE + OBS_TIME_STRIDE)

struct Log {
    CommonLog common_log;
    float success_rate;
    float n;
};

struct Env {
    Agent agents[NUM_AGENTS];
    Stadiums stadium;
    Rcss2dActions rcss_actions;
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

RCSS_FN void compute_observations_and_action_mask(Stadiums *stadiums, int stadium_index, Agent *agents, int num_agents,
    int current_tick, int end_time) {
    (void)current_tick;
    for (int a = 0; a < num_agents; a++) {
        float *obs = agents[a].observations;
        int obs_idx = 0;
        pack_stadium_time_obs(stadiums, stadium_index, end_time, obs, &obs_idx);
        pack_observations_common(stadiums, stadium_index, a, obs, &obs_idx);
        compute_action_mask(stadiums, stadium_index, a, agents[a].action_mask);
    }
}

void puf_reset(RcssFull* env) {
    memset(&env->episode_stats, 0, sizeof(CommonEpisodeStats));
    stadium_reset(&env->stadium, 0);
    
    // Side kickoff_side = LEFT;
    // if (brand(&env->stadium.seed[0], 0.5f))
    //     kickoff_side = RIGHT;

    setup_field_full_match(&env->stadium, 0, env->num_agents);

    compute_observations_and_action_mask(&env->stadium, 0, env->agents, env->num_agents,
        env->episode_stats.tick, env->task.end_time);
}

void end_episode(Env* env) {
    add_common_agents_logs(&env->stadium, 0, &env->episode_stats,
        &env->episode_settings, &env->log.common_log);
    env->log.success_rate += env->task.success_rate;
    float result = episode_success(&env->stadium, 0, &env->episode_settings);
    float rate = env->success_update_rate;
    env->task.success_rate = (1.0f - rate) * env->task.success_rate + rate * result;
    env->log.n += 1;
    puf_reset(env);
}

void puf_step(RcssFull* env) {
    increment_ticks(&env->episode_stats, env->num_agents);
    if (env->bot_eval) {
        apply_actions_for_agents(&env->stadium, 0, &env->rcss_actions, env->agents, NUM_LEFT, 0);
        apply_actions_for_bots(&env->stadium, 0, &env->rcss_actions, BOT_CHASE_AND_SHOOT,
            NUM_LEFT, 0, env->bot_difficulty);
    } else {
        apply_actions_for_agents(&env->stadium, 0, &env->rcss_actions, env->agents,
            env->num_agents, 0);
    }

    Stadiums previous = env->stadium;
    stadiums_step(&env->stadium, &env->rcss_actions, 0, NUM_STADIUMS);

    AgentReward outcome = calculate_rewards_and_terminals(
        &env->episode_settings, &env->task, &previous, &env->stadium, 0,
        &env->episode_stats, env->num_agents, 0);
    for (int a = 0; a < env->num_agents; a++) {
        env->agents[a].rewards[0] = outcome.reward[a];
        env->agents[a].terminals[0] = outcome.terminal;
        env->episode_stats.agents_return[a] += outcome.reward[a];
    }

    if (outcome.terminal) {
        end_episode(env);
    } else {
        compute_observations_and_action_mask(&env->stadium, 0, env->agents,
            env->num_agents, env->episode_stats.tick, env->task.end_time);
    }
}

void puf_render(RcssFull* env) {
    common_render(&env->stadium, 0, env->agents, env->num_agents, 0,
        OBS_SIZE, NUM_ATNS, &env->episode_stats, 
        &env->episode_settings, &env->log.common_log, 
        NULL, env->log.n, NULL);
    puf_web_vsync();
}

void puf_close(RcssFull* env) {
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

void puf_init(Env* env, Dict* kwargs) {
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

    memset(&env->stadium, 0, sizeof(Stadiums));
    memset(&env->rcss_actions, 0, sizeof(Rcss2dActions));
    stadium_init(&env->stadium, 0, env->rng, 
        NUM_LEFT, NUM_RIGHT, 
        LEFT_GOALIE_ENABLED, RIGHT_GOALIE_ENABLED);
    configure_stadium_paths(&env->stadium);
}

#endif // RCSSFULL_H
