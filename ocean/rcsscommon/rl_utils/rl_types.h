#ifndef RL_TYPES_H
#define RL_TYPES_H

#ifndef NUM_AGENTS
#define NUM_AGENTS 22
#endif

#ifndef PUF_STEPS_PER_SEC
#define PUF_STEPS_PER_SEC 60
#endif

#ifndef NUM_ATNS
#define NUM_ATNS 3
#endif

#ifndef ACT_SIZES
#define ACT_SIZES {5, 21, 37}
#endif

#ifndef OBS_AUXILIARY_STRIDE
#define OBS_AUXILIARY_STRIDE 1
#define OBS_PLAYMODE_STRIDE 2
#define OBS_BALL_STRIDE 4
#define OBS_SELF_STAMINA 3
#define OBS_PLAYER_STRIDE 9
#define OBS_COMMON_STRIDE (OBS_AUXILIARY_STRIDE + OBS_PLAYMODE_STRIDE + OBS_BALL_STRIDE \
    + OBS_SELF_STAMINA + NUM_PLAYERS * OBS_PLAYER_STRIDE)
#endif

#define NUM_TASKS 3

typedef enum {
    TASK_ATTACK = 0,
    TASK_DEFENCE = 1,
    TASK_FULL_MATCH = 2,
} TaskId;

typedef struct {
    float reward[NUM_AGENTS];
    int terminal;
} AgentReward;

typedef struct {
    float agents_return[NUM_AGENTS];
    int agents_tick[NUM_AGENTS];
    int tick;
    int episode_fault_left;
    int episode_fault_right;
    int episode_timeout;
} CommonEpisodeStats;

typedef struct {
    int primary_side;
    int task_id;
} CommonEpisodeSettings;

typedef struct {
    int id;
    float probability;
    float difficulty;
    float success_rate;
    int max_start_time;
    int end_time;
} Task;

typedef struct {
    int primary_task_id;
    float progress;
    float success_update_rate;
    float target_success_rate;
    float difficulty_rate;
    Task tasks[NUM_TASKS];
} Curriculum;

typedef struct {
    float progress;
    float probability[NUM_TASKS];
    float difficulty[NUM_TASKS];
    float success_rate[NUM_TASKS];
    float steps[NUM_TASKS];
} CurriculumLog;

typedef struct {
    float perf;
    float score;
    float episode_return;
    float episode_length;
    float win_left;
    float win_right;
    float draw;
    float left_goal;
    float right_goal;
    float fault_left;
    float fault_right;
    float timeout;
} CommonLog;

#endif // RL_TYPES_H
