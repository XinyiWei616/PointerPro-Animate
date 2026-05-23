#ifndef QUEUE_H
#define QUEUE_H

#include <pthread.h>
#include "common.h"

typedef struct task {
    client_conn *client;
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