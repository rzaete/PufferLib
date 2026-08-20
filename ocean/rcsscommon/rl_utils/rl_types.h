#ifndef RL_TYPES_H
#define RL_TYPES_H

#ifndef NUM_AGENTS
#define NUM_AGENTS 22
#endif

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
    int max_ticks;
    int early_terminal;
} CommonEpisodeSettings;

typedef struct {
    float difficulty;
    float success_rate;
    float success_update_rate;
    float target_success_rate;
    float difficulty_rate;
} Curriculum;

typedef struct {
    int initial_max_ticks;
} EnvSettings;

typedef struct {
    float difficulty;
    float success_rate;
} CurriculumLog;

typedef struct {
    float perf;
    float score;
    float episode_return;
    float episode_length;
    float left_goal;
    float right_goal;
    float fault_left;
    float fault_right;
    float timeout;
} CommonLog;

#endif // RL_TYPES_H