#include "obj_store.h"
#include "protocol.h"
#include "respond_store.h"

#include <string.h>
#include <pthread.h>

#define MAX_CANVASES 1024
#define MAX_SPRITES 4096
#define MAX_PLACEMENTS 8192
#define MAX_SHARED_USERS 32

static pthread_mutex_t store_lock = PTHREAD_MUTEX_INITIALIZER;
typedef struct {
    pid_t pid;
    uint64_t seq;
} barrier_waiter;

typedef struct {
    uint64_t id;
    struct canvas *canvas;
    pid_t owner;
    int in_use;
    size_t width;
    size_t height;
    char shared_users[MAX_SHARED_USERS][100]; // Store usernames of shared users
    pid_t shared_pids[MAX_SHARED_USERS];
    int shared_user_count;
    barrier_waiter barrier_waiters[MAX_SHARED_USERS + 1];
    int barrier_count;
} canvas_entry;

typedef struct {
    uint64_t id;
    struct sprite *sprite;
    pid_t owner;
    int in_use;
} sprite_entry;

typedef struct {
    uint64_t id;
    struct sprite_placement *placement;
    pid_t owner;
    int in_use;
} placement_entry;


static canvas_entry canvases[MAX_CANVASES];
static sprite_entry sprites[MAX_SPRITES];
static placement_entry placements[MAX_PLACEMENTS];

static uint64_t next_id = 1;

void object_store_init(void) {
    memset(canvases, 0, sizeof(canvases));
    memset(sprites, 0, sizeof(sprites));
    memset(placements, 0, sizeof(placements));
    next_id = 1;
}

/* canvas */

int store_canvas(struct canvas *canvas, pid_t owner, uint64_t *out_id, size_t width, size_t height) {
    if (canvas == NULL || out_id == NULL) {
        return -1;
    }
    pthread_mutex_lock(&store_lock);

    for (int i = 0; i < MAX_CANVASES; i++) {
        if (!canvases[i].in_use) {
            uint64_t id = next_id++;

            canvases[i].id = id;
            canvases[i].canvas = canvas;
            canvases[i].owner = owner;
            canvases[i].in_use = 1;
            canvases[i].width = width;
            canvases[i].height = height;

            *out_id = id;
            pthread_mutex_unlock(&store_lock);
            return 0;
        }
    }
    pthread_mutex_unlock(&store_lock);
    return -1;
}

int get_canvas_dimensions(uint64_t id,
                          pid_t owner,
                          size_t *width,
                          size_t *height) {
    if (id == 0 || width == NULL || height == NULL) {
        return -1;
    }

    pthread_mutex_lock(&store_lock);
    for (int i = 0; i < MAX_CANVASES; i++) {
        if (canvases[i].in_use &&
            canvases[i].id == id &&
            canvases[i].owner == owner) {
            *width = canvases[i].width;
            *height = canvases[i].height;
            pthread_mutex_unlock(&store_lock);
            return 0;
        }
    }
    pthread_mutex_unlock(&store_lock);
    return -1;
}

struct canvas *get_canvas(uint64_t id, pid_t client_pid) {
    if (id == 0) {
        return NULL;
    }

    pthread_mutex_lock(&store_lock);

    for (int i = 0; i < MAX_CANVASES; i++) {
        if (!canvases[i].in_use || canvases[i].id != id) {
            continue;
        }

        if (canvases[i].owner == client_pid) {
            struct canvas *c = canvases[i].canvas;
            pthread_mutex_unlock(&store_lock);
            return c;
        }

        for (int j = 0; j < canvases[i].shared_user_count; j++) {
            if (canvases[i].shared_pids[j] == client_pid) {
                struct canvas *c = canvases[i].canvas;
                pthread_mutex_unlock(&store_lock);
                return c;
            }
        }
    }

    pthread_mutex_unlock(&store_lock);
    return NULL;
}

