#ifndef CHECKPOINT_UTILS_H
#define CHECKPOINT_UTILS_H

// OBS_SIZE, Weights, and the puffernet functions come from the includer.

#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "ini.h"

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
            continue;
        }

        size_t n = strlen(path);
        if (!S_ISREG(st.st_mode) || n < 4 ||
            strcmp(path + n - 4, ".bin") != 0 ||
            st.st_ctime < *best_time) {
            continue;
        }
        *best_time = st.st_ctime;
        snprintf(out, out_size, "%s", path);
    }
    closedir(dp);
}

typedef struct {
    char path[4096];
    int hidden;
    int layers;
    Weights* weights;
} TeamSpec;

static void read_team(const char* spec, TeamSpec* team, int act_n) {
    if (strcmp(spec, "bot") == 0) {
        printf("bot difficulty=1\n");
        fflush(stdout);
        return;
    }

    int latest = strcmp(spec, "latest") == 0;
    char dir[4096];
    if (latest) {
        snprintf(dir, sizeof(dir), "checkpoints/rcssfull");
    } else {
        snprintf(dir, sizeof(dir), "%s", spec);
    }
    size_t n = strlen(dir);
    while (n > 1 && dir[n - 1] == '/') {
        dir[--n] = 0;
    }

    struct stat st;
    if (!latest && (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode))) {
        snprintf(team->path, sizeof(team->path), "%s", dir);
    } else {
        team->path[0] = 0;
        time_t best_time = 0;
        find_latest(dir, team->path, sizeof(team->path), &best_time);
        assert(team->path[0]);
    }

    // checkpoints/<env>/<run>/<step>.bin -> logs/<env>/<run>.ini
    char buf[4096];
    snprintf(buf, sizeof(buf), "%s", team->path);
    char* file = strrchr(buf, '/');
    assert(file);
    *file = 0;
    char* run = strrchr(buf, '/');
    assert(run);
    *run = 0;
    run += 1;
    char* env_name = strrchr(buf, '/');
    if (env_name) {
        env_name += 1;
    } else {
        env_name = buf;
    }

    char log_path[4096];
    snprintf(log_path, sizeof(log_path), "logs/%s/%s.ini", env_name, run);
    Ini log = {0};
    puf_ini_load_file(&log, log_path);
    team->hidden = (int)puf_ini_get(&log, "policy", "hidden_size");
    team->layers = (int)puf_ini_get(&log, "policy", "num_layers");
    puf_ini_free(&log);

    FILE* fp = fopen(team->path, "rb");
    assert(fp);
    assert(fseek(fp, 0, SEEK_END) == 0);
    long bytes = ftell(fp);
    fclose(fp);
    int nfloats = (int)(bytes / (long)sizeof(float));
    int need = (team->hidden * OBS_SIZE + 7) & ~7;
    need = (need + (act_n + 1) * team->hidden + 7) & ~7;
    for (int layer = 0; layer < team->layers; layer++) {
        need = (need + 3 * team->hidden * team->hidden + 7) & ~7;
    }
    assert(nfloats <= need && need - nfloats <= 7);

    team->weights = load_weights(team->path);
    assert(team->weights);
    printf("%s hidden=%d layers=%d\n",
        team->path, team->hidden, team->layers);
    fflush(stdout);
}

static PufferNet* open_team(TeamSpec* team, int players,
    int act_sizes[], int num_actions) {
    if (!team->weights) {
        return NULL;
    }
    rewind_weights(team->weights);
    return make_puffernet(team->weights, players, OBS_SIZE,
        team->hidden, team->layers, act_sizes, num_actions);
}

#endif
