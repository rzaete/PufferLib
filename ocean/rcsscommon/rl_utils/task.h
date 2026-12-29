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

void setup_field_for_task(Stadiums *stadiums, int stadium_index, Task *task,
    Side primary_side, int num_players, int num_agents,
    int agent_to_player_index_offset) {
    switch (task->id) {
    case TASK_ATTACK:
        setup_field_attack(stadiums, stadium_index, task->difficulty, primary_side, num_players,
            num_agents, agent_to_player_index_offset, task->max_start_time);
        break;
    case TASK_DEFENCE:
        setup_field_defence(stadiums, stadium_index, task->difficulty, primary_side, num_players,
            num_agents, agent_to_player_index_offset, task->max_start_time);
        break;
    case TASK_FULL_MATCH:
        setup_field_full_match(stadiums, stadium_index, num_players);
        break;
    default:
        assert(0);
    }
}

static float my_sigmoid(float x) {
    return 1.0f / (1.0f + expf(-x));
}

static float get_episode_score(const Stadiums *stadiums, int stadium_index, Side side) {
    return side * (stadiums->team_left_points[stadium_index] - stadiums->team_right_points[stadium_index]);
}

// sigmoid on goal diff will return perf in (0, 1].
static float get_episode_perf(const Stadiums *stadiums, int stadium_index, Side side) {
    return my_sigmoid(get_episode_score(stadiums, stadium_index, side));
}

// Odd sigmoid of a distance drop. An unchanged distance pays zero.
// (1 - success_rate) fades the term out as wins become common.
static float dist_change_reward(float prev_dist, float dist,
    float scale, float success_rate) {
    float change = prev_dist - dist;
    float signed_sigmoid = 2.0f * my_sigmoid(change) - 1.0f;
    return scale * (1.0f - success_rate) * signed_sigmoid;
}