int remove_canvas(uint64_t id, pid_t owner) {
    if (id == 0) {
        return -1;
    }

    pthread_mutex_lock(&store_lock);
    for (int i = 0; i < MAX_CANVASES; i++) {
        if (canvases[i].in_use &&
            canvases[i].id == id &&
            canvases[i].owner == owner) {
            memset(&canvases[i], 0, sizeof(canvases[i]));
            pthread_mutex_unlock(&store_lock);
            return 0;
        }
    }
    pthread_mutex_unlock(&store_lock);

    return -1;
}
int attach_shared_canvas_user(uint64_t id,
                              const char *username,
                              pid_t client_pid) {
    pthread_mutex_lock(&store_lock);

    for (int i = 0; i < MAX_CANVASES; i++) {
        if (!canvases[i].in_use || canvases[i].id != id) {
            continue;
        }

        for (int j = 0; j < canvases[i].shared_user_count; j++) {
            if (strcmp(canvases[i].shared_users[j], username) == 0) {
                canvases[i].shared_pids[j] = client_pid;
                pthread_mutex_unlock(&store_lock);
                return 0;
            }
        }
    }

    pthread_mutex_unlock(&store_lock);
    return -1;
}

int release_canvas(uint64_t id, pid_t client_pid) {
    pthread_mutex_lock(&store_lock);

    for (int i = 0; i < MAX_CANVASES; i++) {
        if (canvases[i].in_use && canvases[i].id == id) {

            if (canvases[i].owner == client_pid) {
                canvases[i].owner = -1;
            } else {
                int found = -1;

                for (int j = 0; j < canvases[i].shared_user_count; j++) {
                    if (canvases[i].shared_pids[j] == client_pid) {
                        found = j;
                        break;
                    }
                }

                if (found == -1) {
                    pthread_mutex_unlock(&store_lock);
                    return -1;
                }

                for (int j = found; j < canvases[i].shared_user_count - 1; j++) {
                    strcpy(canvases[i].shared_users[j],
                           canvases[i].shared_users[j + 1]);

                    canvases[i].shared_pids[j] =
                        canvases[i].shared_pids[j + 1];
                }

                canvases[i].shared_user_count--;
            }

            if (canvases[i].owner == -1 &&
                canvases[i].shared_user_count == 0) {
                animate_destroy_canvas(canvases[i].canvas);
                canvases[i].canvas = NULL;
                canvases[i].in_use = 0;
            }

            pthread_mutex_unlock(&store_lock);
            return 0;
        }
    }

    pthread_mutex_unlock(&store_lock);
    return -1;
}

/* sprite */

int store_sprite(struct sprite *sprite, pid_t owner, uint64_t *out_id) {
    if (sprite == NULL || out_id == NULL) {
        return -1;
    }
    pthread_mutex_lock(&store_lock);

    for (int i = 0; i < MAX_SPRITES; i++) {
        if (!sprites[i].in_use) {
            uint64_t id = next_id++;

            sprites[i].id = id;
            sprites[i].sprite = sprite;
            sprites[i].owner = owner;
            sprites[i].in_use = 1;

            *out_id = id;
            pthread_mutex_unlock(&store_lock);
            return 0;
        }
    }

    pthread_mutex_unlock(&store_lock);
    return -1;
}

struct sprite *get_sprite(uint64_t id, pid_t owner) {
    if (id == 0) {
        return NULL;
    }
    pthread_mutex_lock(&store_lock);

    for (int i = 0; i < MAX_SPRITES; i++) {
        if (sprites[i].in_use &&
            sprites[i].id == id &&
            sprites[i].owner == owner) {
            pthread_mutex_unlock(&store_lock);
            return sprites[i].sprite;
        }
    }

    pthread_mutex_unlock(&store_lock);
    return NULL;
}

int remove_sprite(uint64_t id, pid_t owner) {
    if (id == 0) {
        return -1;
    }
    pthread_mutex_lock(&store_lock);

    for (int i = 0; i < MAX_SPRITES; i++) {
        if (sprites[i].in_use &&
            sprites[i].id == id &&
            sprites[i].owner == owner) {
            memset(&sprites[i], 0, sizeof(sprites[i]));
            pthread_mutex_unlock(&store_lock);
            return 0;
        }
    }

    pthread_mutex_unlock(&store_lock);
    return -1;
}

/* placement */

int store_placement(struct sprite_placement *placement,
                    pid_t owner,
                    uint64_t *out_id) {
    if (placement == NULL || out_id == NULL) {
        return -1;
    }

    pthread_mutex_lock(&store_lock);
    for (int i = 0; i < MAX_PLACEMENTS; i++) {
        if (!placements[i].in_use) {
            uint64_t id = next_id++;

            placements[i].id = id;
            placements[i].placement = placement;
            placements[i].owner = owner;
            placements[i].in_use = 1;

            *out_id = id;
            pthread_mutex_unlock(&store_lock);
            return 0;
        }
    }

    pthread_mutex_unlock(&store_lock);
    return -1;
}

