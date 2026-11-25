#ifndef STADIUM_H
#define STADIUM_H

#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include "basics/math_utils.h"

#pragma region constants

#ifndef TIME_REFEREE_ENABLED
#define TIME_REFEREE_ENABLED 1
#endif

#ifndef BALL_STUCK_REFEREE_ENABLED
#define BALL_STUCK_REFEREE_ENABLED 1
#endif

#ifndef OFFSIDE_REFEREE_ENABLED
#define OFFSIDE_REFEREE_ENABLED 1
#endif

#ifndef FREE_KICK_REFEREE_ENABLED
#define FREE_KICK_REFEREE_ENABLED 1
#endif

#ifndef TOUCH_REFEREE_ENABLED
#define TOUCH_REFEREE_ENABLED 1
#endif

#ifndef CATCH_REFEREE_ENABLED
#define CATCH_REFEREE_ENABLED 1
#endif

#ifndef FOUL_REFEREE_ENABLED
#define FOUL_REFEREE_ENABLED 1
#endif

#ifndef PENALTY_REFEREE_ENABLED
#define PENALTY_REFEREE_ENABLED 1
#endif

#if TIME_REFEREE_ENABLED || BALL_STUCK_REFEREE_ENABLED || OFFSIDE_REFEREE_ENABLED || FREE_KICK_REFEREE_ENABLED || TOUCH_REFEREE_ENABLED || CATCH_REFEREE_ENABLED || FOUL_REFEREE_ENABLED || PENALTY_REFEREE_ENABLED
#define REFEREES_ENABLED 1
#endif

#ifndef NUM_PLAYERS
#define NUM_PLAYERS 22
#endif

#define MIN_DASH_POWER 0
#define MAX_DASH_POWER 100
#define MIN_DASH_ANGLE -180
#define MAX_DASH_ANGLE 180
#define DASH_ANGLE_STEP 1
#define DASH_POWER_RATE 0.006f
#define DASH_POWER_RATE_DELTA_MIN 0
#define DASH_POWER_RATE_DELTA_MAX 0
#define NEW_DASH_POWER_RATE_DELTA_MIN -0.0012f
#define NEW_DASH_POWER_RATE_DELTA_MAX 0.0008f
#define BACK_DASH_RATE 0.7f
#define SIDE_DASH_RATE 0.4f
#define SLOWNESS_ON_TOP_FOR_LEFT 1
#define SLOWNESS_ON_TOP_FOR_RIGHT 1
#define MIN_MOMENT -180
#define MAX_MOMENT 180
#define MIN_NECK_MOMENT -180
#define MAX_NECK_MOMENT 180
#define MIN_NECK_ANGLE -90
#define MAX_NECK_ANGLE 90
#define MIN_CATCH_ANGLE -90
#define MAX_CATCH_ANGLE 90
#define MIN_POWER -100
#define MAX_POWER 100
#define TACKLE_CYCLES 10
#define TACKLE_DIST 2
#define TACKLE_BACK_DIST 0
#define TACKLE_EXPONENT 6
#define FOUL_EXPONENT 10
#define TACKLE_WIDTH 1.25f
#define MAX_TACKLE_POWER 100
#define MAX_BACK_TACKLE_POWER 0
#define TACKLE_POWER_RATE 0.027f
#define TACKLE_RAND_FACTOR 2
#define RED_CARD_PROBABILITY 0
#define FOUL_CYCLES 5
#define TEAM_L_DIRECTION 0
#define TEAM_R_DIRECTION MY_PIf

#define PITCH_LENGTH 105.0f
#define PITCH_WIDTH 68.0f
#define PITCH_MARGIN 5.0f
#define GOAL_POST_RADIUS 0.06f
#define GOAL_WIDTH 14.02f
#define GOAL_AREA_LENGTH 5.5f
#define GOAL_AREA_WIDTH 18.32f
#define PENALTY_AREA_LENGTH 16.5f
#define PENALTY_AREA_WIDTH 40.32f
#define CORNER_KICK_MARGIN 1
#define PEN_DIST_X 42.5f

