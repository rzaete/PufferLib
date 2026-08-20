#ifndef REWARD_UTILS_H
#define REWARD_UTILS_H

#include "rl_types.h"
#include "rcss_engine/rcss_utils.h"
#include "rcss_engine/stadium.h"
#include "basics/math_utils.h"

#define GOAL_REWARD 1.0f
#define TIMEOUT_REWARD -0.5f
#define BALL_DIST_CHANGE_REWARD_WEIGHT 0.0f

static float remaining_time_frac_at(int tick, int max_ticks) {
    if (max_ticks <= 0 || tick >= max_ticks)
        return 0.0f;
    return (float)(max_ticks - tick) / (float)max_ticks;
}

static float remaining_time_frac(const CommonEpisodeStats *episode_stats, const CommonEpisodeSettings *episode_settings) {
    return remaining_time_frac_at(episode_stats->tick, episode_settings->max_ticks);
}

static float ball_dist_to_attack_goal(float ball_x, float ball_y, Side side) {
    float goal_x = side == LEFT ? PITCH_LENGTH * 0.5f : -PITCH_LENGTH * 0.5f;
    return distance(ball_x, ball_y, goal_x, 0.0f);
}

static float ball_to_attack_goal_dist_change(float previous_ball_x, float previous_ball_y, 
    float current_ball_x, float current_ball_y, Side side) {
    return (ball_dist_to_attack_goal(previous_ball_x, previous_ball_y, side)
        - ball_dist_to_attack_goal(current_ball_x, current_ball_y, side));
}

#pragma region early_terminal

void calculate_rewards_and_terminals(const CommonEpisodeSettings *episode_settings, const Stadium *stadium,
    CommonEpisodeStats *episode_stats, PlayMode previous_playmode,
    float previous_ball_x, float previous_ball_y,
    float *team_left_reward, float *team_right_reward, int *terminal) {
    Side faulted_side = side_at_fault(stadium);
    if (faulted_side != NEUTRAL && side_at_fault_playmode(previous_playmode, LEFT) == NEUTRAL) {
        if (faulted_side == LEFT)
            episode_stats->episode_fault_left += 1;
        else
            episode_stats->episode_fault_right += 1;
    }

    float left_reward = 0.0f;
    float right_reward = 0.0f;
    int is_terminal = 0;
    if (previous_playmode == PM_PlayOn && stadium->playmode == PM_PlayOn) {
        float current_ball_x = stadium->ball_pos_x;
        float current_ball_y = stadium->ball_pos_y;
        left_reward += BALL_DIST_CHANGE_REWARD_WEIGHT 
            * ball_to_attack_goal_dist_change(previous_ball_x, previous_ball_y, 
            current_ball_x, current_ball_y, LEFT) / PITCH_LENGTH;
        right_reward += BALL_DIST_CHANGE_REWARD_WEIGHT 
            * ball_to_attack_goal_dist_change(previous_ball_x, previous_ball_y, 
            current_ball_x, current_ball_y, RIGHT) / PITCH_LENGTH;
    }

    Side scored_side = stadium->playmode == PM_AfterGoal ? stadium->playmode_side : NEUTRAL;
    if (scored_side != NEUTRAL) {
        left_reward = scored_side == LEFT ? GOAL_REWARD : -GOAL_REWARD;
        right_reward = -left_reward;
        is_terminal = 1;
    } else if (episode_stats->tick >= episode_settings->max_ticks) {
        episode_stats->episode_timeout = 1;
        left_reward = TIMEOUT_REWARD;
        right_reward = TIMEOUT_REWARD;
        is_terminal = 1;
    }

    *team_left_reward = left_reward;
    *team_right_reward = right_reward;
    *terminal = is_terminal;
}

static float score_early_terminal(const Stadium *stadium, Side side) {
    return is_winner(stadium, side);
}

// Faster goal → higher. No goal → 0. Range (0, 1].
static float perf_early_terminal(const Stadium *stadium, const CommonEpisodeStats *episode_stats, 
    const CommonEpisodeSettings *episode_settings, Side side) {
    return score_early_terminal(stadium, side) * remaining_time_frac(episode_stats, episode_settings);
}

#pragma endregion

#pragma region fixed_horizon

// static void update_max_ticks(RcssEmptyNet* env) {
//     int base = env->curriculum_init.initial_max_ticks;
//     float difficulty = env->curriculum.difficulty;
//     env->episode_settings.max_ticks = base + (int)(difficulty * (float)(HALF_TICKS - base) + 0.5f);
// }

// static int handle_fixed_horizon(RcssEmptyNet* env) {
//     const int terminal = (env->episode_stats.tick >= env->episode_settings.max_ticks);
//     CommonReward team_left_reward = {0};
//     CommonReward team_right_reward = {0};
//     int soft = 0;
//     Side scored_side = env->stadium.playmode == PM_AfterGoal ? env->stadium.playmode_side : NEUTRAL;
//     Side faulted_side = side_at_fault(&env->stadium);
//     if (scored_side != NEUTRAL) {
//         team_left_reward.goal = scored_side == LEFT ? env->episode_settings.goal_reward : -env->episode_settings.goal_reward;
//         team_left_reward.goal *= remaining_time_frac(&env->episode_stats, &env->episode_settings);
//         team_right_reward.goal = -team_left_reward.goal;
//         soft = !terminal;
//     } else if (faulted_side == LEFT) {
//         env->episode_stats.episode_fault_left++;
//         team_left_reward.fault = env->episode_settings.fault_reward;
//         soft = !terminal;
//     } else if (faulted_side == RIGHT) {
//         env->episode_stats.episode_fault_right++;
//         team_right_reward.fault = env->episode_settings.fault_reward;
//         soft = !terminal;
//     } else if (!terminal
//         && env->stadium.playmode == PM_PlayOn
//         && env->episode_settings.no_goal_timeout > 0.0f
//         && env->episode_stats.tick_since_last_goal >= (int)env->episode_settings.no_goal_timeout) {
//         team_left_reward.stagnate = env->episode_settings.no_goal_reward;
//         team_right_reward.stagnate = env->episode_settings.no_goal_reward;
//         env->episode_stats.tick_since_last_goal = 0;
//         env->episode_stats.episode_stagnate++;
//         soft = 1;
//     }

//     float total_reward_left = team_left_reward.step + team_left_reward.goal + team_left_reward.fault + team_left_reward.stagnate;
//     float total_reward_right = team_right_reward.step + team_right_reward.goal + team_right_reward.fault + team_right_reward.stagnate;
//     set_agents_rewards(&env->stadium, env->agents, env->agents_player_index, 
//         env->num_agents, total_reward_left, total_reward_right, terminal);
//     if (soft) {
//         changePlayMode(&env->stadium, PM_PlayOn, NEUTRAL);
//         curriculum_place_ball(&env->stadium, env->curriculum.difficulty, env->episode_settings.primary_side);
//         for (int a = 0; a < env->num_agents; a++)
//             curriculum_place_player_relative_to_ball(&env->stadium, a, env->curriculum.difficulty);
//         ensure_play_on(&env->stadium);
//     }
//     return 0;
// }

// static float score_fixed_horizon(Stadium *stadium, Side side) {
//     return side * (stadium->team_left_points - stadium->team_right_points);
// }

// // perf in fixed horizon doesn't mean anything. score should be the primary metric for fixed horizon.
// // we set perf to 1 if the side won the episode, otherwise 0.
// static float perf_fixed_horizon(Stadium *stadium, Side side) {
//     return is_winner(stadium, side);
// }

#pragma endregion

#endif // REWARD_UTILS_H