#ifndef COMMON_H
#define COMMON_H

#include <limits.h>
#include <sys/types.h>
#include <time.h>
#include <stdint.h>

typedef struct client_conn {
    pid_t pid;
    int fd_c2s;
    int fd_s2c;

    char FIFO_C2S[PATH_MAX];
    char FIFO_S2C[PATH_MAX];

    long long disconnect_time_ms;
    int disconnected;
    int authorized;
    char username[100];

    uint64_t next_seq;
    uint64_t next_response;
} client_conn;

#endif