#ifndef RPC_HANDLERS_H
#define RPC_HANDLERS_H

#include "protocol.h"
#include "common.h"
#include "queue.h"
#include <sys/types.h>
#include <limits.h>
#include <time.h>

void excute_rpc(task *t, char *response, size_t response_size);

void handle_login_main(client_conn *client, const char *buffer);
void handle_create_canvas(task* t, char* respond, size_t respond_size);
void handle_destroy_canvas(task* t, char* respond, size_t respond_size);
void handle_disconnect_main(client_conn *client);

void handle_create_sprite(task* t, char* respond, size_t respond_size);
void handle_create_rectangle(task* t, char* respond, size_t respond_size);
void handle_create_circle(task* t, char* respond, size_t respond_size);
void handle_destroy_sprite(task* t, char* respond, size_t respond_size);

void handle_place_sprite(task* t, char* respond, size_t respond_size);
void handle_destroy_placement(task* t, char* respond, size_t respond_size);

void handle_placement_up(task* t, char* respond, size_t respond_size);
void handle_placement_down(task* t, char* respond, size_t respond_size);
void handle_placement_top(task* t, char* respond, size_t respond_size);
void handle_placement_bottom(task* t, char* respond, size_t respond_size);

void handle_set_animation_params(task* t, char* respond, size_t respond_size);

void handle_generate(task* t, char* respond, size_t respond_size);
void handle_generate_task(task *t);
void handle_share_canvas(task* t, char* respond, size_t respond_size);
void handle_barrier(task* t, char* respond, size_t respond_size);

#endif