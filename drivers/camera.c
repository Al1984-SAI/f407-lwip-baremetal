/**
 * @file    camera.c
 * @brief   OV7670 driver: bit-banged SCCB, TIM8-triggered DMA capture of GPIOD.
 *
 * Sensor register values are based on Adafruit_OV7670 (MIT license,
 * (c) 2020 P Burgess for Adafruit Industries).
 */
#include "camera.h"
#include "gpio.h"
#include "systick.h"
#include "stm32f4xx.h"

#define SCL_PORT    GPIOC
#define SCL_PIN     0U
#define SDA_PORT    GPIOA
#define SDA_PIN     3U
#define RET_PORT    GPIOA
#define RET_PIN     5U
#define PWDN_PORT   GPIOA
#define PWDN_PIN    6U
#define VS_PORT     GPIOB
#define VS_PIN      7U

#define OV_ADDR_W   0x42U
#define OV_ADDR_R   0x43U
#define OV_REG_PID  0x0AU
#define OV_REG_VER  0x0BU

#define REG_XSC     0x70U       /* bit 7 = test pattern, bit 0 */
#define REG_YSC     0x71U       /* bit 7 = test pattern, bit 1 */
#define SCALE_1X    0x20U
#define REG_BD50ST  0x9DU
#define REG_BD50MAX 0xA5U

#define SAMPLES     1024U       /* circular DMA buffer: two halves of 512 */
#define FRAME_ROWS  510U        /* sensor rows per frame, blanking included */
#define CAPTURE_TIMEOUT_MS  3000U
#define CAM_IRQ_PRIO        5U  /* same for EXTI and DMA: they never nest */

typedef struct {
    uint8_t reg;
    uint8_t val;
} reg_val_t;

static const reg_val_t s_regs[] = {
    /* Clock: PLL bypassed, XCLK divided. Slow on purpose: the sampling
     * window of the DMA stays wide even with jumper wires. */
    { 0x6B, 0x00 }, { 0x11, 0x01 },
    /* RGB565, full output range */
    { 0x12, 0x04 }, { 0x8C, 0x00 }, { 0x40, 0xD0 },
    { 0x3A, 0x04 }, { 0x15, 0x00 },
    /* Gamma */
    { 0x7A, 0x20 }, { 0x7B, 0x1C }, { 0x7C, 0x28 }, { 0x7D, 0x3C },
    { 0x7E, 0x55 }, { 0x7F, 0x68 }, { 0x80, 0x76 }, { 0x81, 0x80 },
    { 0x82, 0x88 }, { 0x83, 0x8F }, { 0x84, 0x96 }, { 0x85, 0xA3 },
    { 0x86, 0xAF }, { 0x87, 0xC4 }, { 0x88, 0xD7 }, { 0x89, 0xE8 },
    /* Exposure and gain: configure with AGC/AEC off, then switch on */
    { 0x13, 0xE0 }, { 0x00, 0x00 }, { 0x0D, 0x00 }, { 0x14, 0x20 },
    { 0xA5, 0x05 }, { 0xAB, 0x07 }, { 0x24, 0x75 }, { 0x25, 0x63 },
    { 0x26, 0xA5 }, { 0x9F, 0x78 }, { 0xA0, 0x68 }, { 0xA1, 0x03 },
    { 0xA6, 0xDF }, { 0xA7, 0xDF }, { 0xA8, 0xF0 }, { 0xA9, 0x90 },
    { 0xAA, 0x94 }, { 0x13, 0xE5 },
    { 0x3B, 0x0A },             /* 50 Hz mains, exposure may go below 1 step */
    /* Analog and reserved registers */
    { 0x0E, 0x61 }, { 0x0F, 0x4B }, { 0x16, 0x02 }, { 0x1E, 0x07 },
    { 0x21, 0x02 }, { 0x22, 0x91 }, { 0x29, 0x07 }, { 0x33, 0x0B },
    { 0x35, 0x0B }, { 0x37, 0x1D }, { 0x38, 0x71 }, { 0x39, 0x2A },
    { 0x3C, 0x78 }, { 0x4D, 0x40 }, { 0x4E, 0x20 }, { 0x69, 0x5D },
    { 0x74, 0x19 }, { 0x8D, 0x4F }, { 0x8E, 0x00 }, { 0x8F, 0x00 },
    { 0x90, 0x00 }, { 0x91, 0x00 }, { 0x92, 0x00 }, { 0x96, 0x00 },
    { 0x9A, 0x80 }, { 0xB0, 0x84 }, { 0xB1, 0x0C }, { 0xB2, 0x0E },
    { 0xB3, 0x82 }, { 0xB8, 0x0A },
    /* White balance */
    { 0x43, 0x14 }, { 0x44, 0xF0 }, { 0x45, 0x34 }, { 0x46, 0x58 },
    { 0x47, 0x28 }, { 0x48, 0x3A }, { 0x59, 0x88 }, { 0x5A, 0x88 },
    { 0x5B, 0x44 }, { 0x5C, 0x67 }, { 0x5D, 0x49 }, { 0x5E, 0x0E },
    /* Lens correction */
    { 0x64, 0x04 }, { 0x65, 0x20 }, { 0x66, 0x05 }, { 0x94, 0x04 },
    { 0x95, 0x08 },
    { 0x6C, 0x0A }, { 0x6D, 0x55 }, { 0x6E, 0x11 }, { 0x6F, 0x9F },
    /* Colour matrix, brightness, contrast */
    { 0x4F, 0x80 }, { 0x50, 0x80 }, { 0x51, 0x00 }, { 0x52, 0x22 },
    { 0x53, 0x5E }, { 0x54, 0x80 }, { 0x55, 0x00 }, { 0x56, 0x40 },
    { 0x57, 0x80 },
    { 0x13, 0xE7 },             /* AGC + AEC + AWB */
    /* 160x120: downsample VGA by 4 */
    { 0x0C, 0x04 }, { 0x3E, 0x1A }, { 0x72, 0x22 }, { 0x73, 0xF2 },
    { REG_XSC, SCALE_1X }, { REG_YSC, SCALE_1X },
    { 0x17, 0x17 }, { 0x18, 0x05 }, { 0x32, 0x92 },     /* HSTART 186, HSTOP 42 */
    { 0x19, 0x02 }, { 0x1A, 0x7A }, { 0x03, 0x0F },     /* VSTART 11, VSTOP 491 */
    { 0xA2, 0x02 },
};

