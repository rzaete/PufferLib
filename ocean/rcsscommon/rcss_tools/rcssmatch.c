// 3v3 match runner. ./mybuild.sh writes ./rcssmatch.
// <left checkpoint|dir|latest|bot> <right checkpoint|dir|latest|bot>
// [live] [record]

#include "tools/match_rules.c"

#include <assert.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef NUM_STADIUMS
#define NUM_STADIUMS 1
#endif

#include "rl_utils/action_utils.h"
#include "rl_utils/field_setup.h"
#include "rl_utils/obs_utils.h"
#include "render/rcss_render.c"
#include "tools/rcss_tape.c"
#include "puffercpu.c"

#define OBS_SIZE (OBS_COMMON_STRIDE + 1)
#define MATCH_END 500
#define MATCH_HZ 60

#include "rl_utils/checkpoint_utils.h"

typedef struct {
    Stadiums stadiums;
    Rcss2dActionTile* action_tiles_buf;
    Stadiums initial;
    Rcss2dActions* tape_actions;
    int tile_count;
    int record;
    int steps_done;
    float* observations;
    float* actions;
    float* terminals;
    unsigned char* masks;
    unsigned char* finished;
    int act_n;
    int done_count;
    int wins;
    int losses;
    int draws;
} Match;

typedef struct MatchPool MatchPool;

typedef struct {
    MatchPool* pool;
    int tile_offset;
    int tile_count;
    int done_count;
    int wins;
    int losses;
    int draws;
} MatchSlice;

struct MatchPool {
    Match* match;
    PufferNet** left;
    PufferNet** right;
    int live;
    int nthreads;
    int stop;
    pthread_barrier_t start_barrier;
    pthread_barrier_t end_barrier;
    pthread_t* threads;
    MatchSlice* slices;
};

static int tile_lanes(int tile_index) {
    int start = tile_index * NUM_STADIUM_PER_TILE;
    if (start >= NUM_STADIUMS) {
        return 0;
    }
    int lanes = NUM_STADIUMS - start;
    return lanes > NUM_STADIUM_PER_TILE ? NUM_STADIUM_PER_TILE : lanes;
}

static void pack_players(Match* match, int s) {
    int t = s / NUM_STADIUM_PER_TILE;
    int lane = s % NUM_STADIUM_PER_TILE;
    StadiumTile* tile = &match->stadiums.stadium_tiles[t];
    size_t obs_base = (size_t)s * NUM_PLAYERS * OBS_SIZE;
    size_t mask_base = (size_t)s * NUM_PLAYERS * (size_t)match->act_n;
    for (int player = 0; player < NUM_PLAYERS; player++) {
        int idx = 0;
        float* obs = match->observations + obs_base + (size_t)player * OBS_SIZE;
        pack_stadium_time_obs(tile, lane, MATCH_END, obs, &idx);
        pack_observations_common(tile, lane, player, obs, &idx);
        compute_action_mask(tile, lane, player,
            match->masks + mask_base + (size_t)player * (size_t)match->act_n);
    }
}

static void kickoff_stadium(Match* match, int s) {
    int t = s / NUM_STADIUM_PER_TILE;
    int lane = s % NUM_STADIUM_PER_TILE;
    StadiumTile* tile = &match->stadiums.stadium_tiles[t];
    reset_stadium_in_tile(tile, lane);
    setup_field_full_match(tile, lane, NUM_PLAYERS);
    pack_players(match, s);
}

