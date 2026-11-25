// Two-checkpoint rcssfull match. ./mybuild.sh writes ./rcssmatch.
// ./rcssmatch <left checkpoint|dir|latest|bot> <right checkpoint|dir|latest|bot> [games]

#include <assert.h>
#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "rcssfull.h"

typedef struct Weights Weights;
typedef struct PufferNet PufferNet;

Weights* load_weights(const char* filename);
void rewind_weights(Weights* weights);
PufferNet* make_puffernet(Weights* weights, int num_agents, int input_dim,
    int hidden_dim, int num_layers, int logit_sizes[], int num_actions);
void forward_puffernet(PufferNet* net, float* observations, float* actions,
    const unsigned char* mask, const float* terminals);

static void find_latest(const char* dir, char* out, size_t out_size,
        time_t* best_time) {
    DIR* dp = opendir(dir);
    if (!dp) {
        return;
    }

    struct dirent* ent;
    while ((ent = readdir(dp))) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }

        char path[4096];
        snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);
        struct stat st;
        if (stat(path, &st) != 0) {
            continue;
        }

        if (S_ISDIR(st.st_mode)) {
            find_latest(path, out, out_size, best_time);
        } else if (S_ISREG(st.st_mode)) {
            size_t n = strlen(path);
            if (n >= 4 && strcmp(path + n - 4, ".bin") == 0 &&
                    st.st_ctime >= *best_time) {
                *best_time = st.st_ctime;
                snprintf(out, out_size, "%s", path);
            }
        }
    }
    closedir(dp);
}

static void resolve_checkpoint(const char* spec, char* out, size_t out_size) {
    char dir[4096];
    if (strcmp(spec, "latest") == 0) {
        snprintf(dir, sizeof(dir), "checkpoints/rcssfull");
    } else {
        snprintf(dir, sizeof(dir), "%s", spec);
        size_t n = strlen(dir);
        while (n > 1 && dir[n - 1] == '/') {
            dir[--n] = 0;
        }
        struct stat st;
        if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
            snprintf(out, out_size, "%s", dir);
            return;
        }
    }

    out[0] = 0;
    time_t best_time = 0;
    find_latest(dir, out, out_size, &best_time);
    if (!out[0]) {
        fprintf(stderr, "no .bin checkpoints under %s\n", dir);
        assert(out[0]);
    }
}

// checkpoints/<env>/<run>/<step>.bin -> logs/<env>/<run>.ini
static void checkpoint_log(const char* ckpt, char* out, size_t out_size) {
    char buf[4096];
    snprintf(buf, sizeof(buf), "%s", ckpt);
    char* file = strrchr(buf, '/');
    assert(file);
    *file = 0;
    char* run = strrchr(buf, '/');
    assert(run);
    *run = 0;
    run += 1;
    char* env = strrchr(buf, '/');
    if (env) {
        env += 1;
    } else {
        env = buf;
    }
    snprintf(out, out_size, "logs/%s/%s.ini", env, run);
}

static int weight_count(int input_dim, int hidden, int layers,
        const int act_sizes[], int num_actions) {
    int atn_sum = 0;
    for (int i = 0; i < num_actions; i++) {
        atn_sum += act_sizes[i];
    }
    int n = 0;
    n = (n + hidden * input_dim + 7) & ~7;
    n = (n + (atn_sum + 1) * hidden + 7) & ~7;
    for (int layer = 0; layer < layers; layer++) {
        n = (n + 3 * hidden * hidden + 7) & ~7;
    }
    return n;
}

typedef struct {
    char path[4096];
    int hidden;
    int layers;
    Weights* weights;
} TeamSpec;

static void read_team(const char* spec, TeamSpec* team,
        int act_sizes[], int num_actions) {
    if (strcmp(spec, "bot") == 0) {
        printf("bot difficulty=1\n");
        fflush(stdout);
        return;
    }
    resolve_checkpoint(spec, team->path, sizeof(team->path));

    char log_path[4096];
    checkpoint_log(team->path, log_path, sizeof(log_path));
    Ini log = {0};
    puf_ini_load_file(&log, log_path);
    team->hidden = (int)puf_ini_get(&log, "policy", "hidden_size");
    team->layers = (int)puf_ini_get(&log, "policy", "num_layers");
    puf_ini_free(&log);

    FILE* fp = fopen(team->path, "rb");
    if (!fp) {
        fprintf(stderr, "cannot open %s\n", team->path);
        assert(fp);
    }
    assert(fseek(fp, 0, SEEK_END) == 0);
    long bytes = ftell(fp);
    fclose(fp);
    int nfloats = (int)(bytes / (long)sizeof(float));
    int need = weight_count(OBS_SIZE, team->hidden, team->layers,
        act_sizes, num_actions);
    if (nfloats > need || need - nfloats > 7) {
        fprintf(stderr, "%s is %d floats, hidden %d layers %d needs %d\n",
            team->path, nfloats, team->hidden, team->layers, need);
        assert(nfloats <= need && need - nfloats <= 7);
    }

    team->weights = load_weights(team->path);
    assert(team->weights);
    printf("%s hidden=%d layers=%d\n", team->path, team->hidden, team->layers);
    fflush(stdout);
}

