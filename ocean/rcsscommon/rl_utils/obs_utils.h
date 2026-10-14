#ifndef OBS_UTILS_H
#define OBS_UTILS_H

// #define OBS_SELF_INDEX_STRIDE 1
#define OBS_AUXILIARY_STRIDE 1
#define OBS_PLAYMODE_STRIDE 2
#define OBS_BALL_STRIDE 4
#define OBS_SELF_STAMINA 3
#define OBS_PLAYER_STRIDE 9
// #define OBS_SELF_GLOBAL_POS 2
#define OBS_COMMON_STRIDE (OBS_AUXILIARY_STRIDE + OBS_PLAYMODE_STRIDE + OBS_BALL_STRIDE \
    + OBS_SELF_STAMINA + NUM_PLAYERS * OBS_PLAYER_STRIDE)
    
#define PITCH_LENGTH_TOTAL (PITCH_LENGTH + (2 * PITCH_MARGIN))
#define PITCH_WIDTH_TOTAL (PITCH_WIDTH + (2 * PITCH_MARGIN))
#define X_SCALE ((float)PITCH_LENGTH_TOTAL / 2.0f)
#define Y_SCALE ((float)PITCH_WIDTH_TOTAL / 2.0f)

#include "basics/math_utils.h"
#include "basics/puf_fn.h"
#include "rcss_engine/gameplay.h"
#include "rcss_engine/stadium.h"
#include "rl_types.h"

PUF_FN void pack_time_obs(int current_tick, int max_ticks, float *obs, int *idx) {
    obs[(*idx)++] = (float)current_tick / max_ticks;
}

PUF_FN void pack_stadium_time_obs(Stadium *stadium, int end_time, float *obs, int *idx) {
    obs[(*idx)++] = (float)stadium->time / end_time;
}

PUF_FN void pack_playmode_obs(Stadium *stadium, int player_index, float *obs, int *idx) {
    const int s = stadium->players.side[player_index];
    obs[(*idx)++] = (float)stadium->playmode / PM_MAX;
    obs[(*idx)++] = s * (float)stadium->playmode_side;
}

PUF_FN void pack_heading_obs(float body_rad, int s, float *obs, int *idx) {
    float body = normalize_angle(body_rad);
    if (s < 0)
        body = normalize_angle(body + MY_PIf);
    obs[(*idx)++] = cosf(body);
    obs[(*idx)++] = sinf(body);
}

PUF_FN void pack_relative_ball_obs(Stadium *stadium, int player_index, float *obs, int *idx) {
    const int s = stadium->players.side[player_index];
    obs[(*idx)++] = s * (stadium->ball_pos_x - stadium->players.pos_x[player_index]) / PITCH_LENGTH_TOTAL;
    obs[(*idx)++] = s * (stadium->ball_pos_y - stadium->players.pos_y[player_index]) / PITCH_WIDTH_TOTAL;
    obs[(*idx)++] = s * stadium->ball_vel_x / BALL_SPEED_MAX;
    obs[(*idx)++] = s * stadium->ball_vel_y / BALL_SPEED_MAX;
}

PUF_FN void pack_relative_player_obs(Stadium *stadium, int player_index, int other_index, float *obs, int *idx) {
    const int s = stadium->players.side[player_index];
    obs[(*idx)++] = s * (stadium->players.pos_x[other_index] - stadium->players.pos_x[player_index]) / PITCH_LENGTH_TOTAL;
    obs[(*idx)++] = s * (stadium->players.pos_y[other_index] - stadium->players.pos_y[player_index]) / PITCH_WIDTH_TOTAL;
    obs[(*idx)++] = s * stadium->players.vel_x[other_index] / PLAYER_SPEED_MAX;
    obs[(*idx)++] = s * stadium->players.vel_y[other_index] / PLAYER_SPEED_MAX;
    pack_heading_obs(stadium->players.angle_body_committed[other_index], s, obs, idx);
    obs[(*idx)++] = s * stadium->players.side[other_index];
    obs[(*idx)++] = stadium->players.card_count[other_index];
    obs[(*idx)++] = stadium->players.goalie[other_index];
}

