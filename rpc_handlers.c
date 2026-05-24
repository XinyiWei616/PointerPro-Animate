#include "rpc_handlers.h"
#include "protocol.h"
#include "animate/animate.h"
#include "obj_store.h"
#include "queue.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define MAX_CANVASES 1024
#define MAX_SPRITES 4096
#define MAX_PLACEMENTS 8192
#define MAX_SHARED_USERS 32


static uint64_t next_id = 1;

static int check_user(const char *username) {
    FILE *file = fopen("users.txt", "r");
    if (file == NULL) {
        return 0;
    }

    char file_user[100];
    int balance;

    while (fscanf(file, "%99s %d", file_user, &balance) == 2) {
        if (strcmp(file_user, username) == 0) {
            fclose(file);
            if(balance > 0) {
                return balance; 
            } else {
                return -1; 
            }
        }
    }

    fclose(file);
    return 0;
}


    void handle_login_main(client_conn *client, const char *buffer) {
        char username[100];

        if (sscanf(buffer, "Login %99s", username) != 1) {
            send_rpc_failed(client->fd_s2c);
            return;
        }

        int balance = check_user(username);

        if (balance > 0) {
            char response[64];
            snprintf(response, sizeof(response), "%d\n", balance);
            write(client->fd_s2c, response, strlen(response));
        } else if (balance == -1) {
            write(client->fd_s2c, "Reject BALANCE\n", strlen("Reject BALANCE\n"));
            client->disconnected = 1;
            client->disconnect_time = time(NULL) + 1;
        } else {
            write(client->fd_s2c,
                "Reject UNAUTHORISED\n",
                strlen("Reject UNAUTHORISED\n"));
            client->disconnected = 1;
            client->disconnect_time = time(NULL) + 1;
        }
    }

    void handle_create_canvas(task* t, char* respond, size_t respond_size) {
    size_t width;
    size_t height;
    unsigned color;

    if (sscanf(t->request, "create_canvas %zu %zu %u",
               &width, &height, &color) != 3) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }

    struct canvas *canvas =
        animate_create_canvas(height, width, (color_t)color);

    if (canvas == NULL) {
        make_internal_error_response(respond, respond_size);
        return;
    }

    uint64_t id;

    if (store_canvas(canvas, t->client_pid, &id, width, height) == -1) {
        animate_destroy_canvas(canvas);
        make_internal_error_response(respond, respond_size);
        return;
    }

    make_success_value_response(respond, respond_size, id);
}

void handle_destroy_canvas(task* t, char* respond, size_t respond_size) {
    unsigned long long id_raw;

    if (sscanf(t->request, "destroy_canvas %llu", &id_raw) != 1) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }

    struct canvas *canvas = get_canvas((uint64_t)id_raw, t->client_pid);

    if (canvas == NULL) {
        make_value_error_response(respond, respond_size);
        return;
    }

    animate_destroy_canvas(canvas);
    remove_canvas((uint64_t)id_raw, t->client_pid);

    make_success_response(respond, respond_size);
}

void handle_create_sprite(task* t, char* respond, size_t respond_size) {
    char filename[256];

    if (sscanf(t->request, "create_sprite %255s", filename) != 1) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }

    struct sprite *sprite = animate_create_sprite(filename);

    if (sprite == NULL) {
        make_internal_error_response(respond, respond_size);
        return;
    }

    uint64_t id;

    if (store_sprite(sprite, t->client_pid, &id) == -1) {
        animate_destroy_sprite(sprite);
        make_internal_error_response(respond, respond_size);
        return;
    }

    make_success_value_response(respond, respond_size, id);
}