static PufferNet* open_team(TeamSpec* team, int players,
        int act_sizes[], int num_actions) {
    rewind_weights(team->weights);
    return make_puffernet(team->weights, players, OBS_SIZE,
        team->hidden, team->layers, act_sizes, num_actions);
}

static int game_count(const char* s) {
    long n = 0;
    if (!s[0]) {
        return 0;
    }
    for (const char* p = s; *p; p++) {
        if (*p < '0' || *p > '9' || n > 100000000) {
            return 0;
        }
        n = n * 10 + (*p - '0');
    }
    return (int)n;
}

static void step_match(PufferNet* left, PufferNet* right, float* observations,
        float* actions, unsigned char* masks, float* terminals, int act_n,
        Env* env) {
    if (left) {
        forward_puffernet(left, observations, actions, masks, terminals);
    }
    if (right) {
        forward_puffernet(right,
            observations + (size_t)NUM_LEFT * OBS_SIZE,
            actions + (size_t)NUM_LEFT * NUM_ATNS,
            masks + (size_t)NUM_LEFT * act_n,
            terminals + NUM_LEFT);
    }

    increment_ticks(&env->episode_stats, env->num_agents);
    if (left) {
        apply_actions_for_agents(&env->stadium, &env->rcss_actions, env->agents, NUM_LEFT, 0);
    }
    if (right) {
        apply_actions_for_agents(&env->stadium, &env->rcss_actions, env->agents + NUM_LEFT,
            NUM_RIGHT, NUM_LEFT);
    }
    if (!left || !right) {
        int offset = 0;
        int n_agents = 0;
        if (left) {
            n_agents = NUM_LEFT;
        } else if (right) {
            offset = NUM_LEFT;
            n_agents = NUM_RIGHT;
        }
        apply_actions_for_bots(&env->stadium, &env->rcss_actions, BOT_CHASE_AND_SHOOT,
            n_agents, offset, 1.0f);
    }
    stadium_step(&env->stadium, &env->rcss_actions);
}

static void bind_env(Env* env, unsigned int seed, int act_n,
        obs_t** observations, float** actions, float** rewards,
        float** terminals, unsigned char** masks) {
    Dict kwargs = {0};
    dict_set(&kwargs, "side", LEFT);
    dict_set(&kwargs, "full_match_end_time", 500);
    dict_set(&kwargs, "success_update_rate", 0.02);
    memset(env, 0, sizeof(*env));
    env->rng = seed;
    puf_init(env, &kwargs);
    dict_clear(&kwargs);

    int n_agents = env->num_agents;
    *observations = calloc((size_t)n_agents * OBS_SIZE, sizeof(obs_t));
    *actions = calloc((size_t)n_agents * NUM_ATNS, sizeof(float));
    *rewards = calloc((size_t)n_agents, sizeof(float));
    *terminals = calloc((size_t)n_agents, sizeof(float));
    *masks = calloc((size_t)n_agents * (size_t)act_n, 1);
    assert(*observations && *actions && *rewards && *terminals && *masks);
    memset(*masks, 1, (size_t)n_agents * (size_t)act_n);
    for (int i = 0; i < n_agents; i++) {
        env->agents[i].observations = *observations + i * OBS_SIZE;
        env->agents[i].actions = *actions + i * NUM_ATNS;
        env->agents[i].rewards = *rewards + i;
        env->agents[i].terminals = *terminals + i;
        env->agents[i].action_mask = *masks + i * act_n;
    }
}

typedef struct {
    PufferNet* left;
    PufferNet* right;
    int act_n;
    int games;
    unsigned int seed;
    int wins;
    int losses;
    int draws;
} MatchWorker;

