#include "protocol.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int write_all(int fd, const char *msg) {
    size_t len = strlen(msg);
    size_t written = 0;

    while (written < len) {
        ssize_t n = write(fd, msg + written, len - written);

        if (n <= 0) {
            return -1;
        }

        written += (size_t)n;
    }

    return 0;
}

rpc_type parse_client_request(const char *buffer) {
    char cmd[32];

    if (sscanf(buffer, "%31s", cmd) != 1) {
        return RPC_UNKNOWN;
    }

    if (strcmp(cmd, "Login") == 0) {
        return RPC_LOGIN;
    }

    if (strcmp(cmd, "create_canvas") == 0) {
        return RPC_CREATE_CANVAS;
    }

    if (strcmp(cmd, "destroy_canvas") == 0) {
        return RPC_DESTROY_CANVAS;
    }

    if (strcmp(cmd, "create_sprite") == 0) {
        return RPC_CREATE_SPRITE;
    }

    if (strcmp(cmd, "create_rectangle") == 0) {
        return RPC_CREATE_RECTANGLE;
    }

    if (strcmp(cmd, "create_circle") == 0) {
        return RPC_CREATE_CIRCLE;
    }

    if (strcmp(cmd, "destroy_sprite") == 0) {
        return RPC_DESTROY_SPRITE;
    }

    if (strcmp(cmd, "place_sprite") == 0) {
        return RPC_PLACE_SPRITE;
    }

    if (strcmp(cmd, "destroy_placement") == 0) {
        return RPC_DESTROY_PLACEMENT;
    }

    if (strcmp(cmd, "placement_up") == 0) {
        return RPC_PLACEMENT_UP;
    }

    if (strcmp(cmd, "placement_down") == 0) {
        return RPC_PLACEMENT_DOWN;
    }

    if (strcmp(cmd, "placement_top") == 0) {
        return RPC_PLACEMENT_TOP;
    }

    if (strcmp(cmd, "placement_bottom") == 0) {
        return RPC_PLACEMENT_BOTTOM;
    }

    if (strcmp(cmd, "set_animation_params") == 0) {
        return RPC_SET_ANIMATION_PARAMS;
    }

    if (strcmp(cmd, "generate") == 0) {
        return RPC_GENERATE;
    }
    
    if (strcmp(cmd, "share_canvas") == 0) {
        return RPC_SHARE_CANVAS;
    }


    if (strcmp(cmd, "Disconnect") == 0) {
        return RPC_DISCONNECT;
    }

    if (strcmp(cmd, "barrier") == 0) {
        return RPC_BARRIER;
    }

    return RPC_UNKNOWN;
}

int parse_server_response(const char *buffer, rpc_response *res) {
    int status;
    unsigned long long value;

    if (res == NULL || buffer == NULL) {
        return -1;
    }

    memset(res, 0, sizeof(*res));
    res->type = RESP_UNKNOWN;

    int balance = 0;
    if (sscanf(buffer, "%d", &balance) == 1 && balance > 0) {
        res->type = RESP_BALANCE;
        return 0;
    }

    if (strncmp(buffer, "Reject BALANCE", strlen("Reject BALANCE")) == 0) {
        res->type = RESP_REJECT_BALANCE;
        return 0;
    }

    if (strncmp(buffer,
                "Reject UNAUTHORISED",
                strlen("Reject UNAUTHORISED")) == 0) {
        res->type = RESP_REJECT_UNAUTHORISED;
        return 0;
    }

    if (strcmp(buffer, "-1\n") == 0 || strcmp(buffer, "-1") == 0) {
        res->type = RESP_RPC_FAILED;
        return 0;
    }

    if (strcmp(buffer, "-2\n") == 0 || strcmp(buffer, "-2") == 0) {
        res->type = RESP_VALUE_ERROR;
        return 0;
    }

    if (strcmp(buffer, "-3\n") == 0 || strcmp(buffer, "-3") == 0) {
        res->type = RESP_INTERNAL_ERROR;
        return 0;
    }

    if (sscanf(buffer, "%d %llu", &status, &value) == 2 && status == 0) {
        res->type = RESP_SUCCESS_VALUE;
        res->value = (uint64_t)value;
        return 0;
    }

    if (sscanf(buffer, "%d", &status) == 1 && status == 0) {
        res->type = RESP_SUCCESS;
        return 0;
    }

    return -1;
}
// make resonpse to worker thread
void make_success(char *out, size_t out_size) {
    snprintf(out, out_size, "0\n");
}

void make_success_value(char *out,
                        size_t out_size,
                        uint64_t value) {
    snprintf(out,
             out_size,
             "0 %llu\n",
             (unsigned long long)value);
}

void make_rpc_failed(char *out, size_t out_size) {
    snprintf(out, out_size, "-1\n");
}

void make_value_error(char *out, size_t out_size) {
    snprintf(out, out_size, "-2\n");
}

void make_internal_error(char *out, size_t out_size) {
    snprintf(out, out_size, "-3\n");
}

void make_generate_data_failed(char *out, size_t out_size) {
    snprintf(out, out_size, "0 -1\n");
}

void make_generate_movie_failed(char *out, size_t out_size) {
    snprintf(out, out_size, "0 0 -1\n");
}

void make_generate_success(char *out, size_t out_size) {
    snprintf(out, out_size, "0 0 0\n");
}
 // server send response helpers to client
int send_success(int fd) {
    char response[64];
    make_success(response, sizeof(response));
    return write_all(fd, response);
}

int send_success_value(int fd, uint64_t value) {
    char response[64];
    make_success_value(response, sizeof(response), value);
    return write_all(fd, response);
}

int send_rpc_failed(int fd) {
    char response[64];
    make_rpc_failed(response, sizeof(response));
    return write_all(fd, response);
}

int send_value_error(int fd) {
    char response[64];
    make_value_error(response, sizeof(response));
    return write_all(fd, response);
}

int send_internal_error(int fd) {
    char response[64];
    make_internal_error(response, sizeof(response));
    return write_all(fd, response);
}

int send_generate_data_failed(int fd) {
    char response[64];
    make_generate_data_failed(response, sizeof(response));
    return write_all(fd, response);
}

int send_generate_movie_failed(int fd) {
    char response[64];
    make_generate_movie_failed(response, sizeof(response));
    return write_all(fd, response);
}

int send_generate_success(int fd) {
    char response[64];
    make_generate_success(response, sizeof(response));
    return write_all(fd, response);
}