#define BALL_SIZE 0.085f
#define BALL_DECAY 0.94f
#define BALL_RAND 0.05f
#define BALL_SPEED_MAX 3
#define BALL_ACCEL_MAX 2.7f
#define STOPPED_BALL_VEL 0.01f
#define PLAYER_TYPES 18
#define PLAYER_RAND 0.1f
#define PLAYER_SIZE 0.3f
#define PLAYER_SIZE_DELTA_FACTOR -100
#define PLAYER_SPEED_MAX 1.05f
#define PLAYER_SPEED_MAX_MIN 0.75f
#define PLAYER_SPEED_MAX_DELTA_MIN 0
#define PLAYER_SPEED_MAX_DELTA_MAX 0
#define PLAYER_ACCEL_MAX 1
#define PLAYER_DECAY 0.4f
#define PLAYER_DECAY_DELTA_MIN -0.1f
#define PLAYER_DECAY_DELTA_MAX 0.1f
#define INERTIA_MOMENT 5
#define INERTIA_MOMENT_DELTA_FACTOR 25
#define KICKABLE_MARGIN 0.7f
#define KICKABLE_MARGIN_DELTA_MIN -0.1f
#define KICKABLE_MARGIN_DELTA_MAX 0.1f
#define KICK_RAND 0.1f
#define KICK_RAND_DELTA_FACTOR 1
#define KICK_POWER_RATE 0.027f
#define KICK_POWER_RATE_DELTA_MIN 0
#define KICK_POWER_RATE_DELTA_MAX 0
#define FOUL_DETECT_PROBABILITY 0.5f
#define FOUL_DETECT_PROBABILITY_DELTA_FACTOR 0
#define STAMINA_CAPACITY 130600
#define STAMINA_MAX 8000
#define STAMINA_INC_MAX 45
#define STAMINA_INC_MAX_DELTA_FACTOR 0
#define NEW_STAMINA_INC_MAX_DELTA_FACTOR -6000
#define EXTRA_STAMINA 50
#define EXTRA_STAMINA_DELTA_MIN 0
#define EXTRA_STAMINA_DELTA_MAX 50
#define RECOVER_INIT 1
#define RECOVER_MIN 0.5f
#define RECOVER_DEC 0.002f
#define RECOVER_DEC_THR 0.3f
#define EFFORT_INIT 1
#define EFFORT_MAX_DELTA_FACTOR -0.004f
#define EFFORT_MIN_DELTA_FACTOR -0.004f
#define EFFORT_MIN 0.6f
#define EFFORT_DEC 0.005f
#define EFFORT_INC 0.01f
#define EFFORT_DEC_THR 0.3f
#define EFFORT_INC_THR 0.6f
#define HEAR_INC 1
#define HEAR_MAX 1
// #define HALF_TIME 300
#define HALF_TIME -1
#define NR_NORMAL_HALFS 2
#define EXTRA_HALF_TIME 100
#define NR_EXTRA_HALFS 2
#define PENALTY_SHOOT_OUTS true
#define GOLDEN_GOAL false
#define KICK_OFF_OFFSIDE true
#define KICK_OFF_CLEAR_DISTANCE 9.15f
#define BALL_STUCK_AREA 3
#define DROP_BALL_TIME 100
#define USE_OFFSIDE true
#define AFTER_OFFSIDE_WAIT 30
#define CLEAR_PLAYER_TIME 5
#define OFFSIDE_KICK_MARGIN 9.15f
#define OFFSIDE_ACTIVE_AREA_SIZE 2.5f
#define AFTER_FREE_KICK_FAULT_WAIT 30
#define FREE_KICK_FAULTS true
#define PROPER_GOAL_KICKS false
#define MAX_GOAL_KICKS 3
#define AFTER_GOAL_WAIT 50
#define AFTER_BACKPASS_WAIT 30
#define AFTER_CATCH_FAULT_WAIT 30
#define AFTER_FOUL_WAIT 30
#define PEN_COACH_MOVES_PLAYERS true
#define PEN_MAX_GOALIE_DIST_X 14
#define PEN_MAX_EXTRA_KICKS 5
#define PEN_NR_KICKS 5
#define PEN_RANDOM_WINNER false
#define PEN_BEFORE_SETUP_WAIT 10
#define PEN_SETUP_WAIT 70
#define PEN_READY_WAIT 10
#define PEN_TAKEN_WAIT 150
#define PEN_ALLOW_MULTI_KICKS true
#define CATCH_BAN_CYCLE 5
#define CATCHABLE_AREA_L 1.2f
#define CATCHABLE_AREA_W 1.0f
#define CATCH_PROBABILITY 1.0f
#define CATCHABLE_AREA_L_STRETCH_MIN 1.0f
#define CATCHABLE_AREA_L_STRETCH_MAX 1.3f
#define BACK_PASSES true
#define GOALIE_MAX_MOVES 2
#define VISIBLE_ANGLE 90.0f
#define VISIBLE_DISTANCE 3.0f

