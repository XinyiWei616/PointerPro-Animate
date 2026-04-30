#include "animate.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <sys/types.h>
#include <stdio.h>

typedef uint32_t color_t;    // a pixel
typedef void (*animate_fn)(void *priv, ssize_t *x, ssize_t *y, float t); // Custom animation function 

struct sprite {
    size_t width;
    size_t height;
    size_t radius;     // Only used for circles, ignored for rectangles and bitmaps
    color_t color;      // Only used for circles and rectangles, ignored for bitmaps
    color_t* pixels;    // Only used for bitmaps, ignored for circles and rectangles
    int ref_count;
    //int filled;      // how many placements use this sprite

    // type of sprite (circle, rectangle, bitmap)
    enum { BITMAP = 0, RECTANGLE_filled = 1, RECTANGLE_unfilled, CIRCLE = 2 } type;
    
};

struct sprite_placement {
    struct sprite* sprite;
    struct canvas* canvas;
    ssize_t x;
    ssize_t y;
    ssize_t vx; // velocity in x direction
    ssize_t vy; // velocity in y direction
    ssize_t ax; // acceleration in x direction
    ssize_t ay; // acceleration in y direction

    // Optional extension fields
    animate_fn anim_fn; // Custom animation function
    void* anim_priv;    // Private data for the custom animation function

    // double linked list for O(1) layer operations
    struct sprite_placement* prev;
    struct sprite_placement* next;
};

struct canvas {
    size_t width;
    size_t height;
    color_t background_color;
    
    // double linked list of placements, head = bottom, tail = top
    struct sprite_placement* head;  // bottom layer
    struct sprite_placement* tail;  // top layer
};


/* This is the header structure that we can expect to find at position 0 in a bitmap file. */
struct bitmap_header {
    uint8_t  magic[2];          // Expect {'B', 'M'}
    uint32_t size_bytes;        // Size of the file in bytes
    uint16_t reserved[2];
    uint32_t pixel_offset;      // Starting address of pixel data
// Don't pad this struct for alignment
} __attribute__((packed));  // avoid compiler adding padding for alignment, since the bitmap header is packed in the file

/*
 * This header immediately follows bitmap_header in the file.
 * You may ignore all fields except bV5Width and bV5Height, unless you'd like to validate
 * the image format
 */
struct bitmapv5_header {
                               // Offset     Size Description
    uint32_t bV5Size         ; // 0x00          4 Size of this header (124 bytes)
    uint32_t bV5Width        ; // 0x04          4 Width of the bitmap in pixels
    uint32_t bV5Height       ; // 0x08          4 Height of the bitmap in pixels
    uint16_t bV5Planes       ; // 0x0C          2 Number of planes (must be 1)
    uint16_t bV5BitCount     ; // 0x0E          2 Bits per pixel (e.g., 32)
    uint32_t bV5Compression  ; // 0x10          4 BI_RGB (0), BI_BITFIELDS (3)
    uint32_t bV5SizeImage    ; // 0x14          4 Size of image data (0 if uncompressed)
    uint32_t bV5XPelsPerMeter; // 0x18          4 Horizontal pixels per meter
    uint32_t bV5YPelsPerMeter; // 0x1C          4 Vertical pixels per meter
    uint32_t bV5ClrUsed      ; // 0x20          4 Number of color indices used
    uint32_t bV5ClrImportant ; // 0x24          4 Number of important colors
    uint32_t bV5RedMask      ; // 0x28          4 Color mask for red component
    uint32_t bV5GreenMask    ; // 0x2C          4 Color mask for green component
    uint32_t bV5BlueMask     ; // 0x30          4 Color mask for blue component
    uint32_t bV5AlphaMask    ; // 0x34          4 Color mask for alpha channel
    uint32_t bV5CSType       ; // 0x38          4 Color space type (e.g., LCS_CALIBRATED_RGB)
    uint8_t  bV5Endpoints[36]; // 0x3C-0x5B    36 CIE XYZ color space endpoints
    uint32_t bV5GammaRed     ; // 0x5C          4 Gamma red component
    uint32_t bV5GammaGreen   ; // 0x60          4 Gamma green component
    uint32_t bV5GammaBlue    ; // 0x64          4 Gamma blue component
    uint32_t bV5Intent       ; // 0x68          4 Rendering intent
    uint32_t bV5ProfileData  ; // 0x6C          4 Offset to ICC profile data
    uint32_t bV5ProfileSize  ; // 0x70          4 Size of embedded profile data
    uint32_t bV5Reserved     ; // 0x74          4 Reserved (must be 0)
};