static void open_match(Match* match, unsigned int seed_base, int act_n, int record) {
    memset(match, 0, sizeof(*match));
    match->act_n = act_n;
    match->record = record;
    match->tile_count = (NUM_STADIUMS + NUM_STADIUM_PER_TILE - 1) / NUM_STADIUM_PER_TILE;
    size_t stadium_bytes = (size_t)match->tile_count * sizeof(StadiumTile);
    size_t action_steps = record ? (size_t)MATCH_END : 1u;
    size_t action_bytes = action_steps * (size_t)match->tile_count * sizeof(Rcss2dActionTile);

    match->stadiums.tile_count = match->tile_count;
    match->stadiums.stadium_tiles = rcss_aligned_alloc(64, stadium_bytes);
    match->action_tiles_buf = rcss_aligned_alloc(64, action_bytes);
    match->observations = calloc((size_t)NUM_STADIUMS * NUM_PLAYERS * OBS_SIZE,
        sizeof(float));
    match->actions = calloc((size_t)NUM_STADIUMS * NUM_PLAYERS * NUM_ATNS,
        sizeof(float));
    match->terminals = calloc((size_t)NUM_STADIUMS * NUM_PLAYERS, sizeof(float));
    match->masks = calloc((size_t)NUM_STADIUMS * NUM_PLAYERS * (size_t)act_n, 1);
    match->finished = calloc((size_t)NUM_STADIUMS, 1);
    assert(match->stadiums.stadium_tiles && match->action_tiles_buf
        && match->observations && match->actions && match->terminals
        && match->masks && match->finished);
    memset(match->stadiums.stadium_tiles, 0, stadium_bytes);
    memset(match->action_tiles_buf, 0, action_bytes);
    memset(match->masks, 1,
        (size_t)NUM_STADIUMS * NUM_PLAYERS * (size_t)act_n);

    if (record) {
        match->initial.tile_count = match->tile_count;
        match->initial.stadium_tiles = rcss_aligned_alloc(64, stadium_bytes);
        match->tape_actions = calloc((size_t)MATCH_END, sizeof(Rcss2dActions));
        assert(match->initial.stadium_tiles && match->tape_actions);
        for (int step = 0; step < MATCH_END; step++) {
            match->tape_actions[step].tile_count = match->tile_count;
            match->tape_actions[step].action_tiles =
                match->action_tiles_buf + (size_t)step * (size_t)match->tile_count;
        }
    }

    int total_slots = match->tile_count * NUM_STADIUM_PER_TILE;
    u32* seeds = malloc((size_t)total_slots * sizeof(u32));
    assert(seeds);
    for (int i = 0; i < total_slots; i++) {
        seeds[i] = (u32)(seed_base + (unsigned int)i);
    }
    init_stadiums(&match->stadiums, seeds, NUM_LEFT, NUM_RIGHT, true, true);
    reset_stadiums(&match->stadiums);
    free(seeds);
    for (int s = 0; s < NUM_STADIUMS; s++) {
        kickoff_stadium(match, s);
    }
    if (record) {
        memcpy(match->initial.stadium_tiles, match->stadiums.stadium_tiles, stadium_bytes);
    }
}

static void close_match(Match* match) {
    rcss_aligned_free(match->stadiums.stadium_tiles);
    rcss_aligned_free(match->action_tiles_buf);
    rcss_aligned_free(match->initial.stadium_tiles);
    free(match->tape_actions);
    free(match->observations);
    free(match->actions);
    free(match->terminals);
    free(match->masks);
    free(match->finished);
    memset(match, 0, sizeof(*match));
}

static void apply_side(Match* match, StadiumTile* tile, int lane,
    Rcss2dActionTile* action_tile, int s, int offset, int count) {
    size_t act_base = (size_t)s * NUM_PLAYERS * NUM_ATNS;
    for (int i = 0; i < count; i++) {
        int player = offset + i;
        apply_actions_for_player(tile, lane, action_tile, player,
            match->actions + act_base + (size_t)player * NUM_ATNS);
    }
}

static Rcss2dActionTile* current_action_tile(Match* match, int t) {
    if (match->record) {
        assert(match->steps_done < MATCH_END);
        return match->action_tiles_buf
            + (size_t)match->steps_done * (size_t)match->tile_count + (size_t)t;
    }
    return match->action_tiles_buf + (size_t)t;
}