static __ALIGNED(4) uint8_t s_frame[CAM_FRAME_BYTES];
static volatile uint16_t s_samples[SAMPLES];
static cam_parser_t      s_parser;

typedef enum {
    CAP_OFF = 0,
    CAP_ARMED,              /* waiting for the start of a frame */
    CAP_RUN,
    CAP_END
} cap_state_t;

static volatile cap_state_t s_cap;
static volatile uint32_t    s_skip;         /* frames to skip before capture */
static cam_status_t         s_init_status = CAM_ERR_NO_ACK;
static cam_status_t         s_result;
static uint32_t             s_t_start;
static uint32_t             s_period_ms;
static bool                 s_bars;         /* test pattern is on in the sensor */

/* ---- SCCB (I2C-like) master ---------------------------------------------- */

static void delay_us(uint32_t us)
{
    const uint32_t start  = DWT->CYCCNT;
    const uint32_t cycles = us * (SystemCoreClock / 1000000U);

    while ((DWT->CYCCNT - start) < cycles) {
    }
}

/* The lines are open-drain with weak internal pull-ups: rise time is slow,
 * so half a bit takes 10 us (about 50 kHz). */
static void scl(uint32_t level)
{
    if (level != 0U) {
        gpio_set(SCL_PORT, SCL_PIN);
    } else {
        gpio_clear(SCL_PORT, SCL_PIN);
    }
    delay_us(10U);
}

static void sda(uint32_t level)
{
    if (level != 0U) {
        gpio_set(SDA_PORT, SDA_PIN);
    } else {
        gpio_clear(SDA_PORT, SDA_PIN);
    }
    delay_us(10U);
}

static void sccb_start(void)
{
    sda(1U);
    scl(1U);
    sda(0U);
    scl(0U);
}

static void sccb_stop(void)
{
    sda(0U);
    scl(1U);
    sda(1U);
}

