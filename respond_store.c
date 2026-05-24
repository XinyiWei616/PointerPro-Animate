#include "respond_store.h"

#include <pthread.h>
#include <string.h>

static response_entry responses[MAX_RESPONSES];

static pthread_mutex_t response_lock =
    PTHREAD_MUTEX_INITIALIZER;

void response_store_init(void) {
    pthread_mutex_lock(&response_lock);

    memset(responses, 0, sizeof(responses));

    pthread_mutex_unlock(&response_lock);
}

int store_response(pid_t pid,
                   uint64_t seq,
                   const char *response) {
    if (response == NULL) {
        return -1;
    }

    pthread_mutex_lock(&response_lock);

    for (int i = 0; i < MAX_RESPONSES; i++) {

        if (responses[i].ready) {
            continue;
        }

        responses[i].pid = pid;
        responses[i].seq = seq;

        strncpy(responses[i].response,
                response,
                RESPONSE_SIZE - 1);

        responses[i].response[RESPONSE_SIZE - 1] = '\0';

        responses[i].ready = 1;

        pthread_mutex_unlock(&response_lock);

        return 0;
    }

    pthread_mutex_unlock(&response_lock);

    return -1;
}

int fetch_response(pid_t pid,
                   uint64_t seq,
                   char *out,
                   size_t out_size) {
    if (out == NULL) {
        return -1;
    }

    pthread_mutex_lock(&response_lock);

    for (int i = 0; i < MAX_RESPONSES; i++) {

        if (!responses[i].ready) {
            continue;
        }

        if (responses[i].pid != pid) {
            continue;
        }

        if (responses[i].seq != seq) {
            continue;
        }

        strncpy(out,
                responses[i].response,
                out_size - 1);

        out[out_size - 1] = '\0';

        pthread_mutex_unlock(&response_lock);

        return 0;
    }

    pthread_mutex_unlock(&response_lock);

    return -1;
}

void remove_response(pid_t pid, uint64_t seq) {

    pthread_mutex_lock(&response_lock);

    for (int i = 0; i < MAX_RESPONSES; i++) {

        if (!responses[i].ready) {
            continue;
        }

        if (responses[i].pid != pid) {
            continue;
        }

        if (responses[i].seq != seq) {
            continue;
        }

        memset(&responses[i], 0, sizeof(response_entry));

        break;
    }

    pthread_mutex_unlock(&response_lock);
}