static void process_slice(MatchPool* pool, MatchSlice* slice) {
    Match* match = pool->match;
    PufferNet** left = pool->left;
    PufferNet** right = pool->right;
    int end_tile = slice->tile_offset + slice->tile_count;

    for (int t = slice->tile_offset; t < end_tile; t++) {
        StadiumTile* tile = &match->stadiums.stadium_tiles[t];
        Rcss2dActionTile* action_tile = current_action_tile(match, t);
        memset(action_tile, 0, sizeof(Rcss2dActionTile));
        int lanes = tile_lanes(t);
        int base_s = t * NUM_STADIUM_PER_TILE;

        for (int lane = 0; lane < lanes; lane++) {
            int s = base_s + lane;
            if (!pool->live && match->finished[s]) {
                continue;
            }
            float* obs_s = match->observations + (size_t)s * NUM_PLAYERS * OBS_SIZE;
            float* act_s = match->actions + (size_t)s * NUM_PLAYERS * NUM_ATNS;
            unsigned char* mask_s = match->masks
                + (size_t)s * NUM_PLAYERS * (size_t)match->act_n;
            float* term_s = match->terminals + (size_t)s * NUM_PLAYERS;

            if (left) {
                forward_puffernet(left[s], obs_s, act_s, mask_s, term_s, 1);
            }
            if (right) {
                forward_puffernet(right[s],
                    obs_s + (size_t)NUM_LEFT * OBS_SIZE,
                    act_s + (size_t)NUM_LEFT * NUM_ATNS,
                    mask_s + (size_t)NUM_LEFT * (size_t)match->act_n,
                    term_s + NUM_LEFT, 1);
            }
            if (left) {
                apply_side(match, tile, lane, action_tile, s, 0, NUM_LEFT);
            }
            if (right) {
                apply_side(match, tile, lane, action_tile, s, NUM_LEFT, NUM_RIGHT);
            }
            if (!left || !right) {
                int offset = 0;
                int count = 0;
                if (left) {
                    count = NUM_LEFT;
                }
                if (right && !left) {
                    offset = NUM_LEFT;
                    count = NUM_RIGHT;
                }
                apply_actions_for_bots(tile, lane, action_tile,
                    BOT_CHASE_AND_SHOOT, count, offset, 1.0f);
            }
        }

        step_stadium_tile(tile, action_tile);

        for (int lane = 0; lane < lanes; lane++) {
            int s = base_s + lane;
            if (!pool->live && match->finished[s]) {
                continue;
            }
            float* term_s = match->terminals + (size_t)s * NUM_PLAYERS;
            int done = tile->time[lane] >= MATCH_END;
            for (int player = 0; player < NUM_PLAYERS; player++) {
                term_s[player] = (float)done;
            }
            if (!done) {
                pack_players(match, s);
                continue;
            }

            int diff = tile->team_left_points[lane] - tile->team_right_points[lane];
            if (diff > 0) {
                slice->wins += 1;
            } else if (diff < 0) {
                slice->losses += 1;
            } else {
                slice->draws += 1;
            }
            if (pool->live) {
                kickoff_stadium(match, s);
            } else {
                match->finished[s] = 1;
                slice->done_count += 1;
            }
        }
    }
}

static void* pool_worker(void* arg) {
    MatchSlice* slice = arg;
    MatchPool* pool = slice->pool;
    for (;;) {
        pthread_barrier_wait(&pool->start_barrier);
        if (pool->stop) {
            break;
        }
        process_slice(pool, slice);
        pthread_barrier_wait(&pool->end_barrier);
    }
    return NULL;
}

