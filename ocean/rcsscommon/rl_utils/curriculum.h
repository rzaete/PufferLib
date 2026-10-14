#ifndef CURRICULUM_H
#define CURRICULUM_H

typedef float obs_t;

#include "basics/math_utils.h"
#include "pufferenv.h"
#include "rl_types.h"
#include "rcss_engine/gameplay.h"
#include "rcss_engine/stadium.h"
#include "rcss_engine/rcss_utils.h"
#include "task.h"

#define CURRICULUM_PRIMARY_PROBABILITY_AT_0 0.02f
#define CURRICULUM_PRIMARY_PROBABILITY_AT_1 0.8f

static void curriculum_set_task_probabilities(Curriculum *curriculum) {
    float span = CURRICULUM_PRIMARY_PROBABILITY_AT_1
        - CURRICULUM_PRIMARY_PROBABILITY_AT_0;
    float primary = CURRICULUM_PRIMARY_PROBABILITY_AT_0
        + curriculum->progress * span;
    float other = (1.0f - primary) / (float)(NUM_TASKS - 1);
    for (int i = 0; i < NUM_TASKS; i++) {
        float probability = other;
        if (i == curriculum->primary_task_id) {
            probability = primary;
        }
        curriculum->tasks[i].probability = probability;
    }
}

static int sample_task(Curriculum *curriculum, unsigned int *seed) {
    float u = drand(seed, 0.0f, 1.0f);
    float cumulative = 0.0f;
    for (int i = 0; i < NUM_TASKS; i++) {
        cumulative += curriculum->tasks[i].probability;
        if (u < cumulative) {
            return curriculum->tasks[i].id;
        }
    }
    return curriculum->primary_task_id;
}

void curriculum_update(Curriculum *curriculum, int task_id, float result) {
    Task *task = &curriculum->tasks[task_id];
    float rate = curriculum->success_update_rate;
    task->success_rate = (1.0f - rate) * task->success_rate + rate * result;
    if (curriculum->difficulty_rate <= 0.0f) {
        return;
    }
    task->difficulty += curriculum->difficulty_rate
        * (task->success_rate - curriculum->target_success_rate);
    if (task->difficulty < 0.0f) {
        task->difficulty = 0.0f;
    }
    if (task->difficulty > 1.0f) {
        task->difficulty = 1.0f;
    }

    int mastered = 1;
    float bar = curriculum->target_success_rate;
    for (int i = 0; i < NUM_TASKS; i++) {
        if (i == curriculum->primary_task_id) {
            continue;
        }
        Task *other = &curriculum->tasks[i];
        if (other->success_rate < bar || other->difficulty < bar) {
            mastered = 0;
            break;
        }
    }
    if (mastered) {
        curriculum->progress += curriculum->difficulty_rate;
    } else {
        curriculum->progress -= curriculum->difficulty_rate;
    }
    if (curriculum->progress < 0.0f) {
        curriculum->progress = 0.0f;
    }
    if (curriculum->progress > 1.0f) {
        curriculum->progress = 1.0f;
    }
    curriculum_set_task_probabilities(curriculum);
}

void init_curriculum(Dict *kwargs, Curriculum *curriculum) {
    assert(NUM_TASKS >= 2);
    assert(TASK_FULL_MATCH + 1 == NUM_TASKS);
    curriculum->primary_task_id = TASK_FULL_MATCH;
    curriculum->progress = (float)dict_get(kwargs, "curriculum_progress");
    curriculum->success_update_rate = (float)dict_get(kwargs, "success_update_rate");
    curriculum->target_success_rate = (float)dict_get(kwargs, "target_success_rate");
    curriculum->difficulty_rate = (float)dict_get(kwargs, "difficulty_rate");
    float difficulty[NUM_TASKS];
    difficulty[TASK_ATTACK] = (float)dict_get(kwargs, "attack_difficulty");
    difficulty[TASK_DEFENCE] = (float)dict_get(kwargs, "defence_difficulty");
    difficulty[TASK_FULL_MATCH] = (float)dict_get(kwargs, "full_match_difficulty");
    int max_start_times[NUM_TASKS], end_times[NUM_TASKS];
    max_start_times[TASK_ATTACK] = (int)dict_get(kwargs, "attack_max_start_time");
    max_start_times[TASK_DEFENCE] = (int)dict_get(kwargs, "defence_max_start_time");
    max_start_times[TASK_FULL_MATCH] = 0;
    end_times[TASK_ATTACK] = (int)dict_get(kwargs, "attack_end_time");
    end_times[TASK_DEFENCE] = (int)dict_get(kwargs, "defence_end_time");
    end_times[TASK_FULL_MATCH] = (int)dict_get(kwargs, "full_match_end_time");
    for (int i = 0; i < NUM_TASKS; i++) {
        curriculum->tasks[i].id = i;
        curriculum->tasks[i].difficulty = difficulty[i];
        curriculum->tasks[i].success_rate = 0.0f;
        curriculum->tasks[i].max_start_time = max_start_times[i];
        curriculum->tasks[i].end_time = end_times[i];
        curriculum->tasks[i].probability = 0.0f;
    }
    curriculum_set_task_probabilities(curriculum);
}

void update_curriculum_log(const Curriculum *curriculum,
    CurriculumLog *curriculum_log, int task_id, int steps) {
    curriculum_log->progress += curriculum->progress;
    curriculum_log->steps[task_id] += (float)steps;
    for (int i = 0; i < NUM_TASKS; i++) {
        curriculum_log->probability[i] += curriculum->tasks[i].probability;
        curriculum_log->difficulty[i] += curriculum->tasks[i].difficulty;
        curriculum_log->success_rate[i] += curriculum->tasks[i].success_rate;
    }
}

void submit_curriculum_log(CurriculumLog *curriculum_log, Dict *out) {
    float total_steps = 0.0f;
    for (int i = 0; i < NUM_TASKS; i++) {
        total_steps += curriculum_log->steps[i];
    }

    for (int i = 0; i < NUM_TASKS; i++) {
        char key[64];
        float step_percent = 0.0f;
        if (total_steps > 0.0f) {
            step_percent = 100.0f * curriculum_log->steps[i] / total_steps;
        }
        snprintf(key, sizeof(key), "%s_probability", task_name(i));
        dict_set(out, key, curriculum_log->probability[i]);
        snprintf(key, sizeof(key), "%s_difficulty", task_name(i));
        dict_set(out, key, curriculum_log->difficulty[i]);
        snprintf(key, sizeof(key), "%s_success_rate", task_name(i));
        dict_set(out, key, curriculum_log->success_rate[i]);
        snprintf(key, sizeof(key), "%s_step_percent", task_name(i));
        dict_set(out, key, step_percent);
    }
    dict_set(out, "progress", curriculum_log->progress);
}

#endif // CURRICULUM_H