static bool sccb_tx(uint8_t b)
{
    uint32_t i;
    bool     ack;

    for (i = 0U; i < 8U; i++) {
        sda(((uint32_t)b >> (7U - i)) & 1U);
        scl(1U);
        scl(0U);
    }
    sda(1U);
    scl(1U);
    ack = (gpio_read(SDA_PORT, SDA_PIN) == 0U);
    scl(0U);
    return ack;
}

static uint8_t sccb_rx(void)
{
    uint32_t i;
    uint32_t b = 0U;

    sda(1U);
    for (i = 0U; i < 8U; i++) {
        scl(1U);
        b = (b << 1) | gpio_read(SDA_PORT, SDA_PIN);
        scl(0U);
    }
    sda(1U);                    /* NACK: single byte read */
    scl(1U);
    scl(0U);
    return (uint8_t)b;
}

static bool reg_write(uint8_t reg, uint8_t val)
{
    bool ok;

    sccb_start();
    ok = sccb_tx(OV_ADDR_W);
    ok = sccb_tx(reg) && ok;
    ok = sccb_tx(val) && ok;
    sccb_stop();
    return ok;
}

static bool reg_read(uint8_t reg, uint8_t *val)
{
    bool ok;

    /* SCCB has no repeated start: write the address, stop, then read */
    sccb_start();
    ok = sccb_tx(OV_ADDR_W);
    ok = sccb_tx(reg) && ok;
    sccb_stop();
    sccb_start();
    ok = sccb_tx(OV_ADDR_R) && ok;
    *val = sccb_rx();
    sccb_stop();
    return ok;
}

/* ---- hardware set-up ----------------------------------------------------- */

static void pins_init(void)
{
    uint32_t pin;

    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN
                  | RCC_AHB1ENR_GPIODEN | RCC_AHB1ENR_DMA2EN;
    RCC->APB2ENR |= RCC_APB2ENR_TIM8EN | RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;

    /* Cycle counter for microsecond delays */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    /* Inputs are pulled down: a missing wire reads as a steady 0 */
    for (pin = 8U; pin <= 15U; pin++) {
        gpio_config(GPIOD, pin, GPIO_MODE_IN, GPIO_OT_PP, GPIO_SPEED_LOW, GPIO_PULL_DOWN, 0U);
    }
    gpio_config(GPIOD, 4U, GPIO_MODE_IN, GPIO_OT_PP, GPIO_SPEED_LOW, GPIO_PULL_DOWN, 0U);
    gpio_config(VS_PORT, VS_PIN, GPIO_MODE_IN, GPIO_OT_PP, GPIO_SPEED_LOW, GPIO_PULL_DOWN, 0U);
    gpio_config(GPIOC, 6U, GPIO_MODE_AF, GPIO_OT_PP, GPIO_SPEED_LOW, GPIO_PULL_DOWN, 3U);

    gpio_set(SCL_PORT, SCL_PIN);
    gpio_set(SDA_PORT, SDA_PIN);
    gpio_config(SCL_PORT, SCL_PIN, GPIO_MODE_OUT, GPIO_OT_OD, GPIO_SPEED_LOW, GPIO_PULL_UP, 0U);
    gpio_config(SDA_PORT, SDA_PIN, GPIO_MODE_OUT, GPIO_OT_OD, GPIO_SPEED_LOW, GPIO_PULL_UP, 0U);

    gpio_clear(RET_PORT, RET_PIN);          /* hold in reset */
    gpio_clear(PWDN_PORT, PWDN_PIN);        /* powered up */
    gpio_config(RET_PORT, RET_PIN, GPIO_MODE_OUT, GPIO_OT_PP, GPIO_SPEED_LOW, GPIO_PULL_NONE, 0U);
    gpio_config(PWDN_PORT, PWDN_PIN, GPIO_MODE_OUT, GPIO_OT_PP, GPIO_SPEED_LOW, GPIO_PULL_NONE, 0U);

    /* XCLK on MCO1: HSE 25 MHz / 2 = 12.5 MHz (HSI 16 MHz if HSE is dead) */
    if ((RCC->CR & RCC_CR_HSERDY) != 0U) {
        RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_MCO1 | RCC_CFGR_MCO1PRE))
                  | RCC_CFGR_MCO1_1 | RCC_CFGR_MCO1PRE_2;
    } else {
        RCC->CFGR &= ~(RCC_CFGR_MCO1 | RCC_CFGR_MCO1PRE);
    }
    gpio_config(GPIOA, 8U, GPIO_MODE_AF, GPIO_OT_PP, GPIO_SPEED_MEDIUM, GPIO_PULL_NONE, 0U);
}