struct canvas* animate_create_canvas(size_t height, size_t width,
                                     color_t background_color){
    struct canvas* c = malloc(sizeof(struct canvas));
    if (c == NULL) {
        return NULL;
    }
    c->width = width;
    c->height = height;
    c->background_color = background_color| 0xFF000000; // Ensure alpha is set to 255
   
    return c;
}

struct sprite* animate_create_sprite(const char* file) {
    if (file == NULL) {
        return NULL;
    }

    // open the file
    FILE* f = fopen(file, "rb");  // Open in binary mode
    if (f == NULL) {
        return NULL;
    }
    // BMP header is 54 bytes, we can read it into a buffer and parse the width and height
    uint8_t header[54];
    if (fread(header, sizeof(uint8_t), 54, f) != 54) {
        fclose(f);
        return NULL;
    }
    
    int32_t width = *(int32_t*)(header + 18);
    int32_t height = *(int32_t*)(header + 22);

    // top-down BMP files have negative height, we need to handle this case
    bool top_down = false;  
    if (height < 0) {
        top_down = true;
        height = -height;
    }
    
    struct sprite* s = malloc(sizeof(struct sprite));
    if (s == NULL) {
        fclose(f);      
        return NULL;
    }
    s->width = width;
    s->height = height;
    //s->filled = 0;
    s->type = BITMAP;
    s->ref_count = 0;
    s->color = 0;
    s->radius = 0;
    s->pixels = malloc(width * height * sizeof(color_t));
    if (s->pixels == NULL) {
        free(s);
        fclose(f);      
        return NULL;
    }

    // read pixel data row by row
    size_t row_size = s->width*sizeof(color_t);
    color_t* row_buffer = malloc(row_size);
    if (row_buffer == NULL) {
        free(s->pixels);
        free(s);
        fclose(f);      
        return NULL;    
    }

    for (size_t i = 0; i < s->height; i++) {
        size_t row_index = top_down ? i : (s->height - 1 - i);
        if (fread(row_buffer, sizeof(color_t), s->width, f) != s->width) {
            free(row_buffer);
            free(s->pixels);
            free(s);
            fclose(f);      
            return NULL;    
        }
        memcpy(s->pixels + row_index * s->width, row_buffer, row_size);
    }
    free(row_buffer);
    fclose(f);
    return s;   
}

struct sprite* animate_create_circle(size_t radius, color_t c, bool filled) {
    struct sprite* s = malloc(sizeof(struct sprite));
    if (s == NULL) {    
        return NULL;
    }
    s->width = radius * 2+1;  // Diameter + 1 for the center pixel
    s->height = radius * 2+1; // Diameter + 1 for the center pixel
    s->radius = radius;
    s->color = c | 0xFF000000; 
    s->pixels = NULL; // Not used for circles
    s->ref_count = 0;
    //s->type = filled ? 1 : 0;
    s->type = CIRCLE;

    s->pixels = malloc(s->width * s->height * sizeof(color_t));
    if (s->pixels == NULL) {
        free(s);
        return NULL;
    }       
    // Fill the pixel data for the circle
    for (size_t y = 0; y < s->height; y++) {
        for (size_t x = 0; x < s->width; x++) {
            ssize_t dx = (ssize_t)x - (ssize_t)radius;
            ssize_t dy = (ssize_t)y - (ssize_t)radius;
            if (dx * dx + dy * dy <= radius * radius) {
                s->pixels[y * s->width + x] = s->color; // Inside the circle
            } else {
                s->pixels[y * s->width + x] = 0; // Transparent outside the circle
            }
        }
    }   
    return s;
}