void handle_create_rectangle(task* t, char* respond, size_t respond_size) {
    size_t width;
    size_t height;
    unsigned color;
    int filled;

    if (sscanf(t->request, "create_rectangle %zu %zu %u %d",
               &width, &height, &color, &filled) != 4) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }

    if (filled != 0 && filled != 1) {
        make_value_error_response(respond, respond_size);
        return;
    }

    struct sprite *sprite =
        animate_create_rectangle(width, height, (color_t)color, filled);
    

    uint64_t id;

    if (store_sprite(sprite, t->client_pid, &id) == -1) {
        animate_destroy_sprite(sprite);
        make_internal_error_response(respond, respond_size);
        return;
    }

    make_success_value_response(respond, respond_size, id);
}

void handle_create_circle(task* t, char* respond, size_t respond_size) {
    size_t radius;
    unsigned color;
    int filled;

    if (sscanf(t->request, "create_circle %zu %u %d",
               &radius, &color, &filled) != 3) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }

    if (filled != 0 && filled != 1) {
        make_value_error_response(respond, respond_size);
        return;
    }

    struct sprite *sprite =
        animate_create_circle(radius, (color_t)color, filled);
    if (sprite == NULL) {
        make_internal_error_response(respond, respond_size);
        return;
    }

    uint64_t id;

    if (store_sprite(sprite, t->client_pid, &id) == -1) {
        animate_destroy_sprite(sprite);
        make_internal_error_response(respond, respond_size );
        return;
    }

    make_success_value_response(respond, respond_size, id);
}

void handle_destroy_sprite(task* t, char* respond, size_t respond_size) {
    unsigned long long id_raw;

    if (sscanf(t->request, "destroy_sprite %llu", &id_raw) != 1) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }

    uint64_t id = (uint64_t)id_raw;
    struct sprite *spr = get_sprite((uint64_t)id_raw, t->client_pid);

    if (spr == NULL) {
        make_value_error_response(respond, respond_size);
        return;
    }

    bool result = animate_destroy_sprite(spr);
    if(result == false) {
        remove_sprite(id, t->client_pid);
    }
        make_success_value_response(respond, respond_size, result ? 1 : 0);
}

void handle_place_sprite(task* t, char* respond, size_t respond_size) {
    unsigned long long canvas_id;
    unsigned long long sprite_id;
    long long x;
    long long y;

    if (sscanf(t->request, "place_sprite %llu %llu %lld %lld",
               &canvas_id, &sprite_id, &x, &y) != 4) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }
    struct canvas *canvas = get_canvas((uint64_t)canvas_id, t->client_pid);
    struct sprite *sprite = get_sprite((uint64_t)sprite_id, t->client_pid);

    if (canvas == NULL || sprite == NULL ){
        make_value_error_response(respond, respond_size);
        return;
    }

    struct sprite_placement *placement =
        animate_place_sprite(canvas, sprite, (ssize_t)x, (ssize_t)y);
    if (placement == NULL) {
        make_internal_error_response(respond, respond_size);
        return;
    }
    
    uint64_t id;
    if (store_placement(placement, t->client_pid, &id) == -1) {
        animate_destroy_placement(placement);
        make_internal_error_response(respond, respond_size);
        return;
    }
    make_success_value_response(respond, respond_size, id);
}

void handle_destroy_placement(task* t, char* respond, size_t respond_size) {
    unsigned long long id_raw;

    if (sscanf(t->request, "destroy_placement %llu", &id_raw) != 1) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }
    uint64_t id = (uint64_t)id_raw;
    struct sprite_placement *placement = get_placement(id, t->client_pid);

    if (placement == NULL) {
        make_value_error_response(respond, respond_size);
        return;
    }

    animate_destroy_placement(placement);

    remove_placement(id, t->client_pid);

    make_success_value_response(respond, respond_size, 1);
}

static void handle_placement(task* t,
                             char* respond, size_t respond_size,
                             void (*fn)(struct sprite_placement *)){
    unsigned long long id_raw;
    char cmd[32];

    if (sscanf(t->request, "%31s %llu", cmd, &id_raw) != 2) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }

    struct sprite_placement *placement = get_placement((uint64_t)id_raw, t->client_pid);

    if (placement == NULL ) {
        make_value_error_response(respond, respond_size);
        return;
    }

    fn(placement);
    make_success_response(respond, respond_size);

}