static void capture_hw_init(void)
{
    /* TIM8_CH1: capture on every PCLK rising edge, no filter */
    TIM8->CR1   = 0U;
    TIM8->DIER  = 0U;
    TIM8->CCER  = 0U;
    TIM8->PSC   = 0U;
    TIM8->ARR   = 0xFFFFU;
    TIM8->CCMR1 = TIM_CCMR1_CC1S_0;
    TIM8->CR1   = TIM_CR1_CEN;

    /* VSYNC: PB7 -> EXTI7, both edges */
    SYSCFG->EXTICR[1] = (SYSCFG->EXTICR[1] & ~SYSCFG_EXTICR2_EXTI7) | SYSCFG_EXTICR2_EXTI7_PB;
    EXTI->RTSR |= (1UL << VS_PIN);
    EXTI->FTSR |= (1UL << VS_PIN);

    NVIC_SetPriority(EXTI9_5_IRQn, CAM_IRQ_PRIO);
    NVIC_SetPriority(DMA2_Stream2_IRQn, CAM_IRQ_PRIO);
    NVIC_EnableIRQ(EXTI9_5_IRQn);
    NVIC_EnableIRQ(DMA2_Stream2_IRQn);
}

#define DMA_S2_FLAGS  (DMA_LIFCR_CTCIF2 | DMA_LIFCR_CHTIF2 | DMA_LIFCR_CTEIF2 \
                     | DMA_LIFCR_CDMEIF2 | DMA_LIFCR_CFEIF2)

static void sampling_stop(void)
{
    TIM8->DIER = 0U;
    TIM8->CCER = 0U;
    DMA2_Stream2->CR &= ~DMA_SxCR_EN;
    while ((DMA2_Stream2->CR & DMA_SxCR_EN) != 0U) {
    }
    /* Stopping a running stream sets TCIF: drop it, or the interrupt would
     * feed stale samples into a finished frame */
    DMA2->LIFCR = DMA_S2_FLAGS;
    __DSB();
    NVIC_ClearPendingIRQ(DMA2_Stream2_IRQn);
}

static void sampling_start(void)
{
    sampling_stop();
    DMA2_Stream2->PAR  = (uint32_t)&GPIOD->IDR;
    DMA2_Stream2->M0AR = (uint32_t)&s_samples[0];
    DMA2_Stream2->NDTR = SAMPLES;
    DMA2_Stream2->FCR  = 0U;                            /* direct mode */
    DMA2_Stream2->CR   = (7UL << DMA_SxCR_CHSEL_Pos)    /* TIM8_CH1 */
                       | DMA_SxCR_PL                    /* very high priority */
                       | DMA_SxCR_MSIZE_0 | DMA_SxCR_PSIZE_0
                       | DMA_SxCR_MINC | DMA_SxCR_CIRC
                       | DMA_SxCR_HTIE | DMA_SxCR_TCIE;
    DMA2_Stream2->CR  |= DMA_SxCR_EN;
    TIM8->SR   = 0U;
    TIM8->DIER = TIM_DIER_CC1DE;
    TIM8->CCER = TIM_CCER_CC1E;
}

/* Parse the completed halves of the circular buffer. ISR context only. */
static void process_halves(void)
{
    const uint32_t isr = DMA2->LISR;

    if ((isr & DMA_LISR_HTIF2) != 0U) {
        DMA2->LIFCR = DMA_LIFCR_CHTIF2;
        cam_parser_feed(&s_parser, &s_samples[0], SAMPLES / 2U);
    }
    if ((isr & DMA_LISR_TCIF2) != 0U) {
        DMA2->LIFCR = DMA_LIFCR_CTCIF2;
        cam_parser_feed(&s_parser, &s_samples[SAMPLES / 2U], SAMPLES / 2U);
    }
}

