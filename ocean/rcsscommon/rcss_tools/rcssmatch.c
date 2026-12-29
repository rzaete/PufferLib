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
    Stadiums* stadiums;
    Rcss2dActions* commands;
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
    int offset;
    int count;
    int done_count;
    int wins;
    int losses;
    int draws;
} MatchSlice;

struct MatchPool {
    Match* match;
    PufferNet** left;
    PufferNet** right;
    RcssTape* tape;
    int live;
    int nthreads;
    int stop;
    pthread_barrier_t start_barrier;
    pthread_barrier_t end_barrier;
    pthread_t* threads;
    MatchSlice* slices;
};

static void pack_players(Match* match, int s) {
    size_t obs_base = (size_t)s * NUM_PLAYERS * OBS_SIZE;
    size_t mask_base = (size_t)s * NUM_PLAYERS * (size_t)match->act_n;
    for (int player = 0; player < NUM_PLAYERS; player++) {
        int idx = 0;
        float* obs = match->observations + obs_base + (size_t)player * OBS_SIZE;
        pack_stadium_time_obs(match->stadiums, s, MATCH_END, obs, &idx);
        pack_observations_common(match->stadiums, s, player, obs, &idx);
        compute_action_mask(match->stadiums, s, player,
            match->masks + mask_base + (size_t)player * (size_t)match->act_n);
    }
}

static void kickoff_stadium(Match* match, int s) {
    stadium_reset(match->stadiums, s);
    setup_field_full_match(match->stadiums, s, NUM_PLAYERS);
    pack_players(match, s);
}

static void open_match(Match* match, unsigned int seed_base, int act_n) {
    memset(match, 0, sizeof(*match));
    match->act_n = act_n;
    match->stadiums = calloc(1, sizeof(Stadiums));
    match->commands = calloc(1, sizeof(Rcss2dActions));
    match->observations = calloc((size_t)NUM_STADIUMS * NUM_PLAYERS * OBS_SIZE,
        sizeof(float));
    match->actions = calloc((size_t)NUM_STADIUMS * NUM_PLAYERS * NUM_ATNS,
        sizeof(float));
    match->terminals = calloc((size_t)NUM_STADIUMS * NUM_PLAYERS, sizeof(float));
    match->masks = calloc((size_t)NUM_STADIUMS * NUM_PLAYERS * (size_t)act_n, 1);
    match->finished = calloc((size_t)NUM_STADIUMS, 1);
    assert(match->stadiums && match->commands && match->observations
        && match->actions && match->terminals && match->masks
        && match->finished);
    memset(match->masks, 1,
        (size_t)NUM_STADIUMS * NUM_PLAYERS * (size_t)act_n);
    for (int s = 0; s < NUM_STADIUMS; s++) {
        stadium_init(match->stadiums, s, (u64)(seed_base + (unsigned int)s),
            NUM_LEFT, NUM_RIGHT, true, true);
        kickoff_stadium(match, s);
    }
}

static void close_match(Match* match) {
    free(match->stadiums);
    free(match->commands);
    free(match->observations);
    free(match->actions);
    free(match->terminals);
    free(match->masks);
    free(match->finished);
    memset(match, 0, sizeof(*match));
}

static void apply_side(Match* match, int s, int offset, int count) {
    size_t act_base = (size_t)s * NUM_PLAYERS * NUM_ATNS;
    for (int i = 0; i < count; i++) {
        int player = offset + i;
        apply_actions_for_player(match->stadiums, s, match->commands, player,
            match->actions + act_base + (size_t)player * NUM_ATNS);
    }
}

static void compute_slice(MatchPool* pool, const MatchSlice* slice) {
    Match* match = pool->match;
    PufferNet** left = pool->left;
    PufferNet** right = pool->right;
    int end = slice->offset + slice->count;

    for (int s = slice->offset; s < end; s++) {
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
            apply_side(match, s, 0, NUM_LEFT);
        }
        if (right) {
            apply_side(match, s, NUM_LEFT, NUM_RIGHT);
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
            apply_actions_for_bots(match->stadiums, s, match->commands,
                BOT_CHASE_AND_SHOOT, count, offset, 1.0f);
        }
    }
}

