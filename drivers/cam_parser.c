/**
 * @file    cam_parser.c
 * @brief   Raw camera samples -> RGB565 frame.
 *
 * PCLK may toggle outside the active part of a line, so bytes are accepted
 * only while HREF is high and every line starts at its own offset. An extra
 * clock therefore cannot shift the rest of the picture.
 */
#include "cam_parser.h"

void cam_parser_reset(cam_parser_t *p, uint8_t *frame)
{
    p->frame   = frame;
    p->line    = 0U;
    p->col     = 0U;
    p->min_len = 0xFFFFFFFFU;
    p->max_len = 0U;
    p->samples = 0U;
}

static void line_end(cam_parser_t *p)
{
    if (p->col < p->min_len) {
        p->min_len = p->col;
    }
    if (p->col > p->max_len) {
        p->max_len = p->col;
    }
    p->line++;
    p->col = 0U;
}

void cam_parser_feed(cam_parser_t *p, const volatile uint16_t *s, uint32_t n)
{
    uint32_t i;

    for (i = 0U; i < n; i++) {
        const uint32_t v = s[i];

        if ((v & CAM_SAMPLE_HREF) != 0U) {
            if ((p->line < CAM_HEIGHT) && (p->col < CAM_LINE_BYTES)) {
                p->frame[(p->line * CAM_LINE_BYTES) + p->col] = (uint8_t)(v >> 8);
            }
            p->col++;
        } else if (p->col != 0U) {
            line_end(p);
        } else {
            /* blanking */
        }
    }
    p->samples += n;
}

void cam_parser_finish(cam_parser_t *p)
{
    if (p->col != 0U) {
        line_end(p);
    }
    if (p->line == 0U) {
        p->min_len = 0U;
    }
}
