#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MEDIA_DISPLAY_MAX_TEXT 256
#define MEDIA_DISPLAY_MAX_WIDTH 10

typedef struct
{
    char text[MEDIA_DISPLAY_MAX_TEXT + 1];
    size_t length;
    size_t offset;
    size_t width;
    uint32_t next_send_ms;
    uint32_t next_scroll_ms;
    bool active;
} media_display_t;

/* Invalid payloads leave the current display state unchanged. */
bool media_display_update(media_display_t *display, const uint8_t *payload,
                          size_t length, uint32_t now_ms);
uint32_t media_display_wait_ms(const media_display_t *display, uint32_t now_ms);
bool media_display_frame(media_display_t *display, uint32_t now_ms,
                         char frame[MEDIA_DISPLAY_MAX_WIDTH + 1]);