struct sprite* animate_create_rectangle(size_t width, size_t height,
                                        color_t c, bool filled){
    struct sprite* s = malloc(sizeof(struct sprite));
    if (s == NULL) {
        return NULL;
    }
    s->width = width;
    s->height = height;
    s->color = c | 0xFF000000;
    s->ref_count = 0;
    //s->filled = filled ? 1 : 0;
    s->type = filled ? RECTANGLE_filled:RECTANGLE_unfilled;
    s->pixels = malloc(width * height * sizeof(color_t));
    if (s->pixels == NULL) {
        free(s);
        return NULL;
    }
    // Fill the pixel data for the rectangle
    for (size_t y = 0; y < height; y++) {
        for (size_t x = 0; x < width; x++) {
            if (filled || y == 0 || y == height - 1 || x == 0 || x == width - 1) {
                s->pixels[y * width + x] = s->color; // Inside the rectangle or on the border
            } else {
                s->pixels[y * width + x] = 0; // Transparent inside the unfilled rectangle
            }
        }
    }
    return s;
}

bool animate_destroy_sprite(struct sprite* sprite) {
    if (sprite == NULL) {
        return false;
    }
    if (sprite->ref_count > 0) {
        return false; // Cannot destroy a sprite that is still in use
    }
    if (sprite->type == BITMAP && sprite->pixels != NULL) {
        free(sprite->pixels);
    }
    free(sprite);
    return 1;
}

struct sprite_placement* animate_place_sprite(struct canvas* canvas,
                                              struct sprite* sprite,
                                              ssize_t x, ssize_t y) {
    if (canvas == NULL || sprite == NULL) {
        return NULL;
    }
    struct sprite_placement* placement = malloc(sizeof(struct sprite_placement));
    if (placement == NULL) {    
    return NULL;
    }
    placement->sprite = sprite;
    placement->canvas = canvas;
    placement->x = x;
    placement->y = y;
    placement->vx = 0;
    placement->vy = 0;
    placement->ax = 0;
    placement->ay = 0;
    placement->anim_fn = NULL;
    placement->anim_priv = NULL;
    placement->prev = canvas->tail;
    placement->next = NULL;
    if (canvas->tail != NULL) {
        canvas->tail->next = placement; 
    } else {
        canvas->head = placement; // First placement becomes the head
    }
    canvas->tail = placement; // New placement becomes the tail
    sprite->ref_count++;
    return placement;   
  }

void animate_placement_up(struct sprite_placement* sprite_placement){
    // TODO COMP9017
}

void animate_placement_down(struct sprite_placement* sprite_placement){
    // TODO COMP9017
}

void animate_placement_top(struct sprite_placement* sprite_placement){
    if (sprite_placement == NULL || sprite_placement->canvas == NULL) {
        return;
    }
    struct canvas* canvas = sprite_placement->canvas;
    if (sprite_placement == canvas->tail) {
        return; // Already at the top   
    }

    struct canvas* c = sprite_placement->canvas;
    // Remove from current position
    if (sprite_placement->prev != NULL) {
        sprite_placement->prev->next = sprite_placement->next;
    } else {
        c->head = sprite_placement->next; // Update head if it's the first element
    }
    if (sprite_placement->next != NULL) {
        sprite_placement->next->prev = sprite_placement->prev;
    }
    // Add to the tail
    canvas->tail->next = sprite_placement;
    sprite_placement->prev = canvas->tail;
    sprite_placement->next = NULL;
    canvas->tail = sprite_placement;    
}

void animate_placement_bottom(struct sprite_placement* sprite_placement){
    if (sprite_placement == NULL || sprite_placement->canvas == NULL) {
        return;
    }
    struct canvas* canvas = sprite_placement->canvas;
    if (sprite_placement == canvas->head) {
        return; // Already at the bottom   
    }

    struct canvas* c = sprite_placement->canvas;
    // Remove from current position
    if (sprite_placement->prev != NULL) {
        sprite_placement->prev->next = sprite_placement->next;
    }
    if (sprite_placement->next != NULL) {
        sprite_placement->next->prev = sprite_placement->prev;
    } else {
        c->tail = sprite_placement->prev; // Update tail if it's the last element
    }
    // Add to the head
    sprite_placement->next = canvas->head;
    if (canvas->head != NULL) {
        canvas->head->prev = sprite_placement;
    }
    sprite_placement->prev = NULL;
    canvas->head = sprite_placement;
}

