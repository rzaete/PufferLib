#define NUM_STADIUMS 1
#define NUM_AGENTS 3
#define NUM_PLAYERS 6

#include <stdio.h>
#include <string.h>

#include "rl_utils/task.h"
#include "render/rcss_render.c"

#define N_SETUPS 1000
#define N_LEVELS 11

typedef struct {
    float ball_x;
    float ball_y;
    float x[NUM_PLAYERS];
    float y[NUM_PLAYERS];
    float ang[NUM_PLAYERS];
} Sample;

static int task_from_name(const char *name) {
    for (int i = 0; i < NUM_TASKS; i++) {
        if (strcmp(name, task_name(i)) == 0) {
            return i;
        }
    }
    return -1;
}

static void capture(Sample *sample, const Stadiums *stadiums, int stadium_index) {
    sample->ball_x = stadiums->ball_pos_x[stadium_index];
    sample->ball_y = stadiums->ball_pos_y[stadium_index];
    for (int i = 0; i < NUM_PLAYERS; i++) {
        int p = STADIUM_PLAYER_INDEX(stadium_index, i);
        sample->x[i] = stadiums->players.pos_x[p];
        sample->y[i] = stadiums->players.pos_y[p];
        sample->ang[i] = stadiums->players.angle_body_committed[p];
    }
}

static void apply_sample(Stadiums *stadiums, int stadium_index, const Sample *sample) {
    stadiums->ball_pos_x[stadium_index] = sample->ball_x;
    stadiums->ball_pos_y[stadium_index] = sample->ball_y;
    for (int i = 0; i < NUM_PLAYERS; i++) {
        int p = STADIUM_PLAYER_INDEX(stadium_index, i);
        stadiums->players.pos_x[p] = sample->x[i];
        stadiums->players.pos_y[p] = sample->y[i];
        stadiums->players.angle_body[p] = sample->ang[i];
        stadiums->players.angle_body_committed[p] = sample->ang[i];
        stadiums->players.state[p] = 0;
        stadiums->players.stamina[p] = STAMINA_MAX;
    }
}

static int key_axis(int negative, int positive) {
    if (IsKeyPressed(positive) || IsKeyPressedRepeat(positive)) {
        return 1;
    }
    if (IsKeyPressed(negative) || IsKeyPressedRepeat(negative)) {
        return -1;
    }
    return 0;
}

static void object_name(const Stadiums *stadiums, int stadium_index, int object, char *out, int n) {
    if (object == 0) {
        snprintf(out, n, "ball");
        return;
    }
    int i = object - 1;
    int p = STADIUM_PLAYER_INDEX(stadium_index, i);
    const char *side = "right";
    const char *role = "";
    if (stadiums->players.side[p] == LEFT) {
        side = "left";
    }
    if (stadiums->players.goalie[p]) {
        role = " goalie";
    }
    snprintf(out, n, "%s %d%s", side, stadiums->players.unum[p], role);
}

static Color object_color(const Stadiums *stadiums, int stadium_index, int object) {
    if (object == 0) {
        return RCSS_BALL;
    }
    int i = object - 1;
    int p = STADIUM_PLAYER_INDEX(stadium_index, i);
    if (stadiums->players.side[p] == LEFT) {
        if (stadiums->players.goalie[p]) {
            return RCSS_LEFT_GOALIE;
        }
        return RCSS_LEFT;
    }
    if (stadiums->players.goalie[p]) {
        return RCSS_RIGHT_GOALIE;
    }
    return RCSS_RIGHT;
}

