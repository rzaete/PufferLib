#ifndef CURRICULUM_H
#define CURRICULUM_H

typedef float obs_t;

#include "basics/math_utils.h"
#include "pufferenv.h"
#include "rl_types.h"
#include "rcss_engine/gameplay.h"
#include "rcss_engine/stadium.h"
#include "rcss_engine/rcss_utils.h"

void add_curriculum_log(Curriculum *curriculum, CurriculumLog *curriculum_log) {
    curriculum_log->difficulty += curriculum->difficulty;
    curriculum_log->success_rate += curriculum->success_rate;
}

void curriculum_log(CurriculumLog *curriculum_log, Dict* out) {
    dict_set(out, "difficulty", curriculum_log->difficulty);
    dict_set(out, "success_rate", curriculum_log->success_rate);
}

void init_curriculum(Dict* kwargs, Curriculum *curriculum) {
    curriculum->difficulty = (float)dict_get(kwargs, "difficulty");
    curriculum->success_update_rate = (float)dict_get(kwargs, "success_update_rate");
    curriculum->target_success_rate = (float)dict_get(kwargs, "target_success_rate");
    curriculum->difficulty_rate = (float)dict_get(kwargs, "difficulty_rate");
    curriculum->success_rate = 0.0f;
}

static void curriculum_place_ball_opponent_side(Stadium *stadium, float difficulty, Side side, 
    float start_xmin, float xmax, float start_ymax) {
    const float final_xmin = -PITCH_LENGTH * 0.5f + 1.0f;
    float x0 = side * (start_xmin + difficulty * (final_xmin - start_xmin));
    float x1 = side * xmax;
    const float final_ymax = PITCH_WIDTH * 0.5f - 1.0f;
    float y_half = start_ymax + difficulty * (final_ymax - start_ymax);
    float ball_x = drand(&stadium->seed, x0, x1);
    float ball_y = drand(&stadium->seed, -y_half, y_half);
    stadium_moveBall(stadium, ball_x, ball_y, 0, 0);
}

static void curriculum_sample_on_ball_radius(Stadium *stadium, float r, float *p_x, float *p_y) {
    float ball_x = stadium->ball_pos_x;
    float ball_y = stadium->ball_pos_y;
    const float xmin = -PITCH_LENGTH * 0.5f + 1.0f;
    const float xmax =  PITCH_LENGTH * 0.5f - 1.0f;
    const float ymax =  PITCH_WIDTH * 0.5f - 1.0f;
    *p_x = ball_x;
    *p_y = ball_y;
    for (int attempt = 0; attempt < 24; attempt++) {
        float ang = drand(&stadium->seed, -M_PIf, M_PIf);
        *p_x = ball_x + r * cosf(ang);
        *p_y = ball_y + r * sinf(ang);
        if (*p_x >= xmin && *p_x <= xmax && fabsf(*p_y) <= ymax)
            break;
        if (attempt == 23) {
            *p_x = fminf(xmax, fmaxf(xmin, *p_x));
            *p_y = fminf(ymax, fmaxf(-ymax, *p_y));
        }
    }
}

static void curriculum_place_player_relative_to_ball(Stadium *stadium, int player_index, float difficulty) {
    float r = 0.3f + difficulty * (40.0f - 3.0f);
    float p_x, p_y;
    curriculum_sample_on_ball_radius(stadium, r, &p_x, &p_y);
    float body_ang = atan2f(stadium->ball_pos_y - p_y, stadium->ball_pos_x - p_x) * (180.0f / M_PIf);
    body_ang = normalize_angle_deg(body_ang + drand(&stadium->seed, -25.0f, 25.0f));
    stadium_movePlayer(stadium, player_index, p_x, p_y, body_ang, 0, 0);
}