void DMA2_Stream2_IRQHandler(void)
{
    process_halves();
}

/* VSYNC is high between frames: falling edge = frame start, rising = end */
void EXTI9_5_IRQHandler(void)
{
    uint32_t pos;

    EXTI->PR = (1UL << VS_PIN);

    if (gpio_read(VS_PORT, VS_PIN) == 0U) {
        if (s_cap == CAP_ARMED) {
            if (s_skip != 0U) {
                s_skip--;
            } else {
                cam_parser_reset(&s_parser, s_frame);
                sampling_start();
                s_cap = CAP_RUN;
            }
        }
    } else if (s_cap == CAP_RUN) {
        TIM8->DIER = 0U;                    /* no new requests */
        TIM8->CCER = 0U;
        __DSB();
        process_halves();
        /* The unfinished half: samples written since its start */
        pos = (SAMPLES - DMA2_Stream2->NDTR) % (SAMPLES / 2U);
        if (DMA2_Stream2->NDTR > (SAMPLES / 2U)) {
            cam_parser_feed(&s_parser, &s_samples[0], pos);
        } else {
            cam_parser_feed(&s_parser, &s_samples[SAMPLES / 2U], pos);
        }
        sampling_stop();
        cam_parser_finish(&s_parser);
        s_cap = CAP_END;
    } else {
        /* not capturing */
    }
}

/* ---- public API ---------------------------------------------------------- */

/* Wait for a VSYNC rising edge, false on timeout */
static bool wait_vsync_rise(uint32_t timeout_ms)
{
    const uint32_t t0 = systick_ms();
    uint32_t       last = 1U;
    uint32_t       now;

    while ((systick_ms() - t0) < timeout_ms) {
        now = gpio_read(VS_PORT, VS_PIN);
        if ((now != 0U) && (last == 0U)) {
            return true;
        }
        last = now;
    }
    return false;
}

static cam_status_t init_sequence(void)
{
    uint8_t  pid = 0U;
    uint8_t  ver = 0U;
    uint32_t i;
    uint32_t t0;
    uint32_t rows;

    pins_init();
    systick_delay_ms(10U);
    gpio_set(RET_PORT, RET_PIN);
    systick_delay_ms(10U);

    if (!reg_read(OV_REG_PID, &pid) || !reg_read(OV_REG_VER, &ver)) {
        return CAM_ERR_NO_ACK;
    }
    if ((pid != 0x76U) || (ver != 0x73U)) {
        return CAM_ERR_BAD_ID;
    }
    (void)reg_write(0x12U, 0x80U);          /* software reset: ACK may be lost */
    systick_delay_ms(10U);

    for (i = 0U; i < (sizeof(s_regs) / sizeof(s_regs[0])); i++) {
        if (!reg_write(s_regs[i].reg, s_regs[i].val)) {
            return CAM_ERR_NO_ACK;
        }
        systick_delay_ms(1U);               /* the sensor may lock up without it */
    }

    if (!wait_vsync_rise(1000U)) {
        return CAM_ERR_NO_VSYNC;
    }
    t0 = systick_ms();
    if (!wait_vsync_rise(1000U)) {
        return CAM_ERR_NO_VSYNC;
    }
    s_period_ms = systick_ms() - t0;

    /* Anti-flicker step = rows per 10 ms (half a period of 50 Hz mains) */
    if (s_period_ms != 0U) {
        rows = (FRAME_ROWS * 10U) / s_period_ms;
        rows = (rows > 255U) ? 255U : ((rows == 0U) ? 1U : rows);
        (void)reg_write(REG_BD50ST, (uint8_t)rows);
        /* Longest exposure: as many 10 ms steps as fit into a frame */
        rows = s_period_ms / 10U;
        rows = (rows > 32U) ? 32U : ((rows < 2U) ? 2U : rows);
        (void)reg_write(REG_BD50MAX, (uint8_t)(rows - 1U));
    }
    capture_hw_init();
    EXTI->PR   = (1UL << VS_PIN);
    EXTI->IMR |= (1UL << VS_PIN);
    return CAM_OK;
}

cam_status_t camera_init(void)
{
    EXTI->IMR &= ~(1UL << VS_PIN);
    s_cap = CAP_OFF;
    s_bars = false;
    s_period_ms = 0U;
    s_init_status = init_sequence();
    return s_init_status;
}