static void draw_cloud(const RcssView *view, const Sample *samples, int object,
    Color color) {
    color.a = 160;
    for (int s = 0; s < N_SETUPS; s++) {
        float x = samples[s].ball_x;
        float y = samples[s].ball_y;
        if (object > 0) {
            x = samples[s].x[object - 1];
            y = samples[s].y[object - 1];
        }
        DrawCircleV(rcss_xy(view, x, y), 3.0f, color);
    }
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: field_setups attack|defence|full_match\n");
        return 1;
    }
    int task_id = task_from_name(argv[1]);
    if (task_id < 0) {
        fprintf(stderr, "unknown task %s\n", argv[1]);
        return 1;
    }

    static Sample samples[N_LEVELS * N_SETUPS];
    static Stadiums stadiums;
    memset(&stadiums, 0, sizeof(stadiums));
    stadium_init(&stadiums, 0, 1, NUM_AGENTS, NUM_PLAYERS - NUM_AGENTS, true, true);
    for (int level = 0; level < N_LEVELS; level++) {
        float difficulty = (float)level / (float)(N_LEVELS - 1);
        for (int i = 0; i < N_SETUPS; i++) {
            Task task = {0};
            task.id = task_id;
            task.difficulty = difficulty;
            setup_field_for_task(&stadiums, 0, &task, LEFT, NUM_PLAYERS, NUM_AGENTS, 0);
            capture(&samples[level * N_SETUPS + i], &stadiums, 0);
        }
    }
    apply_sample(&stadiums, 0, &samples[0]);

    InitWindow(1000, 680, "field setups");
    SetTargetFPS(60);
    int index = 0;
    int level = 0;
    int overview = 0;
    int object = 0;
    int nobj = 1 + NUM_PLAYERS;

    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_O)) {
            overview = !overview;
        }
        int next = level + key_axis(KEY_DOWN, KEY_UP);
        if (next < 0) {
            next = 0;
        }
        if (next >= N_LEVELS) {
            next = N_LEVELS - 1;
        }
        if (next != level) {
            level = next;
            apply_sample(&stadiums, 0, &samples[level * N_SETUPS + index]);
        }
        int dir = key_axis(KEY_LEFT, KEY_RIGHT);
        if (dir != 0 && overview) {
            object += dir;
            if (object < 0) {
                object = nobj - 1;
            }
            if (object >= nobj) {
                object = 0;
            }
        }
        if (dir != 0 && !overview) {
            index += dir;
            if (index < 0) {
                index = N_SETUPS - 1;
            }
            if (index >= N_SETUPS) {
                index = 0;
            }
            apply_sample(&stadiums, 0, &samples[level * N_SETUPS + index]);
        }

        float difficulty = (float)level / (float)(N_LEVELS - 1);
        char name[64];
        char label[160];
        if (overview) {
            object_name(&stadiums, 0, object, name, sizeof(name));
            snprintf(label, sizeof(label),
                "%s  %.1f  %s    up/down: difficulty   "
                "left/right: object   o: setups",
                task_name(task_id), difficulty, name);
        } else {
            snprintf(label, sizeof(label),
                "%s  %.1f  %d/%d    up/down: difficulty   "
                "left/right: setup   o: overview",
                task_name(task_id), difficulty, index + 1, N_SETUPS);
        }

        BeginDrawing();
        ClearBackground(BLACK);
        DrawText(label, 8, 6, 20, WHITE);
        Rectangle pane = {0.0f, 28.0f, (float)GetScreenWidth(),
            (float)GetScreenHeight() - 28.0f};
        DrawRectangle((int)pane.x, (int)pane.y, (int)pane.width, (int)pane.height,
            RCSS_FIELD);
        RcssView view = rcss_make_view(pane, 0);
        rcss_draw_field(&view);
        if (overview) {
            draw_cloud(&view, &samples[level * N_SETUPS], object,
                object_color(&stadiums, 0, object));
        } else {
            for (int i = 0; i < NUM_PLAYERS; i++) {
                rcss_draw_player(&view, &stadiums, 0, i);
            }
            rcss_draw_ball(&view, stadiums.ball_pos_x[0], stadiums.ball_pos_y[0]);
        }
        EndDrawing();
    }
    CloseWindow();
    return 0;
}
