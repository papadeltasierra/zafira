#include "media_display.h"

#include <string.h>

#define REFRESH_MS 250
#define SCROLL_MS 500
#define INITIAL_PAUSE_MS 1500
#define CYCLE_PAUSE_MS 3000

static bool read_field(const uint8_t *payload, size_t length, size_t *offset,
                       char *text, size_t *text_length)
{
    if (*offset >= length)
    {
        return false;
    }

    size_t field_length = payload[(*offset)++];
    if (field_length > length - *offset ||
        field_length > MEDIA_DISPLAY_MAX_TEXT - *text_length ||
        memchr(payload + *offset, '\0', field_length) != NULL)
    {
        return false;
    }

    memcpy(text + *text_length, payload + *offset, field_length);
    *text_length += field_length;
    *offset += field_length;
    return true;
}

bool media_display_update(media_display_t *display, const uint8_t *payload,
                          size_t length, uint32_t now_ms)
{
    if (length == 0 || length > MEDIA_DISPLAY_MAX_TEXT)
    {
        return false;
    }
    if (payload[0] == 0xff && length == 1)
    {
        display->active = false;
        return true;
    }

    char text[MEDIA_DISPLAY_MAX_TEXT + 1];
    size_t text_length = 0;
    size_t offset = 1;
    switch (payload[0])
    {
    case 0x00:
    case 0x02:
    case 0x03:
        if (!read_field(payload, length, &offset, text, &text_length))
        {
            return false;
        }
        break;
    case 0x01:
        if (!read_field(payload, length, &offset, text, &text_length))
        {
            return false;
        }
        memcpy(text + text_length, ":", 1);
        text_length += 1;
        if (!read_field(payload, length, &offset, text, &text_length))
        {
            return false;
        }
        break;
    default:
        return false;
    }
    if (offset != length)
    {
        return false;
    }
    text[text_length] = '\0';

    if (!display->active || strcmp(display->text, text) != 0)
    {
        memcpy(display->text, text, text_length + 1);
        display->length = text_length;
        display->offset = 0;
        display->next_send_ms = now_ms;
        display->next_scroll_ms = now_ms + INITIAL_PAUSE_MS;
        display->active = true;
    }
    return true;
}

uint32_t media_display_wait_ms(const media_display_t *display, uint32_t now_ms)
{
    if (!display->active)
    {
        return UINT32_MAX;
    }
    int32_t remaining = (int32_t)(display->next_send_ms - now_ms);
    return remaining > 0 ? (uint32_t)remaining : 0;
}

bool media_display_frame(media_display_t *display, uint32_t now_ms,
                         char frame[MEDIA_DISPLAY_MAX_WIDTH + 1])
{
    if (!display->active || media_display_wait_ms(display, now_ms) != 0)
    {
        return false;
    }
    if (display->length > display->width &&
        (int32_t)(now_ms - display->next_scroll_ms) >= 0)
    {
        if (display->offset == display->length - display->width)
        {
            display->offset = 0;
            display->next_scroll_ms = now_ms + INITIAL_PAUSE_MS;
        }
        else
        {
            ++display->offset;
            display->next_scroll_ms = now_ms +
                                      (display->offset == display->length - display->width ? CYCLE_PAUSE_MS : SCROLL_MS);
        }
    }

    size_t count = display->length - display->offset;
    if (count > display->width)
    {
        count = display->width;
    }
    memset(frame, ' ', display->width);
    memcpy(frame, display->text + display->offset, count);
    frame[display->width] = '\0';
    display->next_send_ms = now_ms + REFRESH_MS;
    return true;
}