#define NUM_LINES 4
#define NUM_LANDMARKS 55
#define NUM_GOALS 2
#define NUM_BALLS 1
#define NARROW_VIEW_ANGLE_NOISE_TERM 1.0f
#define NORMAL_VIEW_ANGLE_NOISE_TERM 1.0f
#define WIDE_VIEW_ANGLE_NOISE_TERM 1.0f
#define QUANTIZE_STEP 0.1f
#define LANDMARK_QUANTIZE_STEP 0.01f

#pragma endregion

typedef enum {
    PM_Null,
    PM_BeforeKickOff,
    PM_TimeOver,
    PM_PlayOn,
    PM_KickOff,
    PM_KickIn,
    PM_FreeKick,
    PM_CornerKick,
    PM_GoalKick,
    PM_AfterGoal,
    PM_Drop_Ball,
    PM_OffSide,
    // [I.Noda:00/05/13] added for 3D viewer/commentator/small league
    PM_PK,
    PM_FirstHalfOver,
    PM_Pause,
    PM_Human,
    PM_Foul_Charge,
    PM_Foul_Push,
    PM_Foul_MultipleAttacker,
    PM_Foul_BallOut,
    PM_Back_Pass,
    PM_Free_Kick_Fault,
    PM_CatchFault,
    PM_IndFreeKick,
    PM_PenaltySetup,
    PM_PenaltyReady,
    PM_PenaltyTaken,
    PM_PenaltyMiss,
    PM_PenaltyScore,
    PM_Illegal_Defense,
    PM_MAX
} PlayMode;

typedef enum {
    STATE_DISABLE =         0x00000000,
    STATE_STAND =           0x00000001,
    STATE_KICK =            0x00000002,
    STATE_KICK_FAULT =      0x00000004,
    STATE_GOALIE =          0x00000008,
    STATE_CATCH =           0x00000010,
    STATE_CATCH_FAULT =     0x00000020,
    STATE_BALL_TO_PLAYER =  0x00000040,
    STATE_PLAYER_TO_BALL =  0x00000080,
    STATE_DISCARD =         0x00000100,
    STATE_LOST =            0x00000200, // [I.Noda:00/05/13] added for 3D viewer/commentator/small league
    STATE_BALL_COLLIDE =    0x00000400, // player collided with the ball
    STATE_PLAYER_COLLIDE =  0x00000800, // player collided with another player
    STATE_TACKLE =          0x00001000,
    STATE_TACKLE_FAULT =    0x00002000,
    STATE_BACK_PASS =       0x00004000,
    STATE_FREE_KICK_FAULT = 0x00008000,
    STATE_POST_COLLIDE =    0x00010000, // player collided with goal posts
    STATE_FOUL_CHARGED =    0x00020000, // player is frozen by intentional tackle foul
    STATE_YELLOW_CARD =     0x00040000,
    STATE_RED_CARD =        0x00080000,
    STATE_ILLEGAL_DEFENSE = 0x00100000,
} PlayerState;

