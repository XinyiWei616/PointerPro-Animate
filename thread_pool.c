#include "thread_pool.h"
#include "rpc_handlers.h"
#include "respond_store.h"

#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>

static pthread_t *workers = NULL;
static int worker_count = 0;
static queue *global_queue = NULL;
static int shutting_down = 0;

static void *worker_loop(void *arg) {
    (void)arg;

    while (!shutting_down) {
        task t = dequeue(global_queue);
        
        char response[128];
        response[0] = '\0';
        execute_rpc(&t, response, sizeof(response));

        // test
        printf("ENQUEUE pid=%d seq=%llu req=%s",
            t.client_pid,
            (unsigned long long)t.seq,
            t.request);
        fflush(stdout);


        if(response[0] != '\0') {
            store_response(t.client_pid, t.seq, response);
        }
            
    }

    return NULL;
}

int thread_pool_init(int nthreads, queue *queue) {
    if (nthreads <= 0 || queue == NULL) {
        return -1;
    }

    workers = calloc((size_t)nthreads, sizeof(pthread_t));
    if (workers == NULL) {
        return -1;
    }

    worker_count = nthreads;
    global_queue = queue;
    shutting_down = 0;

    for (int i = 0; i < nthreads; i++) {
        if (pthread_create(&workers[i], NULL, worker_loop, NULL) != 0) {
            return -1;
        }
    }

    return 0;
}

void thread_pool_shutdown(void) {
    shutting_down = 1;

    for (int i = 0; i < worker_count; i++) {
        pthread_join(workers[i], NULL);
    }

    free(workers);
    workers = NULL;
    worker_count = 0;
    global_queue = NULL;
}