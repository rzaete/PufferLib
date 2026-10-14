// Random-policy reward probe. ./mybuild.sh writes mytools/coldstart_<env>.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef ENV_HEADER
#error "ENV_HEADER required"
#endif
#include ENV_HEADER

static void w4(FILE* fp, const void* p) { fwrite(p, 4, 1, fp); }

static void sample_actions(Env* env, const int* sizes, int nheads, unsigned int* rng) {
    for (int a = 0; a < env->num_agents; a++) {
        float* atn = env->agents[a].actions;
        unsigned char* mask = env->agents[a].action_mask;
        int base = 0;
        for (int h = 0; h < nheads; h++) {
            int legal = 0;
            for (int j = 0; j < sizes[h]; j++)
                if (!mask || mask[base + j]) legal++;
            atn[h] = 0;
            if (legal > 0) {
                int pick = (int)(rand_r(rng) % (unsigned)legal);
                int seen = 0;
                for (int j = 0; j < sizes[h]; j++) {
                    if (mask && !mask[base + j]) continue;
                    if (seen++ == pick) { atn[h] = (float)j; break; }
                }
            }
            base += sizes[h];
        }
    }
}

int main(int argc, char** argv) {
    const char* out_path = argc > 1 ? argv[1] : "coldstart.bin";
    int episodes = argc > 2 ? atoi(argv[2]) : 400;
    int max_steps = argc > 3 ? atoi(argv[3]) : 8192;
    if (episodes < 1 || max_steps < 1) return 1;

    Ini ini = {0};
    puf_ini_load_env(&ini, PUFFER_ENV_NAME, 0, NULL);
    Dict* env_sec = puf_ini_section(&ini, "env", 0);

    int sizes[] = ACT_SIZES;
    int nheads = (int)(sizeof(sizes) / sizeof(sizes[0]));
    int act_n = 0;
    for (int i = 0; i < nheads; i++) act_n += sizes[i];

    Env env = {0};
    env.rng = 1;
    puf_init(&env, env_sec);
    int n_agents = env.num_agents;
    if (n_agents < 1) return 1;

    obs_t* observations = calloc((size_t)n_agents * OBS_SIZE, sizeof(obs_t));
    float* actions = calloc((size_t)n_agents * NUM_ATNS, sizeof(float));
    float* rewards = calloc((size_t)n_agents, sizeof(float));
    float* terminals = calloc((size_t)n_agents, sizeof(float));
    unsigned char* masks = calloc((size_t)n_agents * (size_t)act_n, 1);
    float* trace = calloc((size_t)max_steps * (size_t)n_agents, sizeof(float));
    if (!observations || !actions || !rewards || !terminals || !masks || !trace) return 1;
    memset(masks, 1, (size_t)n_agents * (size_t)act_n);
    for (int a = 0; a < n_agents; a++) {
        env.agents[a].observations = observations + (size_t)a * OBS_SIZE;
        env.agents[a].actions = actions + (size_t)a * NUM_ATNS;
        env.agents[a].rewards = rewards + a;
        env.agents[a].terminals = terminals + a;
        env.agents[a].action_mask = masks + (size_t)a * act_n;
    }

    float gamma = (float)puf_ini_get(&ini, "train", "gamma");
    float gae_lambda = (float)puf_ini_get(&ini, "train", "gae_lambda");
    int horizon = (int)puf_ini_get(&ini, "train", "horizon");
    float ent_coef = (float)puf_ini_get(&ini, "train", "ent_coef");

    FILE* fp = fopen(out_path, "wb");
    if (!fp) return 1;
    fwrite("CSF1", 1, 4, fp);
    w4(fp, &(uint32_t){(uint32_t)n_agents});
    w4(fp, &(uint32_t){0}); /* continuous flag, kept so the trace layout stays put */
    w4(fp, &(uint32_t){(uint32_t)episodes});
    w4(fp, &(uint32_t){(uint32_t)max_steps});
    w4(fp, &(int32_t){horizon});
    w4(fp, &gamma);
    w4(fp, &gae_lambda);
    w4(fp, &ent_coef);

    unsigned int rng = 1;
    puf_reset(&env);
    for (int ep = 0; ep < episodes; ep++) {
        int length = 0;
        int done = 0;
        while (length < max_steps && !done) {
            sample_actions(&env, sizes, nheads, &rng);
            puf_step(&env);
            for (int a = 0; a < n_agents; a++)
                trace[(size_t)length * n_agents + a] = rewards[a];
            length++;
            for (int a = 0; a < n_agents && !done; a++)
                done = env.agents[a].terminals[0] > 0.5f;
        }
        w4(fp, &(uint32_t){(uint32_t)length});
        w4(fp, &(uint32_t){done ? 0u : 1u});
        fwrite(trace, sizeof(float), (size_t)length * n_agents, fp);
        puf_reset(&env);
    }
    fclose(fp);
    puf_close(&env);
    puf_ini_free(&ini);
    free(observations);
    free(actions);
    free(rewards);
    free(terminals);
    free(masks);
    free(trace);
    return 0;
}