typedef enum {
    LEFT = 1,
    NEUTRAL = 0,
    RIGHT = -1
} Side;

typedef enum {
    MOVE,
    DASH,
    TURN,
    KICK,
    TACKLE,
    NONE
} CommandType;

typedef enum {
    NARROW,
    NORMAL,
    WIDE
} ViewWidth;

typedef enum {
    F_C,
    F_C_T,
    F_C_B,
    F_R_T,
    F_R_B,
    F_L_T,
    F_L_B,
    F_G_R_B,
    G_R,
    F_G_R_T,
    F_G_L_B,
    G_L,
    F_G_L_T,
    F_P_R_B,
    F_P_R_C,
    F_P_R_T,
    F_P_L_B,
    F_P_L_C,
    F_P_L_T,
    F_T_0,
    F_T_R_10,
    F_T_R_20,
    F_T_R_30,
    F_T_R_40,
    F_T_R_50,
    F_T_L_10,
    F_T_L_20,
    F_T_L_30,
    F_T_L_40,
    F_T_L_50,
    F_B_0,
    F_B_R_10,
    F_B_R_20,
    F_B_R_30,
    F_B_R_40,
    F_B_R_50,
    F_B_L_10,
    F_B_L_20,
    F_B_L_30,
    F_B_L_40,
    F_B_L_50,
    F_R_0,
    F_R_T_10,
    F_R_T_20,
    F_R_T_30,
    F_R_B_10,
    F_R_B_20,
    F_R_B_30,
    F_L_0,
    F_L_T_10,
    F_L_T_20,
    F_L_T_30,
    F_L_B_10,
    F_L_B_20,
    F_L_B_30,
    UNKNOWN_FLAG,
    UNKNOWN_GOAL,
} LandmarkId;

typedef enum {
    BALL_ID_DEFAULT,
    UNKNOWN_BALL,
} BallId;

typedef enum {
    PLAYER_ID_DEFAULT,
    UNKNOWN_PLAYER,
} PlayerId;

typedef enum {
    PLAYER_ACTION_NONE,
    PLAYER_TACKLING,
    PLAYER_KICKING,
} PlayerAction;

typedef enum {
    LINE_L,
    LINE_R,
    LINE_T,
    LINE_B,
    UNKNOWN_LINE,
} LineId;

typedef struct {
    float extra_stamina;
    float dash_power_rate;
    float player_size;
    float effort_max;
    float effort_min;
    float stamina_inc_max;
    float player_speed_max;
    float player_decay;
    float kick_rand;
    float inertia_moment;
    float kickable_margin;
    float kick_power_rate;
    float foul_detect_probability;
    float catchable_area_l_stretch;

    float unum_far_length;
    float unum_too_far_length;
    float team_far_length;
    float team_too_far_length;
    float player_max_observation_length;
    float ball_vel_far_length;
    float ball_vel_too_far_length;
    float ball_max_observation_length;
    float land_vel_far_length;
    float land_vel_too_far_length;
    float flag_max_observation_length;
} MyHeteroPlayer;

