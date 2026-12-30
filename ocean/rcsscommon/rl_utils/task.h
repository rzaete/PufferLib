#ifndef TASK_H
#define TASK_H

#include <assert.h>
#include <stdio.h>
#include "rl_types.h"
#include "bots/bots.h"
#include "field_setup.h"

#define GOAL_REWARD 1.0f
#define TIMEOUT_REWARD -0.5f
#define SAVE_REWARD 1.0f
#define GOAL_PROGRESS_SCALE 0.2f
#define BALL_CHASE_SCALE 0.1f

typedef struct {
    PlayMode playmode;
    float ball_pos_x;
    float ball_pos_y;
    float closest_dist_left;
    float closest_dist_right;
    int has_left;
    int has_right;
} PrevStepState;

static const char *task_name(int task_id) {
    switch (task_id) {
    case TASK_ATTACK:
        return "attack";
    case TASK_DEFENCE:
        return "defence";
    case TASK_FULL_MATCH:
        return "full_match";
    default:
        return "unknown";
    }
}

void setup_field_for_task(StadiumTile *stadium_tile, int stadium_index, Task *task,
    Side primary_side, int num_players, int num_agents,
    int agent_to_player_index_offset) {
    switch (task->id) {
    case TASK_ATTACK:
        setup_field_attack(stadium_tile, stadium_index, task->difficulty, primary_side, num_players,
            num_agents, agent_to_player_index_offset, task->max_start_time);
        break;
    case TASK_DEFENCE:
        setup_field_defence(stadium_tile, stadium_index, task->difficulty, primary_side, num_players,
            num_agents, agent_to_player_index_offset, task->max_start_time);
        break;
    case TASK_FULL_MATCH:
        setup_field_full_match(stadium_tile, stadium_index, num_players);
        break;
    default:
        assert(0);
    }
}

static float my_sigmoid(float x) {
    return 1.0f / (1.0f + expf(-x));
}

static float get_episode_score(const StadiumTile *stadium_tile, int stadium_index, Side side) {
    return side * (stadium_tile->team_left_points[stadium_index] - stadium_tile->team_right_points[stadium_index]);
}

// sigmoid on goal diff will return perf in (0, 1].
static float get_episode_perf(const StadiumTile *stadium_tile, int stadium_index, Side side) {
    return my_sigmoid(get_episode_score(stadium_tile, stadium_index, side));
}

// Odd sigmoid of a distance drop. An unchanged distance pays zero.
// (1 - success_rate) fades the term out as wins become common.
static float dist_change_reward(float prev_dist, float dist,
    float scale, float success_rate) {
    float change = prev_dist - dist;
    float signed_sigmoid = 2.0f * my_sigmoid(change) - 1.0f;
    return scale * (1.0f - success_rate) * signed_sigmoid;
}

static Side goal_this_step(const StadiumTile *stadium_tile, int stadium_index, PlayMode previous_playmode) {
    int after_goal = stadium_tile->playmode[stadium_index] == PM_AfterGoal
        && previous_playmode != PM_AfterGoal;
    if (after_goal) {
        return stadium_tile->playmode_side[stadium_index];
    }
    return NEUTRAL;
}

static void reward_primary(Side primary, float primary_reward,
    float *left_reward, float *right_reward) {
    float other_reward = -primary_reward;
    if (primary == LEFT) {
        *left_reward = primary_reward;
        *right_reward = other_reward;
    } else {
        *left_reward = other_reward;
        *right_reward = primary_reward;
    }
}

static void zero_rewards(float *left_reward, float *right_reward,
    int *terminal) {
    *left_reward = 0.0f;
    *right_reward = 0.0f;
    *terminal = 0;
}

static void calculate_rewards_and_terminals_attack(
    const CommonEpisodeSettings *episode_settings, const Task *task,
    const PrevStepState *previous, const StadiumTile *stadium_tile, int stadium_index,
    CommonEpisodeStats *episode_stats, float *left_reward,
    float *right_reward, int *terminal) {
    zero_rewards(left_reward, right_reward, terminal);
    Side primary = (Side)episode_settings->primary_side;
    Side scored = goal_this_step(stadium_tile, stadium_index, previous->playmode);
    if (scored != NEUTRAL) {
        float reward = scored == primary ? GOAL_REWARD : -GOAL_REWARD;
        reward_primary(primary, reward, left_reward, right_reward);
        *terminal = 1;
    } else if (stadium_tile->time[stadium_index] >= task->end_time) {
        *left_reward = TIMEOUT_REWARD;
        *right_reward = TIMEOUT_REWARD;
        episode_stats->episode_timeout = 1;
        *terminal = 1;
    }
}