static void* play_games(void* arg) {
    MatchWorker* w = arg;
    Env env;
    obs_t* observations;
    float* actions;
    float* rewards;
    float* terminals;
    unsigned char* masks;
    bind_env(&env, w->seed, w->act_n, &observations, &actions, &rewards,
        &terminals, &masks);
    puf_reset(&env);
    while ((int)env.log.n < w->games) {
        step_match(w->left, w->right, observations, actions, masks, terminals,
            w->act_n, &env);
    }
    w->wins = (int)env.log.common_log.win_left;
    w->losses = (int)env.log.common_log.win_right;
    w->draws = (int)env.log.common_log.draw;
    return NULL;
}

static void play_parallel(TeamSpec* left, TeamSpec* right,
        int act_sizes[], int num_actions, int act_n, int games) {
    int nthreads = (int)sysconf(_SC_NPROCESSORS_ONLN);
    if (nthreads < 1) {
        nthreads = 1;
    }
    if (nthreads > games) {
        nthreads = games;
    }

    MatchWorker* workers = calloc((size_t)nthreads, sizeof(MatchWorker));
    pthread_t* threads = calloc((size_t)nthreads, sizeof(pthread_t));
    assert(workers && threads);

    int base = games / nthreads;
    int extra = games % nthreads;
    for (int i = 0; i < nthreads; i++) {
        if (left->weights) {
            workers[i].left = open_team(left, NUM_LEFT, act_sizes, num_actions);
        }
        if (right->weights) {
            workers[i].right = open_team(right, NUM_RIGHT, act_sizes,
                num_actions);
        }
        int n = base;
        if (i < extra) {
            n += 1;
        }
        workers[i].act_n = act_n;
        workers[i].games = n;
        workers[i].seed = (unsigned)(i + 1);
        assert(pthread_create(&threads[i], NULL, play_games,
            &workers[i]) == 0);
    }

    int wins = 0;
    int losses = 0;
    int draws = 0;
    for (int i = 0; i < nthreads; i++) {
        assert(pthread_join(threads[i], NULL) == 0);
        wins += workers[i].wins;
        losses += workers[i].losses;
        draws += workers[i].draws;
    }
    assert(wins + losses + draws == games);
    printf("left  games %d\n", games);
    printf("win   %d  %.1f%%\n", wins, 100.0 * wins / games);
    printf("loss  %d  %.1f%%\n", losses, 100.0 * losses / games);
    printf("draw  %d  %.1f%%\n", draws, 100.0 * draws / games);
    fflush(stdout);
}

int main(int argc, char** argv) {
    int games = 0;
    if (argc == 4) {
        games = game_count(argv[3]);
        if (games < 1) {
            fprintf(stderr, "games must be a positive integer\n");
            return 1;
        }
    } else if (argc != 3) {
        fprintf(stderr,
            "usage: ./rcssmatch <left checkpoint|dir|latest|bot> "
            "<right checkpoint|dir|latest|bot> [games]\n");
        return 1;
    }

    int act_sizes[] = ACT_SIZES;
    int num_actions = (int)(sizeof(act_sizes) / sizeof(act_sizes[0]));
    int act_n = 0;
    for (int i = 0; i < num_actions; i++) {
        act_n += act_sizes[i];
    }

    TeamSpec left_spec = {0};
    TeamSpec right_spec = {0};
    read_team(argv[1], &left_spec, act_sizes, num_actions);
    read_team(argv[2], &right_spec, act_sizes, num_actions);
    if (games > 0) {
        play_parallel(&left_spec, &right_spec, act_sizes, num_actions,
            act_n, games);
        return 0;
    }

    Env env;
    obs_t* observations;
    float* actions;
    float* rewards;
    float* terminals;
    unsigned char* masks;
    bind_env(&env, 0, act_n, &observations, &actions, &rewards, &terminals,
        &masks);
    PufferNet* left = NULL;
    PufferNet* right = NULL;
    if (left_spec.weights) {
        left = open_team(&left_spec, NUM_LEFT, act_sizes, num_actions);
    }
    if (right_spec.weights) {
        right = open_team(&right_spec, NUM_RIGHT, act_sizes, num_actions);
    }
    puf_reset(&env);
    puf_render(&env);

    double sim_dt = 1.0 / PUF_STEPS_PER_SEC;
    double sim_accum = 0.0;
    double sim_prev = -1.0;
    int sim_tick_cap = 5;
    while (IsWindowReady()) {
        double now = GetTime();
        int ticks = 0;
        if (sim_prev >= 0.0) {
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
        } else {
            ticks = 1;
        }
        sim_prev = now;

        for (int t = 0; t < ticks; t++) {
            step_match(left, right, observations, actions, masks, terminals,
                act_n, &env);
        }
        puf_render(&env);
        if (WindowShouldClose()) {
            break;
        }
    }

    puf_close(&env);
    return 0;
}