PUF_FN void pack_player_obs(Stadium *stadium, int player_index, float *obs, int *idx) {
    const int s = stadium->players.side[player_index];
    obs[(*idx)++] = s * stadium->players.pos_x[player_index] / X_SCALE;
    obs[(*idx)++] = s * stadium->players.pos_y[player_index] / Y_SCALE;
    obs[(*idx)++] = s * stadium->players.vel_x[player_index] / PLAYER_SPEED_MAX;
    obs[(*idx)++] = s * stadium->players.vel_y[player_index] / PLAYER_SPEED_MAX;
    pack_heading_obs(stadium->players.angle_body_committed[player_index], s, obs, idx);
    obs[(*idx)++] = s * stadium->players.side[player_index];
    obs[(*idx)++] = stadium->players.card_count[player_index];
    obs[(*idx)++] = stadium->players.goalie[player_index];
}

PUF_FN void pack_self_stamina_obs(Stadium *stadium, int player_index, float *obs, int *idx) {
    obs[(*idx)++] = stadium->players.stamina[player_index] / STAMINA_MAX;
    obs[(*idx)++] = stadium->players.effort[player_index]; // already ~[effort_min, 1]
    obs[(*idx)++] = stadium->players.stamina_capacity[player_index] / STAMINA_CAPACITY;
}

static void pack_auxiliary_obs(Stadium *stadium, int player_index, float *obs, int *idx) {
    // float ball_ang = angleFromBody(&env->stadium, a,
    //     env->stadium.ball_pos_x, env->stadium.ball_pos_y);
    // float gx = env->side == SIDE_LEFT ? GOAL_RIGHT_X : GOAL_LEFT_X;
    // float goal_ang = angleFromBody(&env->stadium, a, gx, GOAL_Y);
    // obs[(*idx)++] = sinf(ball_ang);
    // obs[(*idx)++] = cosf(ball_ang);
    // obs[(*idx)++] = sinf(goal_ang);
    // obs[(*idx)++] = cosf(goal_ang);
    obs[(*idx)++] = ballKickable(stadium, player_index) ? 1.0f : 0.0f;
}

// fill the obs array for one agent
PUF_FN void pack_observations_common(Stadium *stadium, int player_index, float *obs, int *idx) {
    // obs[(*idx)++] = (float)player_index / NUM_PLAYERS;
    pack_auxiliary_obs(stadium, player_index, obs, idx);
    pack_playmode_obs(stadium, player_index, obs, idx);
    pack_self_stamina_obs(stadium, player_index, obs, idx);
    pack_relative_ball_obs(stadium, player_index, obs, idx);
    pack_player_obs(stadium, player_index, obs, idx);
    if (stadium->players.side[player_index] == LEFT) {
        for (int i = 0; i < NUM_PLAYERS; i++) {
            if (i == player_index) continue;
            pack_relative_player_obs(stadium, player_index, i, obs, idx);
        }
    }
    else {
        for (int i = 0; i < NUM_PLAYERS; i++) {
            if (i == player_index) continue;
            if (stadium->players.side[i] != RIGHT) continue;
            pack_relative_player_obs(stadium, player_index, i, obs, idx);
        }

        for (int i = 0; i < NUM_PLAYERS; i++) {
            if (i == player_index) continue;
            if (stadium->players.side[i] == RIGHT) continue;
            pack_relative_player_obs(stadium, player_index, i, obs, idx);
        }
    }
}