static void curriculum_place_bot_for_defence(Stadium *stadium, int bot_player_index, float difficulty) {
    Side offense_side = (Side)(-stadium->players.side[bot_player_index]);
    const float xmin = offense_side * (-PITCH_LENGTH * 0.5f + 2.0f);
    const float xmax = offense_side * ((PITCH_LENGTH * 0.5f - 2.0f) * difficulty);
    const float ymax = PITCH_WIDTH * 0.5f - 1.0f;
    float p_x = drand(&stadium->seed, xmin, xmax);
    float p_y = drand(&stadium->seed, -ymax, ymax);
    float ang = drand(&stadium->seed, -180.0f, 180.0f);
    stadium_movePlayer(stadium, bot_player_index, p_x, p_y, ang, 0, 0);
}

static void curriculum_update_difficulty(Curriculum *curriculum, float new_result) {
    float rate = curriculum->success_update_rate;
    curriculum->success_rate = (1.0f - rate) * curriculum->success_rate + rate * new_result;
    if (curriculum->difficulty_rate > 0.0f) {
        curriculum->difficulty += curriculum->difficulty_rate
            * (curriculum->success_rate - curriculum->target_success_rate);
        if (curriculum->difficulty < 0.0f) curriculum->difficulty = 0.0f;
        if (curriculum->difficulty > 1.0f) curriculum->difficulty = 1.0f;
    }
}

static void curriculum_setup_field_for_offense(Stadium *stadium, float difficulty, Side primary_side, 
    int num_players, int num_agents, int agent_to_player_index_offset) {
    const float easy_xmin = 44.0f;
    const float xmax = PITCH_LENGTH * 0.5f - 2.0f;
    const float easy_ymax = 5.0f;
    curriculum_place_ball_opponent_side(stadium, difficulty, primary_side, 
        easy_xmin, xmax, easy_ymax);
    
    // first move all players (including bots) to random position, then move the agents to the curriculum-determined position
    for (int i = 0 ; i < num_players ; i++) {
        curriculum_place_bot_for_defence(stadium, i, difficulty);
        if (stadium->players.goalie[i]) {
            if (brand(&stadium->seed, difficulty))
                place_player_in_their_goal_area(stadium, i);
            else if (brand(&stadium->seed, difficulty + 0.1f))
                place_player_in_their_penalty_area(stadium, i);
        }
    }

    for (int a = 0; a < num_agents; a++) {
        if (stadium->players.goalie[a]) 
            place_player_in_their_goal_area(stadium, a + agent_to_player_index_offset);
        else
            curriculum_place_player_relative_to_ball(stadium, a + agent_to_player_index_offset, difficulty);
    }
    
    changePlayMode(stadium, PM_PlayOn, NEUTRAL);
}

static void curriculum_setup_field_for_defence(Stadium *stadium, float difficulty, Side primary_side,
    int num_players, int num_agents, int agent_to_player_index_offset) {
    const float easy_xmin = 25.0f;
    const float xmax = PITCH_LENGTH * 0.5f - 16.0f;
    const float easy_ymax = 10.0f;
    curriculum_place_ball_opponent_side(stadium, difficulty, (Side)(-primary_side), 
    easy_xmin, xmax, easy_ymax);

    int agent_lo = agent_to_player_index_offset;
    int agent_hi = agent_lo + num_agents;
    for (int i = 0; i < num_players; i++) {
        int is_agent = i >= agent_lo && i < agent_hi;
        if (stadium->players.goalie[i])
            place_player_in_their_goal_area(stadium, i);
        else if (is_agent)
            curriculum_place_bot_for_defence(stadium, i, difficulty);
    }
    for (int i = 0; i < num_players; i++) {
        if (i >= agent_lo && i < agent_hi)
            continue;
        if (stadium->players.goalie[i])
            continue;
        curriculum_place_player_relative_to_ball(stadium, i, difficulty);
    }

    changePlayMode(stadium, PM_PlayOn, NEUTRAL);
}