void handle_placement_up(task* t, char* respond, size_t respond_size) {
    handle_placement(t, respond, respond_size, animate_placement_up);
}

void handle_placement_down(task* t, char* respond, size_t respond_size) {
    handle_placement(t, respond, respond_size, animate_placement_down);
}

void handle_placement_top(task* t, char* respond, size_t respond_size) {
    handle_placement(t, respond, respond_size, animate_placement_top);
}

void handle_placement_bottom(task* t, char* respond, size_t respond_size) {
    handle_placement(t, respond, respond_size, animate_placement_bottom);
}

void handle_set_animation_params(task* t, char* respond, size_t respond_size) {
    unsigned long long id_raw;
    long long vx;
    long long vy;
    long long ax;
    long long ay;

    if (sscanf(t->request, "set_animation_params %llu %lld %lld %lld %lld",
               &id_raw, &vx, &vy, &ax, &ay) != 5) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }

    struct sprite_placement *placement = get_placement((uint64_t)id_raw, t->client_pid);

    if (placement == NULL ) {
        make_value_error_response(respond, respond_size);
        return;
    }

    animate_set_animation_params(placement, vx, vy, ax, ay);
    make_success_response(respond, respond_size);
}

void handle_disconnect_main(client_conn *client) {
    
    if (client == NULL) {
         
        return;
    }
    client->disconnected = 1;
    client->disconnect_time = time(NULL) + 1;
    send_success(client->fd_s2c);
}

void handle_generate(task* t, char* respond, size_t respond_size) {
    unsigned long long canvas_id_raw;
    char filename[128];
    size_t start;
    size_t end;
    size_t frame_rate;

    if (sscanf(t->request, "generate %llu %127s %zu %zu %zu",
               &canvas_id_raw,
               filename,
               &start,
               &end,
               &frame_rate) != 5) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }

    if (start > end || frame_rate == 0) {
        make_value_error_response(respond, respond_size);
        return;
    }

    uint64_t canvas_id = (uint64_t)canvas_id_raw;
    struct canvas *canvas = get_canvas(canvas_id, t->client_pid);

    if (canvas == NULL) {
        make_value_error_response(respond, respond_size);
        return;
    }

    size_t frame_size = animate_frame_size_bytes(canvas);
    if (frame_size == 0) {
        make_internal_error_response(respond, respond_size);
        return;
    }

    char dat_path[256];
    char mp4_path[256];
    char log_path[256];

    snprintf(dat_path, sizeof(dat_path), "%s.dat", filename);
    snprintf(mp4_path, sizeof(mp4_path), "%s.mp4", filename);
    snprintf(log_path, sizeof(log_path), "%s.log", filename);

    FILE *dat = fopen(dat_path, "wb");
    if (dat == NULL) {
        make_generate_data_failed_response(respond, respond_size);
        return;
    }

    void *frame_buf = malloc(frame_size);
    if (frame_buf == NULL) {
        fclose(dat);
        make_internal_error_response(respond, respond_size);
        return;
    }

    for (size_t frame = start; frame <= end; frame++) {
        animate_generate_frame(canvas, frame, frame_rate, frame_buf);

        if (fwrite(frame_buf, 1, frame_size, dat) != frame_size) {
            free(frame_buf);
            fclose(dat);
            make_generate_data_failed_response(respond, respond_size);
            return;
        }
    }

    free(frame_buf);

    if (fclose(dat) != 0) {
        make_generate_data_failed_response(respond, respond_size);
        return;
    }

    /*
     * IMPORTANT:
     * ffmpeg needs width and height.
     * So object_store should store canvas width/height
     * when create_canvas is called.
     */
    size_t width;
    size_t height;

    if (get_canvas_dimensions(canvas_id, t->client_pid, &width, &height) == -1) {
        make_internal_error_response(respond, respond_size);
        return;
    }

    char command[1024];

    snprintf(command,
             sizeof(command),
             "ffmpeg -y -f rawvideo -pix_fmt argb "
             "-s %zux%zu -r %zu -i %s %s > %s 2>&1",
             width,
             height,
             frame_rate,
             dat_path,
             mp4_path,
             log_path);

    int status = system(command);

    if (status != 0) {
        make_generate_movie_failed_response(respond, respond_size);
        return;
    }

    make_generate_success_response(respond, respond_size);
}