static Side goal_this_step(const Stadiums *stadiums, int stadium_index, PlayMode previous_playmode) {
    int after_goal = stadiums->playmode[stadium_index] == PM_AfterGoal
        && previous_playmode != PM_AfterGoal;
    if (after_goal) {
        return stadiums->playmode_side[stadium_index];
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
    const Stadiums *previous, const Stadiums *stadiums, int stadium_index,
    CommonEpisodeStats *episode_stats, float *left_reward,
    float *right_reward, int *terminal) {
    zero_rewards(left_reward, right_reward, terminal);
    Side primary = (Side)episode_settings->primary_side;
    Side scored = goal_this_step(stadiums, stadium_index, previous->playmode[stadium_index]);
    if (scored != NEUTRAL) {
        float reward = scored == primary ? GOAL_REWARD : -GOAL_REWARD;
        reward_primary(primary, reward, left_reward, right_reward);
        *terminal = 1;
    } else if (stadiums->time[stadium_index] >= task->end_time) {
        *left_reward = TIMEOUT_REWARD;
        *right_reward = TIMEOUT_REWARD;
        episode_stats->episode_timeout = 1;
        *terminal = 1;
    }
}

static void calculate_rewards_and_terminals_defence(
    const CommonEpisodeSettings *episode_settings, const Task *task,
    const Stadiums *stadiums, int stadium_index, CommonEpisodeStats *episode_stats,
    float *left_reward, float *right_reward, int *terminal) {
    zero_rewards(left_reward, right_reward, terminal);
    Side primary = (Side)episode_settings->primary_side;
    float clear_line_x_easy = -PITCH_LENGTH * 0.5f + PENALTY_AREA_LENGTH;
    float clear_line_x_hard = 0.0f;
    float clear_line_x = clear_line_x_easy + task->difficulty * (clear_line_x_hard - clear_line_x_easy);
    if (primary * stadiums->ball_pos_x[stadium_index] > clear_line_x
        && primary * stadiums->ball_vel_x[stadium_index] > 0.0f) {
        reward_primary(primary, SAVE_REWARD, left_reward, right_reward);
        *terminal = 1;
    } else if (stadiums->time[stadium_index] >= task->end_time) {
        *left_reward = TIMEOUT_REWARD;
        *right_reward = TIMEOUT_REWARD;
        episode_stats->episode_timeout = 1;
        *terminal = 1;
    }
}

static int closest_player(const Stadiums *stadiums, int stadium_index, Side side, float *dist) {
    int best = -1;
    float best_dist = 0.0f;
    for (int i = 0; i < NUM_PLAYERS; i++) {
        int p = STADIUM_PLAYER_INDEX(stadium_index, i);
        if (!stadiums->players.enable[p]) {
            continue;
        }
        if (stadiums->players.side[p] != side) {
            continue;
        }
        float player_dist = distance(
            stadiums->players.pos_x[p], stadiums->players.pos_y[p],
            stadiums->ball_pos_x[stadium_index], stadiums->ball_pos_y[stadium_index]);
        if (best >= 0 && player_dist >= best_dist) {
            continue;
        }
        best = i;
        best_dist = player_dist;
    }
    *dist = best_dist;
    return best;
}

static void add_ball_chase(const Stadiums *previous, const Stadiums *stadiums,
    int stadium_index, Side side, float rate, int num_agents, int agent_offset, float *reward) {
    float prev_dist = 0.0f;
    float dist = 0.0f;
    int prev_player = closest_player(previous, stadium_index, side, &prev_dist);
    int player = closest_player(stadiums, stadium_index, side, &dist);
    if (prev_player < 0 || player < 0) {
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
    const Stadiums *previous, const Stadiums *stadiums, int stadium_index,
    float *left_reward, float *right_reward, int *terminal) {
    zero_rewards(left_reward, right_reward, terminal);
    Side scored = goal_this_step(stadiums, stadium_index, previous->playmode[stadium_index]);
    if (scored != NEUTRAL) {
        *left_reward = scored == LEFT ? GOAL_REWARD : -GOAL_REWARD;
        *right_reward = -*left_reward;
    }
    if (previous->playmode[stadium_index] == stadiums->playmode[stadium_index]) {
        float rate = task->success_rate;
        *left_reward += dist_change_reward(
            distance(previous->ball_pos_x[stadium_index], previous->ball_pos_y[stadium_index],
                opponent_goal_x(LEFT), 0.0f),
            distance(stadiums->ball_pos_x[stadium_index], stadiums->ball_pos_y[stadium_index],
                opponent_goal_x(LEFT), 0.0f),
            GOAL_PROGRESS_SCALE, rate);
        *right_reward += dist_change_reward(
            distance(previous->ball_pos_x[stadium_index], previous->ball_pos_y[stadium_index],
                opponent_goal_x(RIGHT), 0.0f),
            distance(stadiums->ball_pos_x[stadium_index], stadiums->ball_pos_y[stadium_index],
                opponent_goal_x(RIGHT), 0.0f),
            GOAL_PROGRESS_SCALE, rate);
    }
    if (stadiums->time[stadium_index] >= task->end_time) {
        *terminal = 1;
    }
}

AgentReward calculate_rewards_and_terminals(
    const CommonEpisodeSettings *episode_settings, const Task *task,
    const Stadiums *previous, const Stadiums *stadiums, int stadium_index,
    CommonEpisodeStats *episode_stats, int num_agents, int agent_offset) {
    assert(num_agents >= 0 && num_agents <= NUM_AGENTS);
    Side faulted_side = side_at_fault(stadiums, stadium_index);
    int new_fault = faulted_side != NEUTRAL
        && side_at_fault_playmode(previous->playmode[stadium_index], LEFT) == NEUTRAL;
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
            previous, stadiums, stadium_index, episode_stats,
            &left_reward, &right_reward, &terminal);
        break;
    case TASK_DEFENCE:
        calculate_rewards_and_terminals_defence(episode_settings, task,
            stadiums, stadium_index, episode_stats, &left_reward, &right_reward, &terminal);
        break;
    case TASK_FULL_MATCH:
        calculate_rewards_and_terminals_full_match(task, previous, stadiums, stadium_index,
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
        if (stadiums->players.side[p] == LEFT) {
            result.reward[a] = left_reward;
        } else {
            result.reward[a] = right_reward;
        }
    }
    if (episode_settings->task_id == TASK_FULL_MATCH
            && previous->playmode[stadium_index] == stadiums->playmode[stadium_index]) {
        float rate = task->success_rate;
        add_ball_chase(previous, stadiums, stadium_index, LEFT, rate, num_agents,
            agent_offset, result.reward);
        add_ball_chase(previous, stadiums, stadium_index, RIGHT, rate, num_agents,
            agent_offset, result.reward);
    }
    return result;
}

static int our_goals(const Stadiums *stadiums, int stadium_index, Side side) {
    if (side == LEFT) {
        return stadiums->team_left_points[stadium_index];
    }
    return stadiums->team_right_points[stadium_index];
}

float episode_success(const Stadiums *stadiums, int stadium_index,
    const CommonEpisodeSettings *episode_settings) {
    Side side = (Side)episode_settings->primary_side;
    switch (episode_settings->task_id) {
    case TASK_ATTACK:
        return our_goals(stadiums, stadium_index, side) > 0 ? 1.0f : 0.0f;
    case TASK_DEFENCE:
        return our_goals(stadiums, stadium_index, (Side)(-side)) == 0 ? 1.0f : 0.0f;
    case TASK_FULL_MATCH:
        return (float)is_winner(stadiums, stadium_index, side);
    default:
        assert(0);
        return 0.0f;
    }
}

#endif // TASK_H