typedef struct {
    Side side[NUM_PLAYERS];
    bool goalie[NUM_PLAYERS];
    int unum[NUM_PLAYERS];
    bool enable[NUM_PLAYERS];
    int32_t state[NUM_PLAYERS];
    
    float pos_x[NUM_PLAYERS];
    float pos_y[NUM_PLAYERS];
    float vel_x[NUM_PLAYERS];
    float vel_y[NUM_PLAYERS];
    float accel_x[NUM_PLAYERS];
    float accel_y[NUM_PLAYERS];

    float angle_body[NUM_PLAYERS];
    float angle_body_committed[NUM_PLAYERS];
    float angle_neck[NUM_PLAYERS];
    float angle_neck_committed[NUM_PLAYERS];

    float max_speed[NUM_PLAYERS];
    float max_accel[NUM_PLAYERS];
    float decay[NUM_PLAYERS];
    float size[NUM_PLAYERS];
    float kick_rand[NUM_PLAYERS];

    float randp[NUM_PLAYERS];

    float stamina[NUM_PLAYERS];
    float effort[NUM_PLAYERS];
    float recovery[NUM_PLAYERS];
    float stamina_capacity[NUM_PLAYERS];
    float consumed_stamina[NUM_PLAYERS];

    float post_collision_pos_x[NUM_PLAYERS];
    float post_collision_pos_y[NUM_PLAYERS];
    int collision_count[NUM_PLAYERS];
    bool collided[NUM_PLAYERS];

    bool ball_collide[NUM_PLAYERS];
    bool player_collide[NUM_PLAYERS];
    bool post_collide[NUM_PLAYERS];

    bool command_done[NUM_PLAYERS];
    bool turn_neck_done[NUM_PLAYERS];
    bool done_received[NUM_PLAYERS];

    CommandType left_leg_command_type[NUM_PLAYERS];
    CommandType right_leg_command_type[NUM_PLAYERS];
    float left_leg_dash_power[NUM_PLAYERS];
    float right_leg_dash_power[NUM_PLAYERS];
    float left_leg_dash_dir[NUM_PLAYERS];
    float right_leg_dash_dir[NUM_PLAYERS];

    int kick_cycles[NUM_PLAYERS];
    int dash_cycles[NUM_PLAYERS];
    int tackle_cycles[NUM_PLAYERS];
    int foul_cycles[NUM_PLAYERS];

    int kick_count[NUM_PLAYERS];
    int dash_count[NUM_PLAYERS];
    int tackle_count[NUM_PLAYERS];
    int foul_count[NUM_PLAYERS];
    int turn_count[NUM_PLAYERS];
    int catch_count[NUM_PLAYERS];
    int move_count[NUM_PLAYERS];
    int turn_neck_count[NUM_PLAYERS];
    int change_focus_count[NUM_PLAYERS];
    int change_view_count[NUM_PLAYERS];
    // int say_count[NUM_PLAYERS];
    int card_count[NUM_PLAYERS];

    MyHeteroPlayer player_type[NUM_PLAYERS];

    int hear_capacity_from_teammate[NUM_PLAYERS];
    int hear_capacity_from_opponent[NUM_PLAYERS];
    int goalie_catch_ban[NUM_PLAYERS];
    int goalie_moves_since_catch[NUM_PLAYERS];

    float visible_angle[NUM_PLAYERS];
    int visual_send_interval[NUM_PLAYERS];
    ViewWidth view_width[NUM_PLAYERS];
    float focus_dist[NUM_PLAYERS];
    float focus_dir[NUM_PLAYERS];

    int visual_send_count[NUM_PLAYERS];
    float cached_focus_point_x[NUM_PLAYERS];
    float cached_focus_point_y[NUM_PLAYERS];
    
    int seen_landmarks_count[NUM_PLAYERS];
    LandmarkId seen_landmarks_id[NUM_PLAYERS][NUM_LANDMARKS];
    float seen_landmarks_dist[NUM_PLAYERS][NUM_LANDMARKS];
    float seen_landmarks_dir[NUM_PLAYERS][NUM_LANDMARKS];
    bool seen_landmarks_has_vel_info[NUM_PLAYERS][NUM_LANDMARKS];
    float seen_landmarks_dist_change[NUM_PLAYERS][NUM_LANDMARKS];
    float seen_landmarks_dir_change[NUM_PLAYERS][NUM_LANDMARKS];

    int seen_balls_count[NUM_PLAYERS];
    BallId seen_balls_id[NUM_PLAYERS][NUM_BALLS];
    float seen_balls_dist[NUM_PLAYERS][NUM_BALLS];
    float seen_balls_dir[NUM_PLAYERS][NUM_BALLS];
    bool seen_balls_has_vel_info[NUM_PLAYERS][NUM_BALLS];
    float seen_balls_dist_change[NUM_PLAYERS][NUM_BALLS];
    float seen_balls_dir_change[NUM_PLAYERS][NUM_BALLS];

    int seen_players_count[NUM_PLAYERS];
    PlayerId seen_players_id[NUM_PLAYERS][NUM_PLAYERS - 1];
    Side seen_players_side[NUM_PLAYERS][NUM_PLAYERS - 1];
    int seen_players_unum[NUM_PLAYERS][NUM_PLAYERS - 1];
    int seen_players_is_goalie[NUM_PLAYERS][NUM_PLAYERS - 1];
    float seen_players_dist[NUM_PLAYERS][NUM_PLAYERS - 1];
    float seen_players_dir[NUM_PLAYERS][NUM_PLAYERS - 1];
    bool seen_players_has_vel_info[NUM_PLAYERS][NUM_PLAYERS - 1];
    float seen_players_dist_change[NUM_PLAYERS][NUM_PLAYERS - 1];
    float seen_players_dir_change[NUM_PLAYERS][NUM_PLAYERS - 1];
    bool seen_players_has_body_dir[NUM_PLAYERS][NUM_PLAYERS - 1];
    int seen_players_body_dir[NUM_PLAYERS][NUM_PLAYERS - 1];
    int seen_players_head_dir[NUM_PLAYERS][NUM_PLAYERS - 1];
    bool seen_players_has_action[NUM_PLAYERS][NUM_PLAYERS - 1];
    PlayerAction seen_players_action[NUM_PLAYERS][NUM_PLAYERS - 1];

    int seen_lines_count[NUM_PLAYERS];
    LineId seen_lines_id[NUM_PLAYERS][NUM_LINES];
    float seen_lines_dist[NUM_PLAYERS][NUM_LINES];
    float seen_lines_dir[NUM_PLAYERS][NUM_LINES];
} Players;

