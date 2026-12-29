#ifndef FIELD_SETUP_H
#define FIELD_SETUP_H

#include "tools/rcss_utils.c"
#include "bots/bots.h"

static void curriculum_place_ball_opponent_side(Stadiums *stadiums, int stadium_index, float difficulty, Side side, 
    float start_xmin, float xmax, float start_ymax) {
    const float final_xmin = -PITCH_LENGTH * 0.5f + 1.0f;
    float x0 = side * (start_xmin + difficulty * (final_xmin - start_xmin));
    float x1 = side * xmax;
    const float final_ymax = PITCH_WIDTH * 0.5f - 1.0f;
    float y_half = start_ymax + difficulty * (final_ymax - start_ymax);
    float ball_x = drand(&stadiums->seed[stadium_index], x0, x1);
    float ball_y = drand(&stadiums->seed[stadium_index], -y_half, y_half);
    stadium_moveBall(stadiums, stadium_index, ball_x, ball_y, 0.0f, 0.0f);
}

static void curriculum_sample_on_ball_radius(Stadiums *stadiums, int stadium_index, float r, float *p_x, float *p_y) {
    float ball_x = stadiums->ball_pos_x[stadium_index];
    float ball_y = stadiums->ball_pos_y[stadium_index];
    const float xmin = -PITCH_LENGTH * 0.5f + 1.0f;
    const float xmax =  PITCH_LENGTH * 0.5f - 1.0f;
    const float ymax =  PITCH_WIDTH * 0.5f - 1.0f;
    *p_x = ball_x;
    *p_y = ball_y;
    for (int attempt = 0; attempt < 24; attempt++) {
        float ang = drand(&stadiums->seed[stadium_index], -MY_PIf, MY_PIf);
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

static void curriculum_place_player_relative_to_ball(Stadiums *stadiums, int stadium_index, int player_index, float difficulty) {
    float r = 0.3f + difficulty * (40.0f - 3.0f);
    float p_x, p_y;
    curriculum_sample_on_ball_radius(stadiums, stadium_index, r, &p_x, &p_y);
    float body_ang = atan2f(stadiums->ball_pos_y[stadium_index] - p_y, stadiums->ball_pos_x[stadium_index] - p_x) * (180.0f / MY_PIf);
    body_ang = normalize_angle_deg(body_ang + drand(&stadiums->seed[stadium_index], -25.0f, 25.0f));
    stadium_movePlayer(stadiums, stadium_index, player_index, p_x, p_y, body_ang, 0.0f, 0.0f);
}

static void curriculum_place_bot_for_defence(Stadiums *stadiums, int stadium_index, int bot_player_index, float difficulty) {
    int pb = STADIUM_PLAYER_INDEX(stadium_index, bot_player_index);
    Side offense_side = (Side)(-stadiums->players.side[pb]);
    const float xmin = offense_side * (-PITCH_LENGTH * 0.5f + 2.0f);
    const float xmax = offense_side * ((PITCH_LENGTH * 0.5f - 2.0f) * difficulty);
    const float ymax = PITCH_WIDTH * 0.5f - 1.0f;
    float p_x = drand(&stadiums->seed[stadium_index], xmin, xmax);
    float p_y = drand(&stadiums->seed[stadium_index], -ymax, ymax);
    float ang = drand(&stadiums->seed[stadium_index], -180.0f, 180.0f);
    stadium_movePlayer(stadiums, stadium_index, bot_player_index, p_x, p_y, ang, 0.0f, 0.0f);
}

static void curriculum_place_player_random_beyond(Stadiums *stadiums, int stadium_index, int player_index, float min_dist) {
    const float xmin = -PITCH_LENGTH * 0.5f + 1.0f;
    const float xmax =  PITCH_LENGTH * 0.5f - 1.0f;
    const float ymax =  PITCH_WIDTH * 0.5f - 1.0f;
    float min2 = min_dist * min_dist;
    float p_x = 0.0f, p_y = 0.0f;
    int found = 0;
    for (int attempt = 0; attempt < 32; attempt++) {
        p_x = drand(&stadiums->seed[stadium_index], xmin, xmax);
        p_y = drand(&stadiums->seed[stadium_index], -ymax, ymax);
        if (distance2(p_x, p_y, stadiums->ball_pos_x[stadium_index], stadiums->ball_pos_y[stadium_index]) >= min2) {
            found = 1;
            break;
        }
    }
    if (!found)
        curriculum_sample_on_ball_radius(stadiums, stadium_index, min_dist, &p_x, &p_y);
    float ang = drand(&stadiums->seed[stadium_index], -180.0f, 180.0f);
    stadium_movePlayer(stadiums, stadium_index, player_index, p_x, p_y, ang, 0, 0);
}

static int curriculum_pick_bot(Stadiums *stadiums, int stadium_index, int num_players, int agent_lo, int agent_hi) {
    int n_bots = num_players - (agent_hi - agent_lo);
    int k = (int)(fast_rand_u64(&stadiums->seed[stadium_index]) % (unsigned)n_bots);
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
static void curriculum_setup_field2(Stadiums *stadiums, int stadium_index, float difficulty, int num_players,
    int num_agents, int agent_to_player_index_offset) {
    place_ball_in_random_pos(stadiums, stadium_index);

    int agent_lo = agent_to_player_index_offset;
    int agent_hi = agent_lo + num_agents;

    int designated_agent = -1;
    if (num_agents > 0)
        designated_agent = agent_lo + (int)(fast_rand_u64(&stadiums->seed[stadium_index]) % (unsigned)num_agents);

    int designated_bot = -1;
    if (num_players > num_agents)
        designated_bot = curriculum_pick_bot(stadiums, stadium_index, num_players, agent_lo, agent_hi);

    float agent_min = 0.0f;
    float bot_min = 0.0f;
    if (designated_agent >= 0) {
        curriculum_place_player_relative_to_ball(stadiums, stadium_index, designated_agent, difficulty);
        int pa = STADIUM_PLAYER_INDEX(stadium_index, designated_agent);
        agent_min = distance(stadiums->players.pos_x[pa],
            stadiums->players.pos_y[pa], stadiums->ball_pos_x[stadium_index], stadiums->ball_pos_y[stadium_index]);
    }
    if (designated_bot >= 0) {
        curriculum_place_player_relative_to_ball(stadiums, stadium_index, designated_bot, 1.0f - difficulty);
        int pb = STADIUM_PLAYER_INDEX(stadium_index, designated_bot);
        bot_min = distance(stadiums->players.pos_x[pb],
            stadiums->players.pos_y[pb], stadiums->ball_pos_x[stadium_index], stadiums->ball_pos_y[stadium_index]);
    }

    for (int i = 0; i < num_players; i++) {
        if (i == designated_agent || i == designated_bot)
            continue;
        float min_d = (i >= agent_lo && i < agent_hi) ? agent_min : bot_min;
        curriculum_place_player_random_beyond(stadiums, stadium_index, i, min_d);
    }

    changePlayMode(stadiums, stadium_index, PM_PlayOn, NEUTRAL);
}

static void setup_field_attack(Stadiums *stadiums, int stadium_index, float difficulty,
    Side primary_side, int num_players, int num_agents,
    int agent_to_player_index_offset, int max_start_time) {
    float easy_xmin = 44.0f;
    float xmax = PITCH_LENGTH * 0.5f - 2.0f;
    float easy_ymax = 5.0f;
    curriculum_place_ball_opponent_side(stadiums, stadium_index, difficulty, primary_side,
        easy_xmin, xmax, easy_ymax);

    for (int i = 0; i < num_players; i++) {
        int p = STADIUM_PLAYER_INDEX(stadium_index, i);
        curriculum_place_bot_for_defence(stadiums, stadium_index, i, difficulty);
        if (!stadiums->players.goalie[p]) {
            continue;
        }
        if (brand(&stadiums->seed[stadium_index], difficulty)) {
            place_player_in_their_goal_area(stadiums, stadium_index, i);
        } else if (brand(&stadiums->seed[stadium_index], difficulty + 0.1f)) {
            place_player_in_their_penalty_area(stadiums, stadium_index, i);
        }
    }

    for (int a = 0; a < num_agents; a++) {
        int player = a + agent_to_player_index_offset;
        int p = STADIUM_PLAYER_INDEX(stadium_index, player);
        if (stadiums->players.goalie[p]) {
            place_player_in_their_goal_area(stadiums, stadium_index, player);
        } else {
            curriculum_place_player_relative_to_ball(
                stadiums, stadium_index, player, difficulty);
        }
    }
    stadiums->time[stadium_index] = drand(&stadiums->seed[stadium_index], 0, max_start_time);
    changePlayMode(stadiums, stadium_index, PM_PlayOn, NEUTRAL);
}

static float distance_to_segment(float px, float py,
    float ax, float ay, float bx, float by) {
    float abx = bx - ax;
    float aby = by - ay;
    float ab2 = abx * abx + aby * aby;
    float t = 0.0f;
    if (ab2 > 0.0f) {
        t = ((px - ax) * abx + (py - ay) * aby) / ab2;
    }
    if (t < 0.0f) {
        t = 0.0f;
    }
    if (t > 1.0f) {
        t = 1.0f;
    }
    return distance(px, py, ax + t * abx, ay + t * aby);
}

static float defence_kick_speed(float gap, float carry, float difficulty) {
    float dist_ball = gap - PLAYER_SIZE - BALL_SIZE;
    float factor = 1.0f - 0.25f * dist_ball / KICKABLE_MARGIN;
    if (factor < 0.0f) {
        factor = 0.0f;
    }
    float accel = command_power(difficulty, MAX_POWER) * KICK_POWER_RATE;
    accel *= factor;
    if (accel > BALL_ACCEL_MAX) {
        accel = BALL_ACCEL_MAX;
    }
    float speed = carry + accel;
    if (speed > BALL_SPEED_MAX) {
        speed = BALL_SPEED_MAX;
    }
    if (speed < 0.0f) {
        speed = 0.0f;
    }
    return speed;
}

static float defence_separation(int steps, float kick_v, float gap,
    float dash_accel, float player_v) {
    float decay = BALL_DECAY;
    float ball = kick_v * (1.0f - powf(decay, (float)steps)) / (1.0f - decay);
    float p = PLAYER_DECAY;
    if (steps <= 1) {
        return ball + gap - player_v;
    }
    int dashes = steps - 1;
    float step = dash_accel / (1.0f - p);
    float pn = powf(p, (float)dashes);
    float run = step * ((float)dashes - p * (1.0f - pn) / (1.0f - p));
    run += player_v * p * (1.0f - pn) / (1.0f - p);
    return ball + gap - player_v - run;
}

static float defence_player_speed(int steps, float dash_accel, float player_v) {
    float p = PLAYER_DECAY;
    if (steps <= 1) {
        return player_v * p;
    }
    int dashes = steps - 1;
    float settled = dash_accel * p / (1.0f - p);
    float pn = powf(p, (float)dashes);
    return settled * (1.0f - pn) + player_v * p * pn;
}

static int defence_catch_steps(float kick_v, float gap, float dash_accel,
    float player_v) {
    float kickable = PLAYER_SIZE + BALL_SIZE + KICKABLE_MARGIN;
    int hi = 2;
    while (hi < 4096 && defence_separation(hi, kick_v, gap, dash_accel,
        player_v) > kickable) {
        hi *= 2;
    }
    int lo = 1;
    while (lo + 1 < hi) {
        int mid = (lo + hi) / 2;
        if (defence_separation(mid, kick_v, gap, dash_accel, player_v)
            > kickable) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return hi;
}

static int defence_shot_cycles(float ball_x, float ball_y, float goal_x,
    float difficulty) {
    float dx = goal_x - ball_x;
    float dy = -ball_y;
    float to_center = sqrtf(dx * dx + dy * dy);
    float dist = to_center;
    if (fabsf(dx) > 1.0f) {
        float outside = goal_x + copysignf(BALL_SIZE, goal_x);
        dist = (outside - ball_x) * to_center / dx;
    }
    float gap = PLAYER_SIZE + BALL_SIZE + 0.45f;
    float carry = 0.0f;
    float player_v = 0.0f;
    float dash_accel = command_power(difficulty, MAX_DASH_POWER);
    dash_accel *= DASH_POWER_RATE;
    if (dash_accel > PLAYER_ACCEL_MAX) {
        dash_accel = PLAYER_ACCEL_MAX;
    }
    int cycles = 0;
    for (int kick = 0; kick < 8 && dist > 1.0e-3f; kick++) {
        float kick_v = defence_kick_speed(gap, carry, difficulty);
        float asymptote = kick_v / (1.0f - BALL_DECAY);
        int n_score = 100000;
        if (dist < asymptote) {
            float ratio = 1.0f - dist * (1.0f - BALL_DECAY) / kick_v;
            float flight = logf(ratio) / logf(BALL_DECAY);
            if (flight < 1.0f) {
                flight = 1.0f;
            }
            n_score = (int)ceilf(flight);
        }
        int n_catch = defence_catch_steps(kick_v, gap, dash_accel, player_v);
        if (n_score <= n_catch) {
            cycles += n_score;
            break;
        }
        float decay_n = powf(BALL_DECAY, (float)n_catch);
        float traveled = kick_v * (1.0f - decay_n) / (1.0f - BALL_DECAY);
        carry = kick_v * decay_n;
        gap = defence_separation(n_catch, kick_v, gap, dash_accel, player_v);
        player_v = defence_player_speed(n_catch, dash_accel, player_v);
        dist -= traveled;
        cycles += n_catch;
    }
    if (cycles < 1) {
        cycles = 1;
    }
    return cycles;
}

static void place_goalie_on_shot(Stadiums *stadiums, int stadium_index, int goalie,
    float ball_x, float ball_y, float goal_x, float mouth, float inner) {
    float along = fabsf(goal_x - ball_x);
    float touch = PLAYER_SIZE + BALL_SIZE + KICKABLE_MARGIN;
    float u_min = 0.0f;
    float u_max = 1.0f;
    if (along > 1.0f) {
        u_min = touch / along;
        u_max = 1.0f - 1.0f / along;
    }
    if (u_min >= u_max) {
        place_player_in_their_goal_area(stadiums, stadium_index, goalie);
        return;
    }
    float span = u_max * u_max - u_min * u_min;
    float u = sqrtf(u_min * u_min + drand(&stadiums->seed[stadium_index], 0.0f, 1.0f) * span);
    float v_cut = 0.0f;
    if (mouth > 1.0e-3f) {
        v_cut = inner / (2.0f * mouth);
    }
    float v = 0.0f;
    if (v_cut <= 0.0f || v_cut >= 0.5f) {
        v = drand(&stadiums->seed[stadium_index], -0.5f, 0.5f);
    } else {
        float side = 0.5f - v_cut;
        v = v_cut + drand(&stadiums->seed[stadium_index], 0.0f, side);
        if (brand(&stadiums->seed[stadium_index], 0.5f)) {
            v = -v;
        }
    }
    float x = ball_x + u * (goal_x - ball_x);
    float y = ball_y + u * (0.0f - ball_y) + u * v * mouth;
    float pitch_y = PITCH_WIDTH * 0.5f - 1.0f;
    y = clamp(y, -pitch_y, pitch_y);
    float ang = atan2f(ball_y - y, ball_x - x) * (180.0f / MY_PIf);
    stadium_movePlayer(stadiums, stadium_index, goalie, x, y,
        normalize_angle_deg(ang), 0.0f, 0.0f);
}

static void setup_field_defence(Stadiums *stadiums, int stadium_index, float difficulty,
    Side primary_side, int num_players, int num_agents,
    int agent_to_player_index_offset, int max_start_time) {
    float own_goal_x = -PITCH_LENGTH * 0.5f;
    float into_pitch = 1.0f;
    if (primary_side == RIGHT) {
        own_goal_x = PITCH_LENGTH * 0.5f;
        into_pitch = -1.0f;
    }

    float near_depth = 11.0f;
    float box_depth = (PITCH_LENGTH * 0.5f - 44.0f) - 2.0f;
    float easy_far = near_depth + box_depth;
    float far_depth = easy_far
        + difficulty * (PITCH_LENGTH * 0.5f - easy_far);
    float near_x = own_goal_x + into_pitch * near_depth;
    float far_x = own_goal_x + into_pitch * far_depth;
    float y_half = 5.0f + difficulty * ((PITCH_WIDTH * 0.5f - 1.0f) - 5.0f);
    float ball_x = drand(&stadiums->seed[stadium_index], near_x, far_x);
    float ball_y = drand(&stadiums->seed[stadium_index], -y_half, y_half);
    stadium_moveBall(stadiums, stadium_index, ball_x, ball_y, 0.0f, 0.0f);

    int agent_lo = agent_to_player_index_offset;
    int agent_hi = agent_lo + num_agents;
    int opponents[NUM_PLAYERS];
    int n_opponents = 0;
    for (int i = 0; i < num_players; i++) {
        int p = STADIUM_PLAYER_INDEX(stadium_index, i);
        int is_agent = i >= agent_lo && i < agent_hi;
        if (!is_agent && !stadiums->players.goalie[p]) {
            opponents[n_opponents] = i;
            n_opponents += 1;
        }
    }
    assert(n_opponents > 0);
    int shooter = opponents[fast_rand_u64(&stadiums->seed[stadium_index]) % (unsigned)n_opponents];

    float dx = own_goal_x - ball_x;
    float dy = -ball_y;
    float len = sqrtf(dx * dx + dy * dy);
    float kick_reach = PLAYER_SIZE + BALL_SIZE + 0.45f;
    float shooter_x = ball_x;
    float shooter_y = ball_y;
    if (len > 1.0f) {
        shooter_x = ball_x - dx / len * kick_reach;
        shooter_y = ball_y - dy / len * kick_reach;
    }
    float shooter_ang = atan2f(-shooter_y, own_goal_x - shooter_x)
        * (180.0f / MY_PIf);
    stadium_movePlayer(stadiums, stadium_index, shooter, shooter_x, shooter_y,
        normalize_angle_deg(shooter_ang), 0.0f, 0.0f);
    ball_x = stadiums->ball_pos_x[stadium_index];
    ball_y = stadiums->ball_pos_y[stadium_index];

    int cycles = defence_shot_cycles(ball_x, ball_y, own_goal_x, difficulty);
    float touch = PLAYER_SIZE + BALL_SIZE + KICKABLE_MARGIN;
    float keep_out = (float)cycles * PLAYER_SPEED_MAX + touch;
    float post_y = GOAL_WIDTH * 0.5f;
    float pitch_x = PITCH_LENGTH * 0.5f - 1.0f;
    float pitch_y = PITCH_WIDTH * 0.5f - 1.0f;

    for (int i = 0; i < num_players; i++) {
        if (i == shooter) {
            continue;
        }
        int p = STADIUM_PLAYER_INDEX(stadium_index, i);
        if (stadiums->players.goalie[p]) {
            int ours = i >= agent_lo && i < agent_hi;
            float mouth = KICKABLE_MARGIN
                + difficulty * (GOAL_WIDTH - KICKABLE_MARGIN);
            float speed_frac = 0.1f + difficulty * 0.8f;
            float reach = 2.0f * (float)cycles * PLAYER_SPEED_MAX * speed_frac;
            float cone_chance = 0.9f * (1.0f - difficulty);
            if (ours && brand(&stadiums->seed[stadium_index], cone_chance)) {
                place_goalie_on_shot(stadiums, stadium_index, i, ball_x, ball_y,
                    own_goal_x, mouth, 0.0f);
            } else if (ours) {
                place_goalie_on_shot(stadiums, stadium_index, i, ball_x, ball_y,
                    own_goal_x, reach, mouth);
            } else {
                place_player_in_their_penalty_area(stadiums, stadium_index, i);
            }
            continue;
        }
        float best_x = 0.0f;
        float best_y = 0.0f;
        float best_clear = -1.0f;
        for (int attempt = 0; attempt < 64; attempt++) {
            float x = drand(&stadiums->seed[stadium_index], -pitch_x, pitch_x);
            float y = drand(&stadiums->seed[stadium_index], -pitch_y, pitch_y);
            float clear = distance(x, y, ball_x, ball_y);
            float edge = distance_to_segment(x, y, ball_x, ball_y,
                own_goal_x, post_y);
            if (edge < clear) {
                clear = edge;
            }
            edge = distance_to_segment(x, y, ball_x, ball_y,
                own_goal_x, -post_y);
            if (edge < clear) {
                clear = edge;
            }
            if (clear > best_clear) {
                best_clear = clear;
                best_x = x;
                best_y = y;
            }
            if (clear >= keep_out) {
                break;
            }
        }
        float ang = drand(&stadiums->seed[stadium_index], -180.0f, 180.0f);
        stadium_movePlayer(stadiums, stadium_index, i, best_x, best_y, ang, 0.0f, 0.0f);
    }
    stadiums->time[stadium_index] = drand(&stadiums->seed[stadium_index], 0, max_start_time);
    changePlayMode(stadiums, stadium_index, PM_PlayOn, NEUTRAL);
}

static void setup_field_full_match(Stadiums *stadiums, int stadium_index, int num_players) {
    stadium_moveBall(stadiums, stadium_index, 0.0f, 0.0f, 0.0f, 0.0f);
    for (int i = 0; i < num_players; i++) {
        int p = STADIUM_PLAYER_INDEX(stadium_index, i);
        if (stadiums->players.goalie[p]) {
            place_player_in_their_goal_area(stadiums, stadium_index, i);
        } else {
            place_player_in_their_field(stadiums, stadium_index, i);
        }
    }
    changePlayMode(stadiums, stadium_index, PM_PlayOn, NEUTRAL);
}

#endif // FIELD_SETUP_H