static void open_pool(MatchPool* pool, Match* match, PufferNet** left,
    PufferNet** right, int live) {
    memset(pool, 0, sizeof(*pool));
    pool->match = match;
    pool->left = left;
    pool->right = right;
    pool->live = live;

    int nthreads = (int)sysconf(_SC_NPROCESSORS_ONLN);
    if (nthreads < 1) {
        nthreads = 1;
    }
    if (nthreads > match->tile_count) {
        nthreads = match->tile_count;
    }
    pool->nthreads = nthreads;

    pool->slices = calloc((size_t)nthreads, sizeof(MatchSlice));
    assert(pool->slices);
    int base = match->tile_count / nthreads;
    int extra = match->tile_count % nthreads;
    int offset = 0;
    for (int i = 0; i < nthreads; i++) {
        int count = base + (i < extra ? 1 : 0);
        pool->slices[i].pool = pool;
        pool->slices[i].tile_offset = offset;
        pool->slices[i].tile_count = count;
        offset += count;
    }
    assert(offset == match->tile_count);

    if (nthreads > 1) {
        assert(pthread_barrier_init(&pool->start_barrier, NULL,
            (unsigned)nthreads) == 0);
        assert(pthread_barrier_init(&pool->end_barrier, NULL,
            (unsigned)nthreads) == 0);
        pool->threads = calloc((size_t)(nthreads - 1), sizeof(pthread_t));
        assert(pool->threads);
        for (int i = 1; i < nthreads; i++) {
            assert(pthread_create(&pool->threads[i - 1], NULL, pool_worker,
                &pool->slices[i]) == 0);
        }
    }
}

static void step_pool(MatchPool* pool) {
    Match* match = pool->match;
    if (pool->nthreads == 1) {
        process_slice(pool, &pool->slices[0]);
    } else {
        pthread_barrier_wait(&pool->start_barrier);
        process_slice(pool, &pool->slices[0]);
        pthread_barrier_wait(&pool->end_barrier);
    }
    match->steps_done += 1;

    int done_count = 0;
    int wins = 0;
    int losses = 0;
    int draws = 0;
    for (int i = 0; i < pool->nthreads; i++) {
        done_count += pool->slices[i].done_count;
        wins += pool->slices[i].wins;
        losses += pool->slices[i].losses;
        draws += pool->slices[i].draws;
    }
    match->done_count = done_count;
    match->wins = wins;
    match->losses = losses;
    match->draws = draws;
}

static void close_pool(MatchPool* pool) {
    if (pool->nthreads > 1) {
        pool->stop = 1;
        pthread_barrier_wait(&pool->start_barrier);
        for (int i = 1; i < pool->nthreads; i++) {
            assert(pthread_join(pool->threads[i - 1], NULL) == 0);
        }
        pthread_barrier_destroy(&pool->start_barrier);
        pthread_barrier_destroy(&pool->end_barrier);
        free(pool->threads);
    }
    free(pool->slices);
    memset(pool, 0, sizeof(*pool));
}

static void render_match(Match* match) {
    if (!IsWindowReady()) {
        SetConfigFlags(FLAG_WINDOW_RESIZABLE);
        InitWindow(960, 680, "rcssmatch");
        SetTargetFPS(MATCH_HZ);
    }
    BeginDrawing();
    ClearBackground(BLACK);
    Rectangle field = {
        0, 0, (float)GetScreenWidth(), (float)GetScreenHeight()
    };
    draw_rcss(&match->stadiums.stadium_tiles[0], 0, field);
    EndDrawing();
}

static void save_tape(const Match* match) {
    RcssTape tape;
    tape_init(&tape, match->initial, match->stadiums, match->tape_actions,
        match->steps_done);
    char path[64];
    snprintf(path, sizeof path, "rcssmatch_%ug_%us.bin",
        (unsigned)(match->tile_count * NUM_STADIUM_PER_TILE),
        (unsigned)match->steps_done);
    tape_save(path, &tape);
    printf("%s\n", path);
    fflush(stdout);
}

static PufferNet** open_team_stadiums(TeamSpec* spec, int players,
    int act_sizes[], int num_actions) {
    if (!spec->weights) {
        return NULL;
    }
    PufferNet** nets = calloc((size_t)NUM_STADIUMS, sizeof(PufferNet*));
    assert(nets);
    for (int s = 0; s < NUM_STADIUMS; s++) {
        nets[s] = open_team(spec, players, act_sizes, num_actions);
        assert(nets[s]);
    }
    return nets;
}

