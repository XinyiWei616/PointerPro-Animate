#ifndef OBJECT_STORE_H
#define OBJECT_STORE_H

#include "animate/animate.h"


#include <stdint.h>
#include <sys/types.h>

void object_store_init(void);

/* canvas */
int store_canvas(struct canvas *canvas, pid_t owner, uint64_t *out_id, size_t width, size_t height);
struct canvas *get_canvas(uint64_t id, pid_t owner);
int remove_canvas(uint64_t id, pid_t owner);
int get_canvas_dimensions(uint64_t id,
                          pid_t owner,
                          size_t *width,
                          size_t *height);
int attach_shared_canvas_user(uint64_t id,
                              const char *username,
                              pid_t client_pid);
int release_canvas(uint64_t id, pid_t client_pid);
/* sprite */
int store_sprite(struct sprite *sprite, pid_t owner, uint64_t *out_id);
struct sprite *get_sprite(uint64_t id, pid_t owner);
int remove_sprite(uint64_t id, pid_t owner);

/* placement */
int store_placement(struct sprite_placement *placement,
                    pid_t owner,
                    uint64_t *out_id);
struct sprite_placement *get_placement(uint64_t id, pid_t owner);
int remove_placement(uint64_t id, pid_t owner);

int share_canvas_with_user(uint64_t id, pid_t owner, const char *username);

int canvas_has_access(uint64_t id, pid_t pid, const char *username);

int barrier_arrive(uint64_t id, pid_t pid, uint64_t seq);
int barrier_ready(uint64_t id);
void barrier_release(uint64_t id);

#endif