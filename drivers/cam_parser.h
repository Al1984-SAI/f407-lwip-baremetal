/**
 * @file    cam_parser.h
 * @brief   Turns a raw sample stream (data + HREF, one sample per PCLK) into a frame.
 *
 * Pure C, no hardware access: can be tested on a PC.
 */
#ifndef CAM_PARSER_H
#define CAM_PARSER_H

#include <stdint.h>

#define CAM_WIDTH        160U
#define CAM_HEIGHT       120U
#define CAM_LINE_BYTES   (CAM_WIDTH * 2U)               /* RGB565 */
#define CAM_FRAME_BYTES  (CAM_LINE_BYTES * CAM_HEIGHT)

/* Sample = GPIOD->IDR: bits 15..8 = camera D7..D0, bit 4 = HREF */
#define CAM_SAMPLE_HREF  0x0010U

typedef struct {
    uint8_t  *frame;        /* CAM_FRAME_BYTES */
    uint32_t  line;         /* completed lines, may exceed CAM_HEIGHT */
    uint32_t  col;          /* bytes in the current line */
    uint32_t  min_len;      /* shortest and longest line, bytes */
    uint32_t  max_len;
    uint32_t  samples;      /* all PCLK edges, HREF low included */
} cam_parser_t;

void cam_parser_reset(cam_parser_t *p, uint8_t *frame);
void cam_parser_feed(cam_parser_t *p, const volatile uint16_t *s, uint32_t n);

/** Close the last line. Call once at the end of the frame. */
void cam_parser_finish(cam_parser_t *p);

#endif /* CAM_PARSER_H */