void handle_generate_task(task *t) {
    client_conn client;
    client.pid = t->client_pid;
    client.fd_s2c = t->fd_s2c;
    strncpy(client.username, t->username, sizeof(client.username) - 1);

    handle_generate(&client, t->request, sizeof(t->request));
}

void handle_share_canvas(task* t, char* respond, size_t respond_size) {
    unsigned long long id_raw;
    char username[100];

    if (sscanf(t->request, "share_canvas %llu %99s", &id_raw, username) != 2) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }

    uint64_t id = (uint64_t)id_raw;

    if (share_canvas_with_user(id, t->client_pid, username) == -1) {
        make_value_error_response(respond, respond_size);
        return;
    }

    make_success_response(respond, respond_size);
}

void handle_barrier(task* t, char* respond, size_t respond_size) {
    unsigned long long id_raw;

    if (sscanf(t->request, "barrier %llu", &id_raw) != 1) {
        make_rpc_failed_response(respond, respond_size);
        return;
    }

    uint64_t id = (uint64_t)id_raw;

    if (barrier_arrive(id, t->client_pid, t->fd_s2c) == -1) {
        make_value_error_response(respond, respond_size);
        return;
    }

    if (barrier_ready(id)) {
        barrier_release(id);
    }
}

void execute_rpc(task *t, char *response, size_t response_size) {
    if (t == NULL || response == NULL || response_size == 0) {
        return;
    }

    rpc_type type = parse_client_request(t->request);

    switch (type) {
        case RPC_CREATE_CANVAS:
            handle_create_canvas(t, response, response_size);
            break;

        case RPC_DESTROY_CANVAS:
            handle_destroy_canvas(t, response, response_size);
            break;

        case RPC_CREATE_SPRITE:
            handle_create_sprite(t, response, response_size);
            break;

        case RPC_CREATE_RECTANGLE:
            handle_create_rectangle(t, response, response_size);
            break;

        case RPC_CREATE_CIRCLE:
            handle_create_circle(t, response, response_size);
            break;

        case RPC_DESTROY_SPRITE:
            handle_destroy_sprite(t, response, response_size);
            break;

        case RPC_PLACE_SPRITE:
            handle_place_sprite(t, response, response_size);
            break;

        case RPC_DESTROY_PLACEMENT:
            handle_destroy_placement(t, response, response_size);
            break;

        case RPC_PLACEMENT_UP:
            handle_placement(t, response, response_size, animate_placement_up);
            break;

        case RPC_PLACEMENT_DOWN:
            handle_placement(t, response, response_size, animate_placement_down);
            break;

        case RPC_PLACEMENT_TOP:
            handle_placement(t, response, response_size, animate_placement_top);
            break;

        case RPC_PLACEMENT_BOTTOM:
            handle_placement(t, response, response_size, animate_placement_bottom);
            break;

        case RPC_SET_ANIMATION_PARAMS:
            handle_set_animation_params(t, response, response_size);
            break;

        case RPC_GENERATE:
            handle_generate(t, response, response_size);
            break;

        case RPC_SHARE_CANVAS:
            handle_share_canvas(t, response, response_size);
            break;

        case RPC_BARRIER:
            handle_barrier(t, response, response_size);
            break;

        default:
            make_rpc_failed_response(response, response_size);
            break;
    }
}