static void calculate_rewards_and_terminals_defence(
    const CommonEpisodeSettings *episode_settings, const Task *task,
    const StadiumTile *stadium_tile, int stadium_index, CommonEpisodeStats *episode_stats,
    float *left_reward, float *right_reward, int *terminal) {
    zero_rewards(left_reward, right_reward, terminal);
    Side primary = (Side)episode_settings->primary_side;
    float clear_line_x_easy = -PITCH_LENGTH * 0.5f + PENALTY_AREA_LENGTH;
    float clear_line_x_hard = 0.0f;
    float clear_line_x = clear_line_x_easy + task->difficulty * (clear_line_x_hard - clear_line_x_easy);
    if (primary * stadium_tile->ball_pos_x[stadium_index] > clear_line_x
        && primary * stadium_tile->ball_vel_x[stadium_index] > 0.0f) {
        reward_primary(primary, SAVE_REWARD, left_reward, right_reward);
        *terminal = 1;
    } else if (stadium_tile->time[stadium_index] >= task->end_time) {
        *left_reward = TIMEOUT_REWARD;
        *right_reward = TIMEOUT_REWARD;
        episode_stats->episode_timeout = 1;
        *terminal = 1;
    }
}

static int closest_player(const StadiumTile *stadium_tile, int stadium_index, Side side, float *dist) {
    int best = -1;
    float best_dist = 0.0f;
    for (int i = 0; i < NUM_PLAYERS; i++) {
        int p = STADIUM_PLAYER_INDEX(stadium_index, i);
        if (!stadium_tile->players_enable[p]) {
            continue;
        }
        if (stadium_tile->players_side[p] != side) {
            continue;
        }
        float player_dist = distance(
            stadium_tile->players_pos_x[p], stadium_tile->players_pos_y[p],
            stadium_tile->ball_pos_x[stadium_index], stadium_tile->ball_pos_y[stadium_index]);
        if (best >= 0 && player_dist >= best_dist) {
            continue;
        }
        best = i;
        best_dist = player_dist;
    }
    *dist = best_dist;
    return best;
}

static inline PrevStepState capture_prev_step_state(const StadiumTile *stadium_tile, int stadium_index, int task_id) {
    PrevStepState prev = {PM_Null, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0};
    prev.playmode = stadium_tile->playmode[stadium_index];
    if (task_id == TASK_FULL_MATCH) {
        prev.ball_pos_x = stadium_tile->ball_pos_x[stadium_index];
        prev.ball_pos_y = stadium_tile->ball_pos_y[stadium_index];
        prev.has_left = closest_player(stadium_tile, stadium_index, LEFT, &prev.closest_dist_left) >= 0;
        prev.has_right = closest_player(stadium_tile, stadium_index, RIGHT, &prev.closest_dist_right) >= 0;
    }
    return prev;
}

static void add_ball_chase(const PrevStepState *previous, const StadiumTile *stadium_tile,
    int stadium_index, Side side, float rate, int num_agents, int agent_offset, float *reward) {
    int has_prev = (side == LEFT) ? previous->has_left : previous->has_right;
    if (!has_prev) {
        return;
    }
    float prev_dist = (side == LEFT) ? previous->closest_dist_left : previous->closest_dist_right;
    float dist = 0.0f;
    int player = closest_player(stadium_tile, stadium_index, side, &dist);
    if (player < 0) {
        return;
    }
    int agent = player - agent_offset;
    if (agent < 0 || agent >= num_agents) {
        return;
    }
    reward[agent] += dist_change_reward(prev_dist, dist,
        BALL_CHASE_SCALE, rate);
}

