#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "media_display.h"

static void update_text(media_display_t *display, uint8_t type, const char *text, uint32_t now)
{
    size_t length = strlen(text);
    uint8_t payload[MEDIA_DISPLAY_MAX_TEXT];
    assert(length <= sizeof(payload) - 2);
    payload[0] = type;
    payload[1] = (uint8_t)length;
    memcpy(payload + 2, text, length);
    assert(media_display_update(display, payload, length + 2, now));
}

static void test_static_and_width_boundaries(void)
{
    const char *texts[] = {"", "Short", "12345678", "123456789", "1234567890", "12345678901"};
    for (size_t width = 8; width <= 10; width += 2)
    {
        for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); ++i)
        {
            media_display_t display = {.width = width};
            char frame[MEDIA_DISPLAY_MAX_WIDTH + 1];
            assert(media_display_wait_ms(&display, 0) == UINT32_MAX);
            assert(!media_display_frame(&display, 0, frame));
            update_text(&display, 0x00, texts[i], 0);

            uint32_t previous_send = 0;
            for (uint32_t now = 0; now <= 5000; now += 10)
            {
                if (!media_display_frame(&display, now, frame))
                {
                    continue;
                }
                assert(now - previous_send <= 500);
                assert(now == 0 || now - previous_send == 250);
                previous_send = now;
                assert(strlen(frame) == width);
                if (strlen(texts[i]) <= width)
                {
                    assert(display.offset == 0);
                    assert(strncmp(frame, texts[i], strlen(texts[i])) == 0);
                    for (size_t j = strlen(texts[i]); j < width; ++j)
                    {
                        assert(frame[j] == ' ');
                    }
                }
            }
            assert(previous_send == 5000);
            assert((display.next_scroll_ms != 1500) == (strlen(texts[i]) > width));
        }
    }
}

static void test_scroll_pauses_and_queue_traffic(void)
{
    for (size_t width = 8; width <= 10; width += 2)
    {
        media_display_t display = {.width = width};
        const char *text = width == 8 ? "0123456789" : "0123456789AB";
        char frame[MEDIA_DISPLAY_MAX_WIDTH + 1];
        update_text(&display, 0x00, text, 0);
        unsigned sends = 0;

        // Simulate frequent queue arrivals, including identical media updates.
        for (uint32_t now = 0; now <= 6500; now += 10)
        {
            update_text(&display, 0x00, text, now);
            if (!media_display_frame(&display, now, frame))
            {
                continue;
            }
            ++sends;
            size_t expected_offset = now < 1500 ? 0 :
                now < 2000 ? 1 : now < 5000 ? 2 : now < 6500 ? 0 : 1;
            assert(strncmp(frame, text + expected_offset, width) == 0);
            assert(media_display_wait_ms(&display, now) == 250);
        }
        assert(sends == 27);
    }
}

static void test_replacement_and_idle(void)
{
    media_display_t display = {.width = 10};
    char frame[MEDIA_DISPLAY_MAX_WIDTH + 1];
    const uint8_t idle[] = {0xff};
    update_text(&display, 0x00, "0123456789ABC", 0);
    assert(media_display_frame(&display, 0, frame));
    assert(media_display_frame(&display, 1500, frame));
    assert(strcmp(frame, "123456789A") == 0);
    update_text(&display, 0x02, "Call", 1510);
    assert(media_display_frame(&display, 1510, frame));
    assert(strcmp(frame, "Call      ") == 0);
    assert(media_display_update(&display, idle, sizeof(idle), 1520));
    assert(media_display_wait_ms(&display, 1520) == UINT32_MAX);
    assert(!media_display_frame(&display, 100000, frame));
    update_text(&display, 0x03, "Call", 100010);
    assert(media_display_frame(&display, 100010, frame));
    assert(strcmp(frame, "Call      ") == 0);
}

static void test_payload_fields_and_preservation(void)
{
    media_display_t display = {.width = 10};
    char frame[MEDIA_DISPLAY_MAX_WIDTH + 1];
    const uint8_t streaming[] = {0x01, 3, 'A', 'b', 'c', 4, 'S', 'o', 'n', 'g'};
    assert(media_display_update(&display, streaming, sizeof(streaming), 0));
    assert(media_display_frame(&display, 0, frame));
    assert(strcmp(frame, "Abc: Song ") == 0);

    const uint8_t raw[] = {0x00, 4, 'a', 0xc3, 0xa9, '!'};
    assert(media_display_update(&display, raw, sizeof(raw), 1));
    assert(media_display_frame(&display, 1, frame));
    assert(memcmp(frame, raw + 2, 4) == 0);

    uint8_t longest[MEDIA_DISPLAY_MAX_TEXT];
    longest[0] = 0x01;
    longest[1] = 253;
    memset(longest + 2, 'x', 253);
    longest[255] = 0;
    assert(media_display_update(&display, longest, sizeof(longest), 2));
    assert(display.length == 255);
    assert(strcmp(display.text + 253, ": ") == 0);
}

static void test_invalid_payloads_preserve_state(void)
{
    media_display_t display = {.width = 8};
    char frame[MEDIA_DISPLAY_MAX_WIDTH + 1];
    update_text(&display, 0x00, "Keep", 0);
    assert(media_display_frame(&display, 0, frame));
    const uint8_t invalid[][8] = {
        {0x00}, {0x00, 2, 'x'}, {0x00, 1, 'x', 'y'},
        {0x01, 1, 'x'}, {0x01, 1, 'x', 2, 'y'},
        {0x04}, {0xff, 0}, {0x02, 2, 'x', 0},
    };
    const size_t lengths[] = {1, 3, 4, 3, 5, 1, 2, 4};
    assert(!media_display_update(&display, invalid[0], 0, 100));
    uint8_t oversized[MEDIA_DISPLAY_MAX_TEXT + 1] = {0};
    assert(!media_display_update(&display, oversized, sizeof(oversized), 100));
    for (size_t i = 0; i < sizeof(lengths) / sizeof(lengths[0]); ++i)
    {
        assert(!media_display_update(&display, invalid[i], lengths[i], 100));
        assert(display.active);
        assert(strcmp(display.text, "Keep") == 0);
        assert(media_display_wait_ms(&display, 100) == 150);
    }
    assert(media_display_frame(&display, 250, frame));
    assert(strcmp(frame, "Keep    ") == 0);
}

static void test_clock_wrap(void)
{
    media_display_t display = {.width = 8};
    char frame[MEDIA_DISPLAY_MAX_WIDTH + 1];
    uint32_t start = UINT32_MAX - 100;
    update_text(&display, 0x00, "0123456789", start);
    assert(media_display_frame(&display, start, frame));
    for (uint32_t elapsed = 10; elapsed <= 2000; elapsed += 10)
    {
        bool sent = media_display_frame(&display, start + elapsed, frame);
        assert(sent == (elapsed % 250 == 0));
    }
    assert(strcmp(frame, "23456789") == 0);
}

int main(void)
{
    test_static_and_width_boundaries();
    test_scroll_pauses_and_queue_traffic();
    test_replacement_and_idle();
    test_payload_fields_and_preservation();
    test_invalid_payloads_preserve_state();
    test_clock_wrap();
    puts("All media display tests passed.");
    return 0;
}