static void curriculum_setup_field1(Stadium *stadium, float difficulty, Side primary_side,
    int num_players, int num_agents, int agent_to_player_index_offset) {
    curriculum_setup_field_for_offense(stadium, difficulty, primary_side, num_players, 
        num_agents, agent_to_player_index_offset);

    // if (brand(&stadium->seed, 0.5f))
    //     curriculum_setup_field_for_defence(stadium, difficulty, primary_side, num_players, 
    //         num_agents, agent_to_player_index_offset);
    // else
    //     curriculum_setup_field_for_offense(stadium, difficulty, primary_side, num_players, 
    //         num_agents, agent_to_player_index_offset);
}

static void curriculum_place_player_random_beyond(Stadium *stadium, int player_index, float min_dist) {
    const float xmin = -PITCH_LENGTH * 0.5f + 1.0f;
    const float xmax =  PITCH_LENGTH * 0.5f - 1.0f;
    const float ymax =  PITCH_WIDTH * 0.5f - 1.0f;
    float min2 = min_dist * min_dist;
    float p_x = 0.0f, p_y = 0.0f;
    int found = 0;
    for (int attempt = 0; attempt < 32; attempt++) {
        p_x = drand(&stadium->seed, xmin, xmax);
        p_y = drand(&stadium->seed, -ymax, ymax);
        if (distance2(p_x, p_y, stadium->ball_pos_x, stadium->ball_pos_y) >= min2) {
            found = 1;
            break;
        }
    }
    if (!found)
        curriculum_sample_on_ball_radius(stadium, min_dist, &p_x, &p_y);
    float ang = drand(&stadium->seed, -180.0f, 180.0f);
    stadium_movePlayer(stadium, player_index, p_x, p_y, ang, 0, 0);
}

static int curriculum_pick_bot(Stadium *stadium, int num_players, int agent_lo, int agent_hi) {
    int n_bots = num_players - (agent_hi - agent_lo);
    int k = (int)(puf_rand(&stadium->seed) % (unsigned)n_bots);
    for (int i = 0; i < num_players; i++) {
        if (i >= agent_lo && i < agent_hi)
            continue;
        if (k == 0)
            return i;
        k--;
    }
    return -1;
}

// one random agent and one random bot on complementary radii; others random, not closer
static void curriculum_setup_field2(Stadium *stadium, float difficulty, int num_players,
    int num_agents, int agent_to_player_index_offset) {
    place_ball_in_random_pos(stadium);

    int agent_lo = agent_to_player_index_offset;
    int agent_hi = agent_lo + num_agents;

    int designated_agent = -1;
    if (num_agents > 0)
        designated_agent = agent_lo + (int)(puf_rand(&stadium->seed) % (unsigned)num_agents);

    int designated_bot = -1;
    if (num_players > num_agents)
        designated_bot = curriculum_pick_bot(stadium, num_players, agent_lo, agent_hi);

    float agent_min = 0.0f;
    float bot_min = 0.0f;
    if (designated_agent >= 0) {
        curriculum_place_player_relative_to_ball(stadium, designated_agent, difficulty);
        agent_min = distance(stadium->players.pos_x[designated_agent],
            stadium->players.pos_y[designated_agent], stadium->ball_pos_x, stadium->ball_pos_y);
    }
    if (designated_bot >= 0) {
        curriculum_place_player_relative_to_ball(stadium, designated_bot, 1.0f - difficulty);
        bot_min = distance(stadium->players.pos_x[designated_bot],
            stadium->players.pos_y[designated_bot], stadium->ball_pos_x, stadium->ball_pos_y);
    }

    for (int i = 0; i < num_players; i++) {
        if (i == designated_agent || i == designated_bot)
            continue;
        float min_d = (i >= agent_lo && i < agent_hi) ? agent_min : bot_min;
        curriculum_place_player_random_beyond(stadium, i, min_d);
    }

    changePlayMode(stadium, PM_PlayOn, NEUTRAL);
}

#endif // CURRICULUM_H