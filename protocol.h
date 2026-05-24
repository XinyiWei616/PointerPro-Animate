#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include <stddef.h>

/*
 * RPC request types
 * These correspond to animate API calls
 */
typedef enum {

    // authentication
    RPC_LOGIN,

    // canvas
    RPC_CREATE_CANVAS,
    RPC_DESTROY_CANVAS,

    // sprite creation
    RPC_CREATE_SPRITE,
    RPC_CREATE_RECTANGLE,
    RPC_CREATE_CIRCLE,
    RPC_DESTROY_SPRITE,

    // placement
    RPC_PLACE_SPRITE,
    RPC_DESTROY_PLACEMENT,

    // layer manipulation
    RPC_PLACEMENT_UP,
    RPC_PLACEMENT_DOWN,
    RPC_PLACEMENT_TOP,
    RPC_PLACEMENT_BOTTOM,

    // animation
    RPC_SET_ANIMATION_PARAMS,

    // special RPC
    RPC_GENERATE,

    RPC_SHARE_CANVAS,
    RPC_BARRIER,

    // disconnect
    RPC_DISCONNECT,

    // invalid/unknown
    RPC_UNKNOWN

} rpc_type;


/*
 * Server -> Client response types
 */
typedef enum {

    RESP_RPC_FAILED,
    RESP_VALUE_ERROR,
    RESP_INTERNAL_ERROR,

    RESP_SUCCESS,
    RESP_SUCCESS_VALUE,

    RESP_BALANCE,
    RESP_REJECT_BALANCE,
    RESP_REJECT_UNAUTHORISED,

    RESP_UNKNOWN

} response_type;


/*
 * Parsed response object
 */
typedef struct {
    response_type type;
    uint64_t value;
} rpc_response;


/*
 * Parse client -> server request
 */
rpc_type parse_client_request(const char *buffer);


/*
 * Parse server -> client response
 */
int parse_server_response(const char *buffer,
                          rpc_response *res);


/*
 * Response helpers
 */
int send_success(int fd);

int send_success_value(int fd,
                       uint64_t value);

int send_rpc_failed(int fd);

int send_value_error(int fd);

int send_internal_error(int fd);

int send_generate_data_failed(int fd);
int send_generate_movie_failed(int fd);
int send_generate_success(int fd);

void make_success(char *out, size_t out_size);

void make_success_value(char *out,
                        size_t out_size,
                        uint64_t value);

void make_rpc_failed(char *out, size_t out_size);

void make_value_error(char *out, size_t out_size);

void make_internal_error(char *out, size_t out_size);

void make_generate_data_failed(char *out, size_t out_size);

void make_generate_movie_failed(char *out, size_t out_size);

void make_generate_success(char *out, size_t out_size);

#endif