static void close_team_stadiums(PufferNet** nets) {
    if (!nets) {
        return;
    }
    for (int s = 0; s < NUM_STADIUMS; s++) {
        free_puffernet(nets[s]);
    }
    free(nets);
}

static void print_usage(void) {
    fprintf(stderr,
        "usage: ./rcssmatch <left checkpoint|dir|latest|bot> "
        "<right checkpoint|dir|latest|bot> [live] [record]\n");
}

int main(int argc, char** argv) {
    int live = 0;
    int record = 0;
    if (argc < 3 || argc > 5) {
        print_usage();
        return 1;
    }
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "live") == 0) {
            if (live) {
                print_usage();
                return 1;
            }
            live = 1;
        } else if (strcmp(argv[i], "record") == 0) {
            if (record) {
                print_usage();
                return 1;
            }
            record = 1;
        } else {
            print_usage();
            return 1;
        }
    }
    if (live && record) {
        fprintf(stderr, "record is not supported in live mode\n");
        return 1;
    }

    int act_sizes[] = ACT_SIZES;
    int num_actions = sizeof(act_sizes) / sizeof(act_sizes[0]);
    int act_n = 0;
    for (int i = 0; i < num_actions; i++) {
        act_n += act_sizes[i];
    }

    TeamSpec left_spec = {0};
    TeamSpec right_spec = {0};
    read_team(argv[1], &left_spec, act_n);
    read_team(argv[2], &right_spec, act_n);

    PufferNet** left = open_team_stadiums(&left_spec, NUM_LEFT,
        act_sizes, num_actions);
    PufferNet** right = open_team_stadiums(&right_spec, NUM_RIGHT,
        act_sizes, num_actions);

    Match match;
    MatchPool pool;
    if (!live) {
        open_match(&match, 1, act_n, record);
        open_pool(&pool, &match, left, right, 0);
        while (match.done_count < NUM_STADIUMS) {
            step_pool(&pool);
        }
        close_pool(&pool);
        assert(match.wins + match.losses + match.draws == NUM_STADIUMS);
        printf("left  games %d\n", NUM_STADIUMS);
        printf("win   %d  %.1f%%\n", match.wins,
            100.0 * match.wins / NUM_STADIUMS);
        printf("loss  %d  %.1f%%\n", match.losses,
            100.0 * match.losses / NUM_STADIUMS);
        printf("draw  %d  %.1f%%\n", match.draws,
            100.0 * match.draws / NUM_STADIUMS);
        fflush(stdout);
        if (record) {
            save_tape(&match);
        }
        close_match(&match);
        close_team_stadiums(left);
        close_team_stadiums(right);
        free(left_spec.weights);
        free(right_spec.weights);
        return 0;
    }

    open_match(&match, 1, act_n, 0);
    open_pool(&pool, &match, left, right, 1);
    render_match(&match);

    double sim_dt = 1.0 / MATCH_HZ;
    double sim_accum = 0.0;
    double sim_prev = -1.0;
    int sim_tick_cap = 5;
    while (IsWindowReady()) {
        double now = GetTime();
        int ticks = 1;
        if (sim_prev >= 0.0) {
            ticks = 0;
            double dt = now - sim_prev;
            if (dt < 0.0) {
                dt = 0.0;
            }
            if (dt > 0.25) {
                dt = 0.25;
            }
            sim_accum += dt;
            if (sim_accum > sim_dt * sim_tick_cap) {
                sim_accum = sim_dt * sim_tick_cap;
            }
            while (sim_accum >= sim_dt && ticks < sim_tick_cap) {
                sim_accum -= sim_dt;
                ticks++;
            }
        }
        sim_prev = now;

        for (int t = 0; t < ticks; t++) {
            step_pool(&pool);
        }
        render_match(&match);
        if (WindowShouldClose()) {
            break;
        }
    }

    close_pool(&pool);
    if (IsWindowReady()) {
        CloseWindow();
    }
    close_match(&match);
    close_team_stadiums(left);
    close_team_stadiums(right);
    free(left_spec.weights);
    free(right_spec.weights);
    return 0;
}