// static void compute_observations_one(RcssEmptyNet* env, int a, float* obs) {
    // const float* sense_body_data = player_body_obs_data(me);
    // const float* seen_ball_data = player_seen_ball_data(me);
    // const float* seen_ball_valid = player_seen_ball_valid(me);
    // const float* seen_flags_data = player_seen_flags_data(me);
    // const float* seen_flags_valid = player_seen_flags_valid(me);
    // const float* seen_players_data = player_seen_players_data(me);
    // const float* seen_players_valid = player_seen_players_valid(me);

    // // Ball
    // obs[obs_idx++] = seen_ball_valid[MY_SEEN_BALL_DIST];
    // obs[obs_idx++] = seen_ball_data[MY_SEEN_BALL_DIST] / PITCH_DIAGONAL_TOTAL;
    // obs[obs_idx++] = seen_ball_valid[MY_SEEN_BALL_DIST_CHNG];
    // obs[obs_idx++] = seen_ball_data[MY_SEEN_BALL_DIST_CHNG] / BALL_SPEED_MAX;
    // obs[obs_idx++] = seen_ball_valid[MY_SEEN_BALL_DIR];
    // obs[obs_idx++] = (seen_ball_data[MY_SEEN_BALL_DIR] + 180.0f) / 360.0f;
    // obs[obs_idx++] = seen_ball_valid[MY_SEEN_BALL_DIR_CHNG];
    // obs[obs_idx++] = (seen_ball_data[MY_SEEN_BALL_DIR_CHNG] + 180.0f) / 360.0f;

    // // Sense body
    // obs[obs_idx++] = sense_body_data[MY_BODY_SPEED_MAG] / PLAYER_SPEED_MAX;
    // obs[obs_idx++] = (sense_body_data[MY_BODY_SPEED_DIR] + 180.0f) / 360.0f;
    // obs[obs_idx++] = (sense_body_data[MY_BODY_NECK_ANGLE] + 180.0f) / 360.0f;

    // // Flags (19 landmarks × dist/dir with validity)
    // for (int i = 0; i < 19; i++) {
    //     obs[obs_idx++] = seen_flags_valid[(i * MY_SEEN_FLAG_STRIDE) + MY_SEEN_FLAG_DIST];
    //     obs[obs_idx++] = seen_flags_data[(i * MY_SEEN_FLAG_STRIDE) + MY_SEEN_FLAG_DIST] / PITCH_DIAGONAL_TOTAL;
    //     obs[obs_idx++] = seen_flags_valid[(i * MY_SEEN_FLAG_STRIDE) + MY_SEEN_FLAG_DIR];
    //     obs[obs_idx++] = (seen_flags_data[(i * MY_SEEN_FLAG_STRIDE) + MY_SEEN_FLAG_DIR] + 180.0f) / 360.0f;
    // }

    // // Seen other players (visual FOV SoA — not privileged positions).
    // // Slot layout matches stadium fill order; unused slots stay zero from memset.
    // int nseen = player_seen_player_count(me);
    // if (nseen > MAX_OTHER) nseen = MAX_OTHER;
    // for (int s = 0; s < nseen; s++) {
    //     int src = s * MY_SEEN_PLAYER_STRIDE;
    //     int base = OBS_EGO_SIZE + s * OBS_OTHER_STRIDE;
    //     obs[base + 0] = seen_players_valid[src + MY_SEEN_PLAYER_DIST];
    //     obs[base + 1] = seen_players_data[src + MY_SEEN_PLAYER_DIST] / PITCH_DIAGONAL_TOTAL;
    //     obs[base + 2] = seen_players_valid[src * MY_SEEN_PLAYER_DIR];
    //     obs[base + 3] = (seen_players_data[src + MY_SEEN_PLAYER_DIR] + 180.0f) / 360.0f;
    //     obs[base + 4] = seen_players_valid[src * MY_SEEN_PLAYER_BODY];
    //     obs[base + 5] = (seen_players_data[src + MY_SEEN_PLAYER_BODY] + 180.0f) / 360.0f;
    //     obs[base + 6] = seen_players_valid[src * MY_SEEN_PLAYER_FACE];
    //     obs[base + 7] = (seen_players_data[src + MY_SEEN_PLAYER_FACE] + 180.0f) / 360.0f;
    //     obs[base + 8] = seen_players_valid[src * MY_SEEN_PLAYER_KICKING];
    //     obs[base + 9] = seen_players_data[src + MY_SEEN_PLAYER_KICKING];

    //     // // side is ±1 (LEFT/RIGHT) when team is recognized; else 0
    //     // if (seen_players_valid[src + MY_SEEN_PLAYER_SIDE] > 0.5f)
    //     //     obs[base + 3] = seen_players_data[src + MY_SEEN_PLAYER_SIDE];
    //     // else
    //     //     obs[base + 3] = 0.0f;
    // }

    // // Side + target-goal cue (attacked goal; privileged so both sides share one policy)
    // int me_left = agent_is_left(env, a);
    // float gx = agent_goal_x(env, a);
    // float dx = gx - (float)player_x;
    // float dy = GOAL_Y - (float)player_y;
    // float dist = sqrtf(dx * dx + dy * dy);
    // float dir_deg = atan2f(dy, dx) * (180.0f / PI_F);
    // int cue = OBS_EGO_SIZE + OBS_OTHER_SIZE;
    // obs[cue + 0] = me_left ? 1.0f : -1.0f;
    // obs[cue + 1] = dist / PITCH_DIAGONAL_TOTAL;
    // obs[cue + 2] = (normalize_angle(dir_deg) + 180.0f) / 360.0f;

    // (void)obs_idx; // ego block ends at OBS_EGO_SIZE
// }

#endif // OBS_UTILS_H