static void calculate_rewards_and_terminals_full_match(const Task *task,
    const PrevStepState *previous, const StadiumTile *stadium_tile, int stadium_index,
    float *left_reward, float *right_reward, int *terminal) {
    zero_rewards(left_reward, right_reward, terminal);
    Side scored = goal_this_step(stadium_tile, stadium_index, previous->playmode);
    if (scored != NEUTRAL) {
        *left_reward = scored == LEFT ? GOAL_REWARD : -GOAL_REWARD;
        *right_reward = -*left_reward;
    }
    if (previous->playmode == stadium_tile->playmode[stadium_index]) {
        float rate = task->success_rate;
        *left_reward += dist_change_reward(
            distance(previous->ball_pos_x, previous->ball_pos_y,
                opponent_goal_x(LEFT), 0.0f),
            distance(stadium_tile->ball_pos_x[stadium_index], stadium_tile->ball_pos_y[stadium_index],
                opponent_goal_x(LEFT), 0.0f),
            GOAL_PROGRESS_SCALE, rate);
        *right_reward += dist_change_reward(
            distance(previous->ball_pos_x, previous->ball_pos_y,
                opponent_goal_x(RIGHT), 0.0f),
            distance(stadium_tile->ball_pos_x[stadium_index], stadium_tile->ball_pos_y[stadium_index],
                opponent_goal_x(RIGHT), 0.0f),
            GOAL_PROGRESS_SCALE, rate);
    }
    if (stadium_tile->time[stadium_index] >= task->end_time) {
        *terminal = 1;
    }
}

AgentReward calculate_rewards_and_terminals(
    const CommonEpisodeSettings *episode_settings, const Task *task,
    const PrevStepState *previous, const StadiumTile *stadium_tile, int stadium_index,
    CommonEpisodeStats *episode_stats, int num_agents, int agent_offset) {
    assert(num_agents >= 0 && num_agents <= NUM_AGENTS);
    Side faulted_side = side_at_fault(stadium_tile, stadium_index);
    int new_fault = faulted_side != NEUTRAL
        && side_at_fault_playmode(previous->playmode, LEFT) == NEUTRAL;
    if (new_fault) {
        if (faulted_side == LEFT) {
            episode_stats->episode_fault_left += 1;
        } else {
            episode_stats->episode_fault_right += 1;
        }
    }

    float left_reward = 0.0f;
    float right_reward = 0.0f;
    int terminal = 0;
    switch (episode_settings->task_id) {
    case TASK_ATTACK:
        calculate_rewards_and_terminals_attack(episode_settings, task,
            previous, stadium_tile, stadium_index, episode_stats,
            &left_reward, &right_reward, &terminal);
        break;
    case TASK_DEFENCE:
        calculate_rewards_and_terminals_defence(episode_settings, task,
            stadium_tile, stadium_index, episode_stats, &left_reward, &right_reward, &terminal);
        break;
    case TASK_FULL_MATCH:
        calculate_rewards_and_terminals_full_match(task, previous, stadium_tile, stadium_index,
            &left_reward, &right_reward, &terminal);
        break;
    default:
        assert(0);
    }

    AgentReward result = {0};
    result.terminal = terminal;
    for (int a = 0; a < num_agents; a++) {
        int player = a + agent_offset;
        int p = STADIUM_PLAYER_INDEX(stadium_index, player);
        if (stadium_tile->players_side[p] == LEFT) {
            result.reward[a] = left_reward;
        } else {
            result.reward[a] = right_reward;
        }
    }
    if (episode_settings->task_id == TASK_FULL_MATCH
            && previous->playmode == stadium_tile->playmode[stadium_index]) {
        float rate = task->success_rate;
        add_ball_chase(previous, stadium_tile, stadium_index, LEFT, rate, num_agents,
            agent_offset, result.reward);
        add_ball_chase(previous, stadium_tile, stadium_index, RIGHT, rate, num_agents,
            agent_offset, result.reward);
    }
    return result;
}

static int our_goals(const StadiumTile *stadium_tile, int stadium_index, Side side) {
    if (side == LEFT) {
        return stadium_tile->team_left_points[stadium_index];
    }
    return stadium_tile->team_right_points[stadium_index];
}

float episode_success(const StadiumTile *stadium_tile, int stadium_index,
    const CommonEpisodeSettings *episode_settings) {
    Side side = (Side)episode_settings->primary_side;
    switch (episode_settings->task_id) {
    case TASK_ATTACK:
        return our_goals(stadium_tile, stadium_index, side) > 0 ? 1.0f : 0.0f;
    case TASK_DEFENCE:
        return our_goals(stadium_tile, stadium_index, (Side)(-side)) == 0 ? 1.0f : 0.0f;
    case TASK_FULL_MATCH:
        return (float)is_winner(stadium_tile, stadium_index, side);
    default:
        assert(0);
        return 0.0f;
    }
}

#endif // TASK_H
