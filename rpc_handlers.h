#ifndef RPC_HANDLERS_H
#define RPC_HANDLERS_H

#include "protocol.h"
#include <sys/types.h>
#include <limits.h>
#include <time.h>

typedef struct client_conn {
    pid_t pid;
    int fd_c2s;
    int fd_s2c;

    char FIFO_C2S[PATH_MAX];
    char FIFO_S2C[PATH_MAX];

    time_t disconnect_time;
    int disconnected;
    int authorized;
    char username[100];
} client_conn;

void handle_rpc(client_conn *client, const char *buffer);

void handle_login(client_conn *client, const char *buffer);
void handle_create_canvas(client_conn *client, const char *buffer);
void handle_destroy_canvas(client_conn *client, const char *buffer);
void handle_disconnect(client_conn *client);

void handle_create_sprite(client_conn *client, const char *buffer);
void handle_create_rectangle(client_conn *client, const char *buffer);
void handle_create_circle(client_conn *client, const char *buffer);
void handle_destroy_sprite(client_conn *client, const char *buffer);

void handle_place_sprite(client_conn *client, const char *buffer);
void handle_destroy_placement(client_conn *client, const char *buffer);

void handle_placement_up(client_conn *client, const char *buffer);
void handle_placement_down(client_conn *client, const char *buffer);
void handle_placement_top(client_conn *client, const char *buffer);
void handle_placement_bottom(client_conn *client, const char *buffer);

void handle_set_animation_params(client_conn *client, const char *buffer);

void handle_generate(client_conn *client, const char *buffer);
void handle_share_canvas(client_conn *client, const char *buffer);
void handle_barrier(client_conn *client, const char *buffer);

#endif