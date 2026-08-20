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
#include "rl_utils/rl_types.h"
#include "rl_utils/env_utils.h"
#include "rl_utils/obs_utils.h"

#define OBS_TIME_STRIDE 1
#define OBS_SIZE (OBS_COMMON_STRIDE + OBS_TIME_STRIDE)

struct Log {
    CommonLog common_log;
    float n;
};

struct Env {
    Agent agents[NUM_AGENTS];
    Stadium stadium;
    unsigned int rng;
    int num_agents;
    Log log;
    int tag;

    CommonEpisodeStats episode_stats;
    CommonEpisodeSettings episode_settings;
};

typedef Env RcssFull;

PUF_FN void compute_observations_and_action_mask(Stadium *stadium, Agent *agents, int num_agents,
    int current_tick, int max_ticks) {
    for (int a = 0; a < num_agents; a++) {
        float *obs = agents[a].observations;
        int obs_idx = 0;
        pack_stadium_time_obs(stadium, max_ticks, obs, &obs_idx);
        pack_observations_common(stadium, a, obs, &obs_idx);
        compute_action_mask(stadium, a, agents[a].action_mask);
    }
}

void puf_reset(RcssFull* env) {
    memset(&env->episode_stats, 0, sizeof(CommonEpisodeStats));
    stadium_reset(&env->stadium);
    
    Side kickoff_side = LEFT;
    if (brand(&env->stadium.seed, 0.5f))
        kickoff_side = RIGHT;

    ref_placeBallAndChangePlayMode(&env->stadium, PM_KickOff, kickoff_side, 
        kickoff_side, 0.0f, 0.0f);
    ref_placePlayersInTheirField(&env->stadium);

    compute_observations_and_action_mask(&env->stadium, env->agents, env->num_agents, 
        env->episode_stats.tick, env->episode_settings.max_ticks);
}

void end_episode(Env* env) {
    set_episode_stats(&env->episode_stats, env->agents, env->num_agents);
    add_common_agents_logs(&env->stadium, &env->episode_stats, 
        &env->episode_settings, &env->log.common_log);
    env->log.n += 1;
    puf_reset(env);
}

void puf_step(RcssFull* env) {
    increment_ticks(&env->episode_stats, env->num_agents);
    apply_actions_for_agents(&env->stadium, env->agents, env->num_agents, 0);

    PlayMode previous_playmode = env->stadium.playmode;
    float previous_ball_x = env->stadium.ball_pos_x;
    float previous_ball_y = env->stadium.ball_pos_y;

    stadium_step(&env->stadium);

    float team_left_reward, team_right_reward;
    int terminal;
    calculate_rewards_and_terminals(&env->episode_settings, &env->stadium,
        &env->episode_stats, previous_playmode, previous_ball_x, previous_ball_y, 
        &team_left_reward, &team_right_reward, &terminal);

    // set reward and terminals
    for (int a = 0; a < env->num_agents; a++) {
        if (env->stadium.players.side[a] == LEFT)
            env->agents[a].rewards[0] = team_left_reward;
        else
            env->agents[a].rewards[0] = team_right_reward;
        
        env->agents[a].terminals[0] = terminal;
    }

    if (terminal) {
        end_episode(env);
    } 
    else {
        compute_observations_and_action_mask(&env->stadium, env->agents, env->num_agents, 
            env->episode_stats.tick, env->episode_settings.max_ticks);
    }
}

void puf_render(RcssFull* env) {
    common_render(&env->stadium, env->agents, env->num_agents, 0,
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
    common_log(&log->common_log, out);
    dict_set(out, "n", log->n);
}

void puf_init(Env* env, Dict* kwargs) {
    assert(NUM_AGENTS >= 1 && "NUM_AGENTS cannot be less than 1");
    env->num_agents = NUM_AGENTS;
    init_episode_settings(kwargs, &env->episode_settings);

    for (int i = 0; i < NUM_LEFT; i++) {
        env->agents[i].policy = 0;
        env->agents[i].action_mask = NULL;
    }

    for (int i = 0; i < NUM_RIGHT; i++) {
        env->agents[NUM_LEFT + i].policy = 1;
        env->agents[NUM_LEFT + i].action_mask = NULL;
    }

    memset(&env->stadium, 0, sizeof(Stadium));
    stadium_init(&env->stadium, env->rng, 
        NUM_LEFT, NUM_RIGHT, 
        LEFT_GOALIE_ENABLED, RIGHT_GOALIE_ENABLED);
    configure_stadium_paths(&env->stadium);
}

#endif // RCSSFULL_H