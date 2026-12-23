/**
 * @file    camera.h
 * @brief   OV7670 without FIFO, 160x120 RGB565, captured by TIM8 + DMA2 from GPIOD.
 *
 * DCMI is not used: DCMI_D5 (PB6) is not routed to the headers of this board.
 * Every PCLK rising edge is captured by TIM8_CH1, which makes DMA2 copy
 * GPIOD->IDR (data bus + HREF) to memory. The method is described in ST AN4666.
 *
 *   D0..D7 -> PD8..PD15    HREF -> PD4    PCLK  -> PC6 (TIM8_CH1, AF3)
 *   XCLK   <- PA8 (MCO1)   VSYNC -> PB7 (EXTI7)
 *   SCL    -- PC0          SDA  -- PA3 (bit-banged SCCB)
 *   RESET  <- PA5          PWDN <- PA6
 */
#ifndef CAMERA_H
#define CAMERA_H

#include <stdint.h>
#include <stdbool.h>
#include "cam_parser.h"

typedef enum {
    CAM_OK = 0,
    CAM_ERR_NO_ACK,         /* nobody answers on SCL/SDA */
    CAM_ERR_BAD_ID,         /* something answers, but it is not an OV7670 */
    CAM_ERR_NO_VSYNC,       /* registers work, but no frames on VSYNC */
    CAM_ERR_TIMEOUT,        /* VSYNC stopped */
    CAM_ERR_NO_PCLK,        /* no clock edges on PCLK */
    CAM_ERR_NO_HREF,        /* PCLK present, HREF never high */
    CAM_ERR_FRAME           /* wrong number of lines or short lines */
} cam_status_t;

typedef enum {
    CAM_IDLE = 0,
    CAM_BUSY,
    CAM_DONE                /* result is ready, see camera_result() */
} cam_state_t;

/** Reset and configure the sensor. Blocking: about 0.5 s, up to 2 s on errors. */
cam_status_t camera_init(void);
cam_status_t camera_init_status(void);

/** Start capturing one frame. 'bars' = the sensor's own colour bar pattern. */
bool camera_start(bool bars);

bool camera_busy(void);

/** Call from the superloop. Returns CAM_DONE exactly once per capture. */
cam_state_t  camera_poll(void);
cam_status_t camera_result(void);

/** Fill the frame buffer with a computed pattern: no camera needed. */
void camera_fill_test(void);

const uint8_t *camera_frame(void);
const cam_parser_t *camera_stats(void);
uint32_t camera_frame_period_ms(void);
const char *camera_status_text(cam_status_t st);

#endif /* CAMERA_H */
