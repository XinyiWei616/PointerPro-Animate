#ifndef RPC_HANDLERS_H
#define RPC_HANDLERS_H

#include "protocol.h"
#include "common.h"
#include "queue.h"
#include <sys/types.h>
#include <limits.h>
#include <time.h>

void handle_rpc(client_conn *client, const char *buffer);

void handle_login_main(client_conn *client, const char *buffer);
void handle_create_canvas(client_conn *client, const char *buffer);
void handle_destroy_canvas(client_conn *client, const char *buffer);
void handle_disconnect_main(client_conn *client);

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
void handle_generate_task(task *t);
void handle_share_canvas(client_conn *client, const char *buffer);
void handle_barrier(client_conn *client, const char *buffer);

#endif