typedef struct {
    float pos_x[NUM_LANDMARKS];
    float pos_y[NUM_LANDMARKS];
    LandmarkId id[NUM_LANDMARKS];
} Landmarks;

typedef struct {
    float pos_x[NUM_GOALS];
    float pos_y[NUM_GOALS];
} Goals;

typedef struct {
    float pos_x[NUM_LINES];
    float pos_y[NUM_LINES];
    LineId line_id[NUM_LINES];
} Lines;

typedef struct {
    float startx;
    float starty;
    float endx;
    float endy;
} rect_t;

typedef struct {
    float x;
    float y;
    LandmarkId id;
} flag_t;

typedef struct {
    char side;
    float starty;
    float endy;
} goal_mouth_t;

typedef enum {
    RCSS2D_BODY_ACTION_DASH = 0,
    RCSS2D_BODY_ACTION_TURN = 1,
    RCSS2D_BODY_ACTION_KICK = 2,
    RCSS2D_BODY_ACTION_TACKLE = 3,
    RCSS2D_BODY_ACTION_GOALIE_CATCH = 4,
    RCSS2D_BODY_ACTION_MOVE = 5,
} Rcss2dBodyActionType;

typedef struct {
    Rcss2dBodyActionType body_action_type[NUM_PLAYERS];
    float body_action_param1[NUM_PLAYERS];
    float body_action_param2[NUM_PLAYERS];
    float neck_turn_moment[NUM_PLAYERS];
    bool change_view_width[NUM_PLAYERS];
    ViewWidth new_view_width[NUM_PLAYERS];
    float focus_change_moment_dist[NUM_PLAYERS];
    float focus_change_moment_dir[NUM_PLAYERS];
} Rcss2dActions;

