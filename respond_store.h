#ifndef RESPONSE_STORE_H
#define RESPONSE_STORE_H

#include <stdint.h>
#include <sys/types.h>

#define MAX_RESPONSES 1024
#define RESPONSE_SIZE 256

typedef struct response_entry {
    pid_t pid;
    uint64_t seq;

    char response[RESPONSE_SIZE];

    int ready;
} response_entry;

void response_store_init(void);

int store_response(pid_t pid,
                   uint64_t seq,
                   const char *response);

int fetch_response(pid_t pid,
                   uint64_t seq,
                   char *out,
                   size_t out_size);

void remove_response(pid_t pid, uint64_t seq);

#endif