void animate_destroy_placement(struct sprite_placement* sprite_placement){
    if (sprite_placement == NULL) {
        return;
    }
    struct canvas* canvas = sprite_placement->canvas;
    if (canvas != NULL) {
        // Remove from linked list
        if (sprite_placement->prev != NULL) {
            sprite_placement->prev->next = sprite_placement->next;
        } else {
            canvas->head = sprite_placement->next; // Update head if it's the first element
        }
        if (sprite_placement->next != NULL) {
            sprite_placement->next->prev = sprite_placement->prev;
        } else {
            canvas->tail = sprite_placement->prev; // Update tail if it's the last element
        }
    }
    // Decrease reference count of the sprite
    if (sprite_placement->sprite != NULL) {
        sprite_placement->sprite->ref_count--;
    }
    free(sprite_placement);
}

void animate_set_animation_params(struct sprite_placement* sprite_placement,
                                  ssize_t vx, ssize_t vy,
                                  ssize_t ax, ssize_t ay){
    if (sprite_placement == NULL) {
        return; 
    } 
    sprite_placement->vx = vx;
    sprite_placement->vy = vy;
    sprite_placement->ax = ax;
    sprite_placement->ay = ay;  
}

void animate_destroy_canvas(struct canvas* canvas){
    if (canvas == NULL) {
        return;
    }
    // Free all placements except the sprites they point to
    struct sprite_placement* curr = canvas ->head;
    while (curr != NULL) {
        struct sprite_placement* next = curr->next;
        curr->sprite->ref_count--;
        free(curr);
        curr = next;
    }
    free(canvas);

}

size_t animate_frame_size_bytes(struct canvas* canvas){
    if(canvas == NULL) {
        return 0;
    }

    return canvas->height * canvas->width * sizeof(color_t);
}

void animate_generate_frame(const struct canvas *canvas, size_t frame,
                            size_t frame_rate, void *buf) {
    if (!canvas || !buf) return;

    size_t num_pixels = canvas->width * canvas->height;
    color_t *pixel_buf = (color_t *)buf;

    /* fill background */
    for (size_t i = 0; i < num_pixels; i++) {
        pixel_buf[i] = canvas->background_color | 0xFF000000;
    }

    float t = (frame_rate > 0) ? (float)frame / (float)frame_rate : 0.0f;

    struct sprite_placement *curr = canvas->head;
    while (curr) {
        ssize_t px, py;

        if (curr->anim_fn) {
            px = curr->x;
            py = curr->y;
            curr->anim_fn(curr->anim_priv, &px, &py, t);
        } else {
            px = curr->x + (ssize_t)(curr->vx * t + 0.5f * curr->ax * t * t);
            py = curr->y + (ssize_t)(curr->vy * t + 0.5f * curr->ay * t * t);
        }

        struct sprite *s = curr->sprite;

        for (size_t row = 0; row < s->height; row++) {
            for (size_t col = 0; col < s->width; col++) {
                color_t pixel_color = 0;

                switch (s->type) {
                    case BITMAP:
                        pixel_color = s->pixels[row * s->width + col];
                        break;
                    case RECTANGLE_filled:
                        pixel_color = s->color;
                        break;
                    case RECTANGLE_unfilled:
                        if (row == 0 || row == s->height - 1 ||
                            col == 0 || col == s->width  - 1) {
                            pixel_color = s->color;
                        }
                        break;
                    case CIRCLE: {
                        ssize_t dx = (ssize_t)col - (ssize_t)s->radius;
                        ssize_t dy = (ssize_t)row - (ssize_t)s->radius;
                        if (dx*dx + dy*dy <= (ssize_t)(s->radius * s->radius)) {
                            pixel_color = s->color;
                        }
                        break;
                    }
                }

                /* skip transparent pixels */
                if ((pixel_color >> 24) == 0) continue;

                ssize_t canvas_x = px + (ssize_t)col;
                ssize_t canvas_y = py + (ssize_t)row;

                /* bounds check */
                if (canvas_x < 0 || canvas_y < 0 ||
                    (size_t)canvas_x >= canvas->width ||
                    (size_t)canvas_y >= canvas->height) continue;

                pixel_buf[canvas_y * canvas->width + canvas_x] =
                    (pixel_color & 0x00FFFFFF) | 0xFF000000;
            }
        }

        curr = curr->next;
    }
}
                        


// Optional extension
void animate_set_animation_function(struct sprite_placement* sprite_placement,
                                    animate_fn anim_fn, void* priv) {
    if (sprite_placement == NULL) {
        return;     
    }
    sprite_placement->anim_fn = anim_fn;
    sprite_placement->anim_priv = priv;
}

