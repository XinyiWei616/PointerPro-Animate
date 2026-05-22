#include "queue.h"

void queue_init(queue *q) {
    q->front = 0;
    q->rear = -1;
    q->size = 0;
    pthread_mutex_init(&q->mutex, NULL);
    pthread_cond_init(&q->cond, NULL);
}

void enqueue(queue *q, task t) {
    pthread_mutex_lock(&q->mutex);
    if (q->size == 1024) {
        pthread_mutex_unlock(&q->mutex);
        return;
    }
    
    q->tasks[q->rear] = t;
    q->rear = (q->rear + 1) % 1024;
    q->size++;
    pthread_cond_signal(&q->cond);
    pthread_mutex_unlock(&q->mutex);
}

task dequeue(queue *q) {
    pthread_mutex_lock(&q->mutex);
    while (q->size == 0) {
        pthread_cond_wait(&q->cond, &q->mutex);
    }
    task t = q->tasks[q->front];
    q->front = (q->front + 1) % 1024;
    q->size--;
    pthread_mutex_unlock(&q->mutex);
    return t;
}
