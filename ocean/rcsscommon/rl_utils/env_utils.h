#ifndef ENV_UTILS_H
#define ENV_UTILS_H

// #define HALF_TICKS 3000
#ifndef PUF_STEPS_PER_SEC
#define PUF_STEPS_PER_SEC 60
#endif

typedef float obs_t;

#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "pufferenv.h"
#include "raylib.h"
#include "rl_types.h"
#include "render/table.h"
#include "render/puffer_render.h"
#include "action_utils.h"

typedef struct {
    Stadiums stadiums;
    Rcss2dActions actions;
    int num_buffers;
    int envs_per_buf;
    int tiles_per_buf;
} RcssVecStorage;

static inline StadiumTile* rcss_alloc_stadium_tiles(int tile_count) {
    assert(tile_count > 0);
    size_t bytes = (size_t)tile_count * sizeof(StadiumTile);
    StadiumTile *tiles = (StadiumTile *)aligned_alloc(64, bytes);
    assert(tiles != NULL);
    memset(tiles, 0, bytes);
    return tiles;
}

static inline Rcss2dActionTile* rcss_alloc_action_tiles(int tile_count) {
    assert(tile_count > 0);
    size_t bytes = (size_t)tile_count * sizeof(Rcss2dActionTile);
    Rcss2dActionTile *tiles = (Rcss2dActionTile *)aligned_alloc(64, bytes);
    assert(tiles != NULL);
    memset(tiles, 0, bytes);
    return tiles;
}

static inline RcssVecStorage* rcss_alloc_vec_storage(int num_buffers, int envs_per_buf) {
    assert(num_buffers > 0 && envs_per_buf > 0);
    int tiles_per_buf = (envs_per_buf + NUM_STADIUM_PER_TILE - 1) / NUM_STADIUM_PER_TILE;
    int total_tiles = num_buffers * tiles_per_buf;
    RcssVecStorage *storage = (RcssVecStorage *)calloc(1, sizeof(RcssVecStorage));
    assert(storage != NULL);
    storage->stadiums.stadium_tiles = rcss_alloc_stadium_tiles(total_tiles);
    storage->stadiums.tile_count = total_tiles;
    storage->actions.action_tiles = rcss_alloc_action_tiles(total_tiles);
    storage->actions.tile_count = total_tiles;
    storage->num_buffers = num_buffers;
    storage->envs_per_buf = envs_per_buf;
    storage->tiles_per_buf = tiles_per_buf;
    return storage;
}

static inline void rcss_free_vec_storage(RcssVecStorage *storage) {
    if (!storage) {
        return;
    }
    free(storage->stadiums.stadium_tiles);
    free(storage->actions.action_tiles);
    free(storage);
}

void add_common_agents_logs(const StadiumTile *stadium_tile, int stadium_index, const CommonEpisodeStats *episode_stats, 
    const CommonEpisodeSettings *episode_settings, CommonLog *common_log) {
    common_log->episode_return += episode_stats->agents_return[0];
    common_log->episode_length += (float)episode_stats->agents_tick[0];
    common_log->win_left += (float)(stadium_tile->team_left_points[stadium_index] - stadium_tile->team_right_points[stadium_index] > 0);
    common_log->win_right += (float)(stadium_tile->team_left_points[stadium_index] - stadium_tile->team_right_points[stadium_index] < 0);
    common_log->draw += (float)(stadium_tile->team_left_points[stadium_index] - stadium_tile->team_right_points[stadium_index] == 0);
    common_log->left_goal += (float)stadium_tile->team_left_points[stadium_index];
    common_log->right_goal += (float)stadium_tile->team_right_points[stadium_index];
    common_log->fault_left += (float)episode_stats->episode_fault_left;
    common_log->fault_right += (float)episode_stats->episode_fault_right;
    common_log->timeout += (float)episode_stats->episode_timeout;
    common_log->perf += get_episode_perf(stadium_tile, stadium_index, (Side)episode_settings->primary_side);
    common_log->score += get_episode_score(stadium_tile, stadium_index, (Side)episode_settings->primary_side);
}

void increment_ticks(CommonEpisodeStats *episode_stats, int num_agents) {
    for (int agent_index = 0; agent_index < num_agents; agent_index++) {
        episode_stats->agents_tick[agent_index] += 1;
    }

    episode_stats->tick += 1;
}

void apply_actions_for_agents(StadiumTile *stadium_tile, int stadium_index, Rcss2dActionTile *action_tile, Agent *agents, int num_agents, int agent_to_player_index_offset) {
    for (int a = 0; a < num_agents; a++)
        apply_actions_for_player(stadium_tile, stadium_index, action_tile, a + agent_to_player_index_offset, agents[a].actions);
}

void init_episode_settings(Dict* kwargs, CommonEpisodeSettings *episode_settings) {
    episode_settings->primary_side = (Side)dict_get(kwargs, "side");
    episode_settings->task_id = TASK_FULL_MATCH;
}

void submit_common_log(CommonLog* common_log, Dict* out) {
    dict_set(out, "perf", common_log->perf);
    dict_set(out, "score", common_log->score);
    dict_set(out, "episode_return", common_log->episode_return);
    dict_set(out, "episode_length", common_log->episode_length);
    dict_set(out, "left_goal", common_log->left_goal);
    dict_set(out, "right_goal", common_log->right_goal);
    dict_set(out, "fault_left", common_log->fault_left);
    dict_set(out, "fault_right", common_log->fault_right);
    dict_set(out, "win_left", common_log->win_left);
    dict_set(out, "win_right", common_log->win_right);
    dict_set(out, "draw", common_log->draw);
    dict_set(out, "timeout", common_log->timeout);
}

void common_render(StadiumTile *stadium_tile, int stadium_index, Agent *agents, int num_agents, int agent_to_player_index_offset,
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
    inspect_fill_agents_section(&sections[n_sections++], agents, num_agents, stadium_tile, stadium_index,
        agent_to_player_index_offset, obs_size, num_atns);
    inspect_fill_episode_stats_section(&sections[n_sections++], stadium_tile, stadium_index, episode_stats,
        num_agents, agent_to_player_index_offset);
    inspect_fill_episode_settings_section(&sections[n_sections++], episode_settings);
    inspect_fill_common_log_section(&sections[n_sections++], common_log, log_n);
    if (curriculum_log != NULL)
        inspect_fill_curriculum_log_section(&sections[n_sections++], curriculum_log, log_n);
    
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
    draw_rcss(stadium_tile, stadium_index, field);
    info_panel_draw(&inspect_panel, inspect, sections, n_sections);
    DrawLine((int)inspect.x, (int)inspect.y, (int)inspect.x, (int)inspect.y + (int)inspect.height,
             (Color){255, 255, 255, 40});
    EndDrawing();
}

#endif // ENV_UTILS_H
