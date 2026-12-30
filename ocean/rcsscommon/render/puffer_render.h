#ifndef PUFFER_RENDER_H
#define PUFFER_RENDER_H

typedef float obs_t;

#include "pufferenv.h"
#include "core/stadium.c"
#include "render/rcss_render.c"
#include "rl_utils/rl_types.h"
#include "rl_utils/task.h"
#include "table.h"

#define RCSS_INSPECT_MIN_W 320
#define RCSS_INSPECT_MAX_W 640
#define RCSS_INSPECT_FONT 18
#define INSPECT_AGENT_ROWS 128
#define INSPECT_STAT_ROWS 4

const char* action_types_str[] = {"dash", "turn", "kick", "tackle", "(tackle)"};

static const char *inspect_side(Side s) {
    if (s == LEFT) return "LEFT";
    if (s == RIGHT) return "RIGHT";
    return "NEUTRAL";
}

static Table inspect_table(TableRow *header, TableRow *rows, int nrows, int num_players) {
    Table t = {0};
    t.font = rcss_font();
    t.font_size = RCSS_INSPECT_FONT;
    t.ncols = num_players;
    t.header = header;
    t.rows = rows;
    t.nrows = nrows;
    return t;
}

static Table inspect_hold_col(Table t) {
    static int held;
    int w = table_col_w(&t);
    if (w > held) held = w;
    t.col_w = held;
    return t;
}

static void inspect_fill_agent_header(TableRow *head, const StadiumTile *stadium_tile, int stadium_index, int num_agents,
    int agent_to_player_index_offset) {
    table_row_init(head, "agent", RCSS_SCORE_FG, num_agents);
    for (int a = 0; a < num_agents; a++) {
        int player_index = a + agent_to_player_index_offset;
        int p = STADIUM_PLAYER_INDEX(stadium_index, player_index);
        snprintf(head->cells[a].text, sizeof(head->cells[a].text), "%d", a);
        head->cells[a].color = rcss_side_color(stadium_tile->players_side[p]);
    }
}

static void inspect_fill_agent_floats(TableRow *rows, int *n, int max, const char *name,
    int count, float **ptrs, int num_players) {
    for (int i = 0; i < count; i++) {
        if (*n >= max) return;
        char label[40];
        if (count == 1) snprintf(label, sizeof(label), "%s", name);
        else snprintf(label, sizeof(label), "%s[%d]", name, i);
        table_row_init(&rows[*n], label, RCSS_SCORE_FG, num_players);
        for (int a = 0; a < num_players; a++) {
            if (ptrs[a])
                snprintf(rows[*n].cells[a].text, sizeof(rows[*n].cells[a].text), "%.4f", ptrs[a][i]);
            else
                snprintf(rows[*n].cells[a].text, sizeof(rows[*n].cells[a].text), "(null)");
        }
        *n += 1;
    }
}

static Table inspect_fill_agents(float **obs, float **act, float **rew, float **term, int *policy, 
    unsigned char **action_mask, int num_agents, TableRow *header, TableRow *rows, int max_rows, 
    const StadiumTile *stadium_tile, int stadium_index, int agent_to_player_index_offset, int obs_size, int num_atns) {
    
    inspect_fill_agent_header(header, stadium_tile, stadium_index, num_agents, agent_to_player_index_offset);
    int n = 0;
    if (n < max_rows) {
        table_row_init(&rows[n], "act_str", RCSS_SCORE_FG, num_agents);
        for (int a = 0; a < num_agents; a++) 
            snprintf(rows[n].cells[a].text, sizeof(rows[n].cells[a].text), "%s",
                action_types_str[(int)act[a][0]]);
        n++;
    }
    inspect_fill_agent_floats(rows, &n, max_rows, "act", num_atns, act, num_agents);
    inspect_fill_agent_floats(rows, &n, max_rows, "rewards", 1, rew, num_agents);
    inspect_fill_agent_floats(rows, &n, max_rows, "terminals", 1, term, num_agents);
    inspect_fill_agent_floats(rows, &n, max_rows, "obs", obs_size, obs, num_agents);
    if (n < max_rows) {
        table_row_init(&rows[n], "action_mask", RCSS_SCORE_FG, num_agents);
        for (int a = 0; a < num_agents; a++)
            snprintf(rows[n].cells[a].text, sizeof(rows[n].cells[a].text), "%s",
                action_mask[a] ? "(set)" : "(null)");
        n++;
    }
    if (n < max_rows) {
        table_row_ints(&rows[n], "policy", RCSS_SCORE_FG, policy, num_agents);
        n++;
    }
    return inspect_hold_col(inspect_table(header, rows, n, num_agents));
}

static Table inspect_fill_stats(const StadiumTile *stadium_tile, int stadium_index, const CommonEpisodeStats *episode_stats, int num_agents,
    int agent_to_player_index_offset, TableRow *header, TableRow *rows, int max_rows) {
    inspect_fill_agent_header(header, stadium_tile, stadium_index, num_agents, agent_to_player_index_offset);
    int n = 0;
    if (n < max_rows) {
        table_row_floats(&rows[n], "agents_return", RCSS_SCORE_FG, "%.4f",
                         episode_stats->agents_return, num_agents);
        n++;
    }
    if (n < max_rows) {
        table_row_ints(&rows[n], "agents_tick", RCSS_SCORE_FG,
                       episode_stats->agents_tick, num_agents);
        n++;
    }
    return inspect_hold_col(inspect_table(header, rows, n, num_agents));
}

