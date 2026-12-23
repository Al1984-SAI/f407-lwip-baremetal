/**
 * @file    servo.h
 * @brief   Hobby servo (SG90) on TIM4_CH1, PD12 (AF2): 50 Hz PWM, 1 us resolution.
 */
#ifndef SERVO_H
#define SERVO_H

#include <stdint.h>
#include <stdbool.h>

#define SERVO_ANGLE_MIN     0
#define SERVO_ANGLE_MAX     180

/* Pulse width at both ends of travel. Cheap SG90 clones differ: if the servo
 * buzzes against its mechanical stop at 0 or 180, narrow this range. */
#define SERVO_PULSE_MIN_US  600U
#define SERVO_PULSE_MAX_US  2400U

/** Start the timer with no pulses: the servo stays idle until servo_set_angle(). */
void servo_init(uint32_t hclk_hz);

/** Move to 'deg'. Returns false and changes nothing if out of range. */
bool servo_set_angle(int32_t deg);

/** Stop the pulses: the servo releases its shaft. */
void servo_off(void);

/** Last commanded angle, or -1 if the servo is off. */
int32_t servo_get_angle(void);

#endif /* SERVO_H */
