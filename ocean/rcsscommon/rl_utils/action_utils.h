#ifndef ACTION_UTILS_H
#define ACTION_UTILS_H

#ifndef NUM_ATNS
#define NUM_ATNS 3
#endif

#ifndef ACT_SIZES
#define ACT_SIZES {5, 21, 37}
#endif

#include "basics/rcss_fn.c"
#include "core/gameplay.c"
#include "core/stadium.c"

// Head 0 of ACT_SIZES. Later heads are that action's parameters.
enum {
    ATN_DASH = 0,
    ATN_TURN = 1,
    ATN_KICK = 2,
    ATN_TACKLE = 3,
    ATN_GOALIE_CATCH = 4,
};

RCSS_FN void apply_actions_for_player(StadiumTile *stadium_tile, int stadium_index, Rcss2dActionTile *action_tile, int player_index, const float *player_actions) {
    (void)stadium_tile;
    int p = STADIUM_PLAYER_INDEX(stadium_index, player_index);
    float new_actions[NUM_ATNS] = {0};
    const int act_sizes[] = ACT_SIZES;

    int action_type = (int)player_actions[0];

    int bins1 = act_sizes[1];
    int b1 = (int)player_actions[1];
    if (b1 < 0) b1 = 0;
    if (b1 >= bins1) b1 = bins1 - 1;
    // Dash power [0, 100]; kick power [-100, 100]
    if (action_type == ATN_DASH)
        new_actions[1] = (b1 / (float)(bins1 - 1)) * 100.0f;
    else if (action_type == ATN_KICK)
        new_actions[1] = -100 + (b1 / (float)(bins1 - 1)) * 200.0f;

    int bins2 = act_sizes[2];
    int b2 = (int)player_actions[2];
    if (b2 < 0) b2 = 0;
    if (b2 >= bins2) b2 = bins2 - 1;
    new_actions[2] = -180.0f + (b2 / (float)(bins2 - 1)) * 360.0f;

    // int bins3 = act_sizes[3];
    // int b3 = (int)player_actions[3];
    // if (b3 < 0) b3 = 0;
    // if (b3 >= bins3) b3 = bins3 - 1;
    // new_actions[3] = -180.0f + (b3 / (float)(bins3 - 1)) * 360.0f;

    if (action_type == ATN_DASH) {
        action_tile->body_action_type[p] = RCSS2D_BODY_ACTION_DASH;
        action_tile->body_action_param1[p] = new_actions[1];
        action_tile->body_action_param2[p] = new_actions[2];
    } else if (action_type == ATN_TURN) {
        action_tile->body_action_type[p] = RCSS2D_BODY_ACTION_TURN;
        action_tile->body_action_param2[p] = new_actions[2];
    } else if (action_type == ATN_KICK) {
        action_tile->body_action_type[p] = RCSS2D_BODY_ACTION_KICK;
        action_tile->body_action_param1[p] = new_actions[1];
        action_tile->body_action_param2[p] = new_actions[2];
    } else if (action_type == ATN_TACKLE) {
        action_tile->body_action_type[p] = RCSS2D_BODY_ACTION_TACKLE;
        // player_actions1 > half of the range => foul = true, otherwise foul = false
        action_tile->body_action_param1[p] = player_actions[1] > (act_sizes[1] - 1) / 2.0f;
        action_tile->body_action_param2[p] = new_actions[2];
    } else if (action_type == ATN_GOALIE_CATCH) {
        action_tile->body_action_type[p] = RCSS2D_BODY_ACTION_GOALIE_CATCH;
        action_tile->body_action_param2[p] = new_actions[2];
    }

    // if (new_actions[3] != 0) {
    //     turn_neck(stadium_tile, stadium_index, player_index, new_actions[3]);
    // }
}

RCSS_FN void apply_actions(StadiumTile *stadium_tile, int stadium_index, Rcss2dActionTile *action_tile, float *actions, int num_players) {
    for (int player_index = 0; player_index < num_players; player_index++) {
        const float *player_actions = &actions[player_index * NUM_ATNS];
        apply_actions_for_player(stadium_tile, stadium_index, action_tile, player_index, player_actions);
    }
}

// Concatenated multidiscrete mask. Power and direction bins stay open: they are
// shared by every command, and every bin already lies inside that command's clamp.
// A null mask is left alone so reset can run before the trainer wires it.
RCSS_FN void compute_action_mask(StadiumTile *stadium_tile, int stadium_index, int player_index, unsigned char *mask) {
    if (mask == NULL)
        return;

    const int act_sizes[] = ACT_SIZES;
    int n_types = act_sizes[0];
    // Callers initialize mask buffers to 1 and only head 0 is ever cleared.
    for (int i = 0; i < n_types; i++)
        mask[i] = 1;

    int p = STADIUM_PLAYER_INDEX(stadium_index, player_index);
    bool frozen = stadium_tile->players_command_done[p];

    bool kick_ok = !frozen && !kick_playmode_faults(stadium_tile->playmode[stadium_index]);
    if (n_types > ATN_KICK && !kick_ok)
        mask[ATN_KICK] = 0;

    bool tackle_ok = !frozen && !is_tackle_out_of_range(stadium_tile, stadium_index, player_index);
    if (n_types > ATN_TACKLE && !tackle_ok)
        mask[ATN_TACKLE] = 0;

    bool catch_ok = !frozen && !catch_command_faults(stadium_tile, stadium_index, player_index);
    if (n_types > ATN_GOALIE_CATCH && !catch_ok)
        mask[ATN_GOALIE_CATCH] = 0;
}

#endif // ACTION_UTILS_H