static int inspect_width(const InfoPanel *panel, const InfoSection *sections, int n, int screen_w) {
    int content_w = info_sections_width(panel, sections, n) + INFO_PAD * 2;
    int cap = RCSS_INSPECT_MAX_W;
    int half = screen_w / 2;
    if (cap > half) cap = half;
    int lo = RCSS_INSPECT_MIN_W;
    if (lo > cap) lo = cap;
    return rcss_clampi(content_w, lo, cap);
}

static void inspect_fill_agents_section(InfoSection *sec, Agent *agents, int num_agents,
    const StadiumTile *stadium_tile, int stadium_index, int agent_to_player_index_offset, int obs_size, int num_atns) {
    static TableRow header;
    static TableRow rows[INSPECT_AGENT_ROWS];
    float *obs[NUM_AGENTS];
    float *act[NUM_AGENTS];
    float *rew[NUM_AGENTS];
    float *term[NUM_AGENTS];
    int policy[NUM_AGENTS];
    unsigned char *action_mask[NUM_AGENTS];
    for (int a = 0; a < num_agents; a++) {
        obs[a] = agents[a].observations;
        act[a] = agents[a].actions;
        rew[a] = agents[a].rewards;
        term[a] = agents[a].terminals;
        policy[a] = agents[a].policy;
        action_mask[a] = agents[a].action_mask;
    }
    Table table = inspect_fill_agents(obs, act, rew, term, policy, action_mask, num_agents,
        &header, rows, INSPECT_AGENT_ROWS,
        stadium_tile, stadium_index, agent_to_player_index_offset, obs_size, num_atns);
    info_section(sec, "agents", RCSS_LEFT);
    info_table(sec, &table);
}

static void inspect_fill_episode_stats_section(InfoSection *sec, const StadiumTile *stadium_tile, int stadium_index,
    const CommonEpisodeStats *episode_stats, int num_agents, int agent_to_player_index_offset) {
    static TableRow header;
    static TableRow rows[INSPECT_STAT_ROWS];
    Table stats = inspect_fill_stats(stadium_tile, stadium_index, episode_stats, num_agents, agent_to_player_index_offset,
        &header, rows, INSPECT_STAT_ROWS);
    info_section(sec, "episode_stats", RCSS_LEFT);
    info_table(sec, &stats);
    info_kv(sec, "tick", "%d", episode_stats->tick);
    info_kv(sec, "episode_fault_left", "%d", episode_stats->episode_fault_left);
    info_kv(sec, "episode_fault_right", "%d", episode_stats->episode_fault_right);
    info_kv(sec, "episode_timeout", "%d", episode_stats->episode_timeout);
}

static void inspect_fill_episode_settings_section(InfoSection *sec,
    const CommonEpisodeSettings *episode_settings) {
    info_section(sec, "episode_settings", RCSS_LEFT);
    info_kv(sec, "primary_side", "%s", inspect_side((Side)episode_settings->primary_side));
    info_kv(sec, "task", "%s", task_name(episode_settings->task_id));
}

static void inspect_fill_common_log_section(InfoSection *sec, const CommonLog *common_log, float log_n) {
    info_section(sec, "common_log", RCSS_LEFT);
    info_kv(sec, "perf", "%.4f", common_log->perf);
    info_kv(sec, "score", "%.4f", common_log->score);
    info_kv(sec, "episode_return", "%.4f", common_log->episode_return);
    info_kv(sec, "episode_length", "%.4f", common_log->episode_length);
    info_kv(sec, "left_goal", "%.4f", common_log->left_goal);
    info_kv(sec, "right_goal", "%.4f", common_log->right_goal);
    info_kv(sec, "fault_left", "%.4f", common_log->fault_left);
    info_kv(sec, "fault_right", "%.4f", common_log->fault_right);
    info_kv(sec, "timeout", "%.4f", common_log->timeout);
    info_kv(sec, "n", "%.4f", log_n);
}

static void inspect_fill_curriculum_log_section(InfoSection *sec,
    const CurriculumLog *curriculum_log, float log_n) {
    float scale = log_n > 0.0f ? 1.0f / log_n : 0.0f;
    info_section(sec, "curriculum_log", RCSS_LEFT);
    float total_steps = 0.0f;
    for (int i = 0; i < NUM_TASKS; i++) {
        total_steps += curriculum_log->steps[i];
    }
    info_kv(sec, "progress", "%.4f", curriculum_log->progress * scale);
    for (int i = 0; i < NUM_TASKS; i++) {
        float step_percent = 0.0f;
        if (total_steps > 0.0f)
            step_percent = 100.0f * curriculum_log->steps[i] / total_steps;
        info_kv(sec, task_name(i), "p %.2f  d %.2f  s %.2f  steps %.0f%%",
            curriculum_log->probability[i] * scale,
            curriculum_log->difficulty[i] * scale,
            curriculum_log->success_rate[i] * scale,
            step_percent);
    }
}

static void inspect_fill_curriculum_section(InfoSection *sec, const Curriculum *cr) {
    info_section(sec, "curriculum", RCSS_LEFT);
    info_kv(sec, "primary", "%s", task_name(cr->primary_task_id));
    info_kv(sec, "progress", "%.4f", cr->progress);
    info_kv(sec, "success_update_rate", "%.4f", cr->success_update_rate);
    info_kv(sec, "target_success_rate", "%.4f", cr->target_success_rate);
    info_kv(sec, "difficulty_rate", "%.4f", cr->difficulty_rate);
    for (int i = 0; i < NUM_TASKS; i++) {
        info_kv(sec, task_name(i), "p %.2f  d %.2f  s %.2f",
            cr->tasks[i].probability, cr->tasks[i].difficulty,
            cr->tasks[i].success_rate);
    }
}

#endif // PUFFER_RENDER_H