typedef struct {
    Players players;
    PlayMode playmode;
    Side playmode_side;
    unsigned int seed;
    int time;
    int stoppage_time;
    int last_playon_start;
    Side kick_off_side;
    int8_t ball_catcher_index;
    
    float ball_size;
    float ball_pos_x;
    float ball_pos_y;
    float ball_vel_x;
    float ball_vel_y;
    float ball_accel_x;
    float ball_accel_y;
    float ball_max_speed;
    float ball_max_accel;
    float ball_decay;
    float ball_randp;
    float ball_post_collision_pos_x;
    float ball_post_collision_pos_y;
    int ball_collision_count;
    bool ball_collided;

    // Field
    Goals goals;
    int goals_size;
    Landmarks landmarks;
    int landmarks_size;
    Lines lines;

    bool team_left_enabled;
    bool team_right_enabled;
    int team_left_points;
    int team_right_points;
    int team_left_pen_taken;
    int team_right_pen_taken;
    int team_left_pen_point;
    int team_right_pen_point;
    bool team_left_pen_won;
    bool team_right_pen_won;

#if TIME_REFEREE_ENABLED
    int time_ref_s_half_time_count;
#endif

#if BALL_STUCK_REFEREE_ENABLED
    float ball_stuck_ref_last_ball_pos_x;
    float ball_stuck_ref_last_ball_pos_y;
    int ball_stuck_ref_counter;
#endif

#if OFFSIDE_REFEREE_ENABLED
    int offside_ref_last_kick_time;
    int offside_ref_last_kick_stoppage_time;
    float offside_ref_last_kick_accel_r;
    Side offside_ref_last_kicker_side;
    int offside_ref_after_offside_time;
    float offside_ref_offside_pos_x;
    float offside_ref_offside_pos_y;
    int offside_ref_offside_candidates_player_index[NUM_PLAYERS];
    float offside_ref_offside_candidates_pos_x[NUM_PLAYERS];
    float offside_ref_offside_candidates_pos_y[NUM_PLAYERS];
    uint8_t offside_ref_offside_candidates_size;
#endif

#if FREE_KICK_REFEREE_ENABLED
    int free_kick_ref_after_free_kick_fault_time;
    bool free_kick_ref_kick_taken;
    int free_kick_ref_kick_taker_dashes;
    int free_kick_ref_kick_taker_index;
    int free_kick_ref_timer;
    int free_kick_ref_goal_kick_count;
#endif

#if TOUCH_REFEREE_ENABLED
    int touch_ref_after_goal_time;
    bool touch_ref_indirect_mode;
    int touch_ref_last_touched_time;
    float touch_ref_last_touched_accel_r;
    int touch_ref_last_indirect_kicker_index;
    float touch_ref_prev_ball_pos_x;
    float touch_ref_prev_ball_pos_y;
    int touch_ref_last_touched_index;
#endif

#if CATCH_REFEREE_ENABLED
    bool catch_ref_team_l_touched;
    bool catch_ref_team_r_touched;
    int catch_ref_after_back_pass_time;
    int catch_ref_after_catch_fault_time;
    int catch_ref_before_last_back_passer_index;
    int catch_ref_last_back_passer_index;
    int catch_ref_last_back_passer_time;
#endif

#if FOUL_REFEREE_ENABLED
    int foul_ref_after_foul_time;
#endif

#if PENALTY_REFEREE_ENABLED
    float penalty_ref_prev_ball_pos_x;
    float penalty_ref_prev_ball_pos_y;
    bool penalty_ref_first_time;
    Side penalty_ref_pen_side;
    Side penalty_ref_cur_pen_taker;
    bool penalty_ref_timeover;
    int penalty_ref_timer;
    int penalty_ref_last_taker_index;
    int penalty_ref_pen_nr_taken;
    int penalty_ref_sLeftPenTaken[NUM_PLAYERS];
    int penalty_ref_sRightPenTaken[NUM_PLAYERS];
    int penalty_ref_sLeftPenTaken_size;
    int penalty_ref_sRightPenTaken_size;
#endif

    MyHeteroPlayer player_types[PLAYER_TYPES];
} Stadium;

#endif // STADIUM_H