struct sprite_placement *get_placement(uint64_t id, pid_t owner) {
    if (id == 0) {
        return NULL;
    }
    pthread_mutex_lock(&store_lock);

    for (int i = 0; i < MAX_PLACEMENTS; i++) {
        if (placements[i].in_use &&
            placements[i].id == id &&
            placements[i].owner == owner) {
            pthread_mutex_unlock(&store_lock);
            return placements[i].placement;
        }
    }

    pthread_mutex_unlock(&store_lock);
    return NULL;
}

int remove_placement(uint64_t id, pid_t owner) {
    if (id == 0) {
        return -1;
    }
    pthread_mutex_lock(&store_lock);

    for (int i = 0; i < MAX_PLACEMENTS; i++) {
        if (placements[i].in_use &&
            placements[i].id == id &&
            placements[i].owner == owner) {
            memset(&placements[i], 0, sizeof(placements[i]));
            pthread_mutex_unlock(&store_lock);
            return 0;
        }
    }

    pthread_mutex_unlock(&store_lock);
    return -1;
}
int is_canvas_user(canvas_entry *entry, pid_t client_pid) {
    if (entry->owner == client_pid) {
        return 1;
    }

    for (int j = 0; j < entry->shared_user_count; j++) {
        if (entry->shared_pids[j] == client_pid) {
            return 1;
        }
    }

    return 0;
}

int share_canvas_with_user(uint64_t id,
                           pid_t caller_pid,
                           const char *username) {
    if (username == NULL) return -1;

    pthread_mutex_lock(&store_lock);

    for (int i = 0; i < MAX_CANVASES; i++) {
        if (!canvases[i].in_use || canvases[i].id != id) continue;

        for (int j = 0; j < canvases[i].shared_user_count; j++) {
            if (strcmp(canvases[i].shared_users[j], username) == 0) {
                pthread_mutex_unlock(&store_lock);
                return 0;
            }
        }

        if (canvases[i].shared_user_count >= MAX_SHARED_USERS) {
            pthread_mutex_unlock(&store_lock);
            return -1;
        }

        int idx = canvases[i].shared_user_count;

        strncpy(canvases[i].shared_users[idx],
                username,
                sizeof(canvases[i].shared_users[idx]) - 1);
        canvases[i].shared_users[idx]
            [sizeof(canvases[i].shared_users[idx]) - 1] = '\0';

        canvases[i].shared_pids[idx] = -1;
        canvases[i].shared_user_count++;

        pthread_mutex_unlock(&store_lock);
        return 0;
    }

    pthread_mutex_unlock(&store_lock);
    return -1;
}

int barrier_arrive(uint64_t id, pid_t pid, uint64_t seq) {
    if (id == 0) {
        return -1;
    }

    for (int i = 0; i < MAX_CANVASES; i++) {
        if (!canvases[i].in_use || canvases[i].id != id) {
            continue;
        }

        for (int j = 0; j < canvases[i].barrier_count; j++) {
            if (canvases[i].barrier_waiters[j].pid == pid) {
                return 0;
            }
        }

        if (canvases[i].barrier_count >= MAX_SHARED_USERS + 1) {
            return -1;
        }

        canvases[i].barrier_waiters[canvases[i].barrier_count].pid = pid;
        canvases[i].barrier_waiters[canvases[i].barrier_count].seq = seq;
        canvases[i].barrier_count++;

        return 0;
    }

    return -1;
}

int barrier_ready(uint64_t id) {
    if (id == 0) {
        return 0;
    }

    for (int i = 0; i < MAX_CANVASES; i++) {
        if (!canvases[i].in_use || canvases[i].id != id) {
            continue;
        }

        return canvases[i].barrier_count >= 2;
    }

    return 0;
}

void barrier_release(uint64_t id) {
    if (id == 0) {
        return;
    }

    for (int i = 0; i < MAX_CANVASES; i++) {
        if (!canvases[i].in_use || canvases[i].id != id) {
            continue;
        }

        for (int j = 0; j < canvases[i].barrier_count; j++) {
            store_response(canvases[i].barrier_waiters[j].pid,
                           canvases[i].barrier_waiters[j].seq,
                           "0\n");
        }

        memset(canvases[i].barrier_waiters,
               0,
               sizeof(canvases[i].barrier_waiters));
        canvases[i].barrier_count = 0;
        return;
    }
}