#ifndef QUEUE_H
#define QUEUE_H

#include <stdint.h>
#include <pthread.h>
#include "common.h"

typedef struct {
    pid_t client_pid;
    int fd_s2c;
    uint64_t seq;
    char username[100];
    char request[256];
} task;

typedef struct queue {
    task tasks[1024];

    int front;
    int rear;
    int size;

    pthread_mutex_t mutex;
    pthread_cond_t cond;

} queue;

void queue_init(queue *q);

void enqueue(queue *q, task t);

task dequeue(queue *q);

#endif