cam_status_t camera_init_status(void)
{
    return s_init_status;
}

bool camera_start(bool bars)
{
    if ((s_init_status != CAM_OK) || (s_cap != CAP_OFF)) {
        return false;
    }
    s_skip = 0U;
    if (bars != s_bars) {
        /* Pattern 2 = eight colour bars */
        (void)reg_write(REG_XSC, SCALE_1X);
        (void)reg_write(REG_YSC, bars ? (SCALE_1X | 0x80U) : SCALE_1X);
        s_bars = bars;
        s_skip = 2U;
    }
    s_t_start = systick_ms();
    s_cap = CAP_ARMED;
    return true;
}

bool camera_busy(void)
{
    return s_cap != CAP_OFF;
}

static cam_status_t check_frame(void)
{
    if (s_parser.samples == 0U) {
        return CAM_ERR_NO_PCLK;
    }
    if (s_parser.line == 0U) {
        return CAM_ERR_NO_HREF;
    }
    if ((s_parser.line < CAM_HEIGHT) || (s_parser.min_len < CAM_LINE_BYTES)) {
        return CAM_ERR_FRAME;
    }
    return CAM_OK;
}

cam_state_t camera_poll(void)
{
    if (s_cap == CAP_OFF) {
        return CAM_IDLE;
    }
    if (s_cap == CAP_END) {
        s_result = check_frame();
        s_cap = CAP_OFF;
        return CAM_DONE;
    }
    if ((systick_ms() - s_t_start) > CAPTURE_TIMEOUT_MS) {
        NVIC_DisableIRQ(EXTI9_5_IRQn);
        NVIC_DisableIRQ(DMA2_Stream2_IRQn);
        sampling_stop();
        s_cap = CAP_OFF;
        NVIC_EnableIRQ(DMA2_Stream2_IRQn);
        NVIC_EnableIRQ(EXTI9_5_IRQn);
        s_result = CAM_ERR_TIMEOUT;
        s_init_status = CAM_ERR_TIMEOUT;    /* force a new init next time */
        return CAM_DONE;
    }
    return CAM_BUSY;
}

cam_status_t camera_result(void)
{
    return s_result;
}

void camera_fill_test(void)
{
    /* White, yellow, cyan, green, magenta, red, blue, black */
    static const uint16_t bars[8] = {
        0xFFFFU, 0xFFE0U, 0x07FFU, 0x07E0U, 0xF81FU, 0xF800U, 0x001FU, 0x0000U
    };
    uint32_t x;
    uint32_t y;

    for (y = 0U; y < CAM_HEIGHT; y++) {
        for (x = 0U; x < CAM_WIDTH; x++) {
            const uint16_t c = bars[(x * 8U) / CAM_WIDTH];
            s_frame[(y * CAM_LINE_BYTES) + (x * 2U)]      = (uint8_t)(c >> 8);
            s_frame[(y * CAM_LINE_BYTES) + (x * 2U) + 1U] = (uint8_t)c;
        }
    }
}

const uint8_t *camera_frame(void)
{
    return s_frame;
}

const cam_parser_t *camera_stats(void)
{
    return &s_parser;
}

uint32_t camera_frame_period_ms(void)
{
    return s_period_ms;
}

const char *camera_status_text(cam_status_t st)
{
    switch (st) {
    case CAM_OK:           return "OK";
    case CAM_ERR_NO_ACK:   return "NO ACK: check 3.3V, GND, SCL, SDA, RET, PWDN, XCLK";
    case CAM_ERR_BAD_ID:   return "BAD ID: check 3.3V, SCL and SDA";
    case CAM_ERR_NO_VSYNC: return "NO VSYNC: check VS and XCLK";
    case CAM_ERR_TIMEOUT:  return "TIMEOUT: VSYNC stopped";
    case CAM_ERR_NO_PCLK:  return "NO PCLK: check PCLK";
    case CAM_ERR_NO_HREF:  return "NO HREF: check HS";
    case CAM_ERR_FRAME:    return "BAD FRAME: check PCLK and HS";
    default:               return "UNKNOWN";
    }
}
