#ifndef ENV_UTILS_H
#define ENV_UTILS_H

// #define HALF_TICKS 3000
#define PUF_STEPS_PER_SEC 60

typedef float obs_t;

#include "pufferenv.h"
#include "raylib.h"
#include "rl_types.h"
#include "render/table.h"
#include "render/puffer_render.h"
#include "action_utils.h"
#include "reward_utils.h"


static void set_episode_stats(CommonEpisodeStats *episode_stats, Agent *agents, int num_agents) {
    for (int a = 0; a < num_agents; a++) {
        episode_stats->agents_return[a] += agents[a].rewards[0];
    }
}

void add_common_agents_logs(const Stadium *stadium, const CommonEpisodeStats *episode_stats, 
    const CommonEpisodeSettings *episode_settings, CommonLog *common_log) {
    common_log->episode_return += episode_stats->agents_return[0];
    common_log->episode_length += (float)episode_stats->agents_tick[0];
    common_log->left_goal += (float)stadium->team_left_points;
    common_log->right_goal += (float)stadium->team_right_points;
    common_log->fault_left += (float)episode_stats->episode_fault_left;
    common_log->fault_right += (float)episode_stats->episode_fault_right;
    common_log->timeout += (float)episode_stats->episode_timeout;
    common_log->perf += perf_early_terminal(stadium, episode_stats, episode_settings, (Side)episode_settings->primary_side);
    // log->perf += episode_settings->early_terminal
    //     ? perf_early_terminal(env, episode_settings->primary_side)
    //     : perf_fixed_horizon(env, episode_settings->primary_side);
    common_log->score += score_early_terminal(stadium, (Side)episode_settings->primary_side);
    // log->score += episode_settings->early_terminal
    //     ? score_early_terminal(env, episode_settings->primary_side)
    //     : score_fixed_horizon(env, episode_settings->primary_side);
}

void increment_ticks(CommonEpisodeStats *episode_stats, int num_agents) {
    for (int agent_index = 0; agent_index < num_agents; agent_index++) {
        episode_stats->agents_tick[agent_index] += 1;
    }

    episode_stats->tick += 1;
}

void apply_actions_for_agents(Stadium *stadium, Agent *agents, int num_agents, int agent_to_player_index_offset) {
    for (int a = 0; a < num_agents; a++)
        apply_actions_for_player(stadium, a + agent_to_player_index_offset, agents[a].actions);
}

void init_episode_settings(Dict* kwargs, CommonEpisodeSettings *episode_settings) {
    episode_settings->primary_side = (Side)dict_get(kwargs, "side");
    episode_settings->early_terminal = (int)dict_get(kwargs, "early_terminal");
    episode_settings->max_ticks = (int)dict_get(kwargs, "initial_max_ticks");
}

void common_log(CommonLog* common_log, Dict* out) {
    dict_set(out, "perf", common_log->perf);
    dict_set(out, "score", common_log->score);
    dict_set(out, "episode_return", common_log->episode_return);
    dict_set(out, "episode_length", common_log->episode_length);
    dict_set(out, "left_goal", common_log->left_goal);
    dict_set(out, "right_goal", common_log->right_goal);
    dict_set(out, "fault_left", common_log->fault_left);
    dict_set(out, "fault_right", common_log->fault_right);
    dict_set(out, "timeout", common_log->timeout);
}

void common_render(Stadium *stadium, Agent *agents, int num_agents, int agent_to_player_index_offset,
    int obs_size, int num_atns, const CommonEpisodeStats *episode_stats, const CommonEpisodeSettings *episode_settings, 
    const CommonLog *common_log, const CurriculumLog *curriculum_log, 
    float log_n, const Curriculum *cr) {
    if (!IsWindowReady()) {
        SetConfigFlags(FLAG_WINDOW_RESIZABLE);
        InitWindow(960 + RCSS_INSPECT_MAX_W, 680, "PufferLib RCSS");
        SetTargetFPS(60);
    }

    static InfoPanel inspect_panel = {0};

    InfoSection sections[INFO_MAX_SECTIONS] = {0};
    int n_sections = 0;
    inspect_fill_agents_section(&sections[n_sections++], agents, num_agents, stadium,
        agent_to_player_index_offset, obs_size, num_atns);
    inspect_fill_episode_stats_section(&sections[n_sections++], stadium, episode_stats,
        num_agents, agent_to_player_index_offset);
    inspect_fill_episode_settings_section(&sections[n_sections++], episode_settings);
    inspect_fill_common_log_section(&sections[n_sections++], common_log, log_n);
    if (curriculum_log != NULL)
        inspect_fill_curriculum_log_section(&sections[n_sections++], curriculum_log);
    
    if (cr != NULL)
        inspect_fill_curriculum_section(&sections[n_sections++], cr);

    inspect_panel.font = rcss_font();
    inspect_panel.font_size = RCSS_INSPECT_FONT;
    inspect_panel.bg = (Color){16, 16, 16, 255};
    inspect_panel.hover = RCSS_DIAG_HOVER;

    int screen_w = GetScreenWidth();
    int screen_h = GetScreenHeight();
    int inspect_w = inspect_width(&inspect_panel, sections, n_sections, screen_w);

    Rectangle field = { 0, 0, (float)(screen_w - inspect_w), (float)screen_h };
    Rectangle inspect = { (float)(screen_w - inspect_w), 0, (float)inspect_w, (float)screen_h };

    BeginDrawing();
    ClearBackground(BLACK);
    draw_rcss(stadium, field);
    info_panel_draw(&inspect_panel, inspect, sections, n_sections);
    DrawLine((int)inspect.x, (int)inspect.y, (int)inspect.x, (int)inspect.y + (int)inspect.height,
             (Color){255, 255, 255, 40});
    EndDrawing();
}

#endif // ENV_UTILS_H