#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include "queue.h"

int thread_pool_init(int nthreads, queue *queue);
void thread_pool_shutdown(void);

#endif