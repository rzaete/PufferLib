#ifndef RCSS_UTILS_H
#define RCSS_UTILS_H

#include "basics/puf_fn.h"
#include "stadium.h"
#include "gameplay.h"

PUF_FN void ensure_play_on(Stadium *stadium) {
    stadium_step(stadium);
    if (stadium->playmode != PM_PlayOn) {
        changePlayMode(stadium, PM_PlayOn, NEUTRAL);
        stadium_step(stadium);
    }
}

PUF_FN void place_player_in_random_pos(Stadium *stadium, int player_index) {
    const float xmax = PITCH_LENGTH * 0.5f - 2.0f;
    const float ymax = PITCH_WIDTH * 0.5f - 1.0f;
    float p_x = drand(&stadium->seed, -xmax, xmax);
    float p_y = drand(&stadium->seed, -ymax, ymax);
    float ang = drand(&stadium->seed, -180.0f, 180.0f);
    stadium_movePlayer(stadium, player_index, p_x, p_y, ang, 0, 0);
}

static void place_ball_in_random_pos(Stadium *stadium) {
    const float xmax =  PITCH_LENGTH * 0.5f - 2.0f;
    const float ymax =  PITCH_WIDTH * 0.5f - 1.0f;
    float ball_x = drand(&stadium->seed, -xmax, xmax);
    float ball_y = drand(&stadium->seed, -ymax, ymax);
    stadium_moveBall(stadium, ball_x, ball_y, 0, 0);
}

static void place_player_in_their_goal_area(Stadium *stadium, int player_index) {
    Side player_side = stadium->players.side[player_index];
    const float xmin = player_side * (-PITCH_LENGTH * 0.5f + 1.0f);
    const float xmax = player_side * (-PITCH_LENGTH * 0.5f + GOAL_AREA_LENGTH);
    const float ymax = GOAL_AREA_WIDTH * 0.5f;
    float p_x = drand(&stadium->seed, xmin, xmax);
    float p_y = drand(&stadium->seed, -ymax, ymax);
    float ang = drand(&stadium->seed, -180.0f, 180.0f);
    stadium_movePlayer(stadium, player_index, p_x, p_y, ang, 0, 0);
}

static void place_player_in_their_penalty_area(Stadium *stadium, int player_index) {
    Side player_side = stadium->players.side[player_index];
    const float xmin = player_side * (-PITCH_LENGTH * 0.5f + 1.0f);
    const float xmax = player_side * (-PITCH_LENGTH * 0.5f + PENALTY_AREA_LENGTH);
    const float ymax = PENALTY_AREA_WIDTH * 0.5f;
    float p_x = drand(&stadium->seed, xmin, xmax);
    float p_y = drand(&stadium->seed, -ymax, ymax);
    float ang = drand(&stadium->seed, -180.0f, 180.0f);
    stadium_movePlayer(stadium, player_index, p_x, p_y, ang, 0, 0);
}

static void place_player_in_their_field(Stadium *stadium, int player_index) {
    Side player_side = stadium->players.side[player_index];
    const float xmin = player_side * (-PITCH_LENGTH * 0.5f + 1.0f);
    const float xmax = 0;
    const float ymax = PITCH_WIDTH * 0.5f - 1.0f;
    float p_x = drand(&stadium->seed, xmin, xmax);
    float p_y = drand(&stadium->seed, -ymax, ymax);
    float ang = drand(&stadium->seed, -180.0f, 180.0f);
    stadium_movePlayer(stadium, player_index, p_x, p_y, ang, 0, 0);
}

// Side at fault for a stoppage (OOB, foul, offside, …).
PUF_FN static inline Side side_at_fault_playmode(PlayMode pm, Side pm_side) {
    switch (pm) {
    case PM_KickIn:
    case PM_CornerKick:
    case PM_GoalKick:
    case PM_FreeKick:
    case PM_IndFreeKick:
        return (Side)(-pm_side);
    case PM_OffSide:
    case PM_Foul_Charge:
    case PM_Foul_Push:
    case PM_Foul_MultipleAttacker:
    case PM_Foul_BallOut:
    case PM_Back_Pass:
    case PM_Free_Kick_Fault:
    case PM_CatchFault:
    case PM_Illegal_Defense:
        return (Side)pm_side;
    default:
        return NEUTRAL;
    }
}

PUF_FN static inline Side side_at_fault(const Stadium *stadium) {
    return side_at_fault_playmode(stadium->playmode, stadium->playmode_side);
}

PUF_FN static inline int is_fault(const Stadium *stadium) {
    return side_at_fault(stadium) != NEUTRAL;
}

PUF_FN static inline int is_winner(const Stadium *stadium, Side side) {
    return side * (stadium->team_left_points - stadium->team_right_points) > 0;
}

static void configure_stadium_paths(Stadium *stadium) {
    // stadium_set_sense_body_enabled(&env->stadium, true);
    // stadium_set_visual_enabled(&env->stadium, true);
    // stadium_set_ball_compute_path(&env->stadium, MY_BALL_PATH_HIGH);
    // stadium_set_player_compute_path(&env->stadium, MY_PLAYER_PATH_HIGH);
    // landmark_noisy_dist_table_init();
    // stadium_set_flag_compute_path(&env->stadium, MY_FLAG_PATH_V2);
}

#endif // RCSS_UTILS_H