static void step_slice(MatchPool* pool, MatchSlice* slice) {
    Match* match = pool->match;
    stadiums_step(match->stadiums, match->commands, slice->offset, slice->count);

    int end = slice->offset + slice->count;
    for (int s = slice->offset; s < end; s++) {
        if (!pool->live && match->finished[s]) {
            continue;
        }
        float* term_s = match->terminals + (size_t)s * NUM_PLAYERS;
        int done = match->stadiums->time[s] >= MATCH_END;
        for (int player = 0; player < NUM_PLAYERS; player++) {
            term_s[player] = (float)done;
        }
        if (!done) {
            pack_players(match, s);
            continue;
        }

        int diff = match->stadiums->team_left_points[s]
            - match->stadiums->team_right_points[s];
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

static void* pool_worker(void* arg) {
    MatchSlice* slice = arg;
    MatchPool* pool = slice->pool;
    for (;;) {
        pthread_barrier_wait(&pool->start_barrier);
        if (pool->stop) {
            break;
        }
        compute_slice(pool, slice);
        step_slice(pool, slice);
        pthread_barrier_wait(&pool->end_barrier);
    }
    return NULL;
}

static void open_pool(MatchPool* pool, Match* match, PufferNet** left,
    PufferNet** right, RcssTape* tape, int live) {
    memset(pool, 0, sizeof(*pool));
    pool->match = match;
    pool->left = left;
    pool->right = right;
    pool->tape = tape;
    pool->live = live;

    int nthreads = (int)sysconf(_SC_NPROCESSORS_ONLN);
    if (nthreads < 1) {
        nthreads = 1;
    }
    if (nthreads > NUM_STADIUMS) {
        nthreads = NUM_STADIUMS;
    }
    pool->nthreads = nthreads;

    pool->slices = calloc((size_t)nthreads, sizeof(MatchSlice));
    assert(pool->slices);
    int base = NUM_STADIUMS / nthreads;
    int extra = NUM_STADIUMS % nthreads;
    int offset = 0;
    for (int i = 0; i < nthreads; i++) {
        int count = base + (i < extra ? 1 : 0);
        pool->slices[i].pool = pool;
        pool->slices[i].offset = offset;
        pool->slices[i].count = count;
        offset += count;
    }
    assert(offset == NUM_STADIUMS);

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
    if (pool->tape) {
        tape_open(pool->tape, match->stadiums);
    }
    memset(match->commands, 0, sizeof(Rcss2dActions));

    if (pool->nthreads == 1) {
        compute_slice(pool, &pool->slices[0]);
        step_slice(pool, &pool->slices[0]);
    } else {
        pthread_barrier_wait(&pool->start_barrier);
        compute_slice(pool, &pool->slices[0]);
        step_slice(pool, &pool->slices[0]);
        pthread_barrier_wait(&pool->end_barrier);
    }
    if (pool->tape) {
        tape_push(pool->tape, match->commands);
    }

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
    draw_rcss(match->stadiums, 0, field);
    EndDrawing();
}

static void save_tape(const RcssTape* tape) {
    char path[64];
    snprintf(path, sizeof path, "rcssmatch_%ug_%us.bin",
        (unsigned)NUM_STADIUMS, (unsigned)tape->max_n_steps);
    tape_save(path, tape);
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
        open_match(&match, 1, act_n);
        RcssTape tape = {0};
        RcssTape* rec = record ? &tape : NULL;
        open_pool(&pool, &match, left, right, rec, 0);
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
            tape_close(&tape, match.stadiums);
            save_tape(&tape);
            free(tape.initial);
            free(tape.final);
            free(tape.actions);
        }
        close_match(&match);
        close_team_stadiums(left);
        close_team_stadiums(right);
        free(left_spec.weights);
        free(right_spec.weights);
        return 0;
    }

    open_match(&match, 0, act_n);
    open_pool(&pool, &match, left, right, NULL, 1);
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
