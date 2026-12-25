/*
 * Deep sleep. Hold GPIO0 for 5 seconds to sleep; press GPIO0 or GPIO14 to
 * wake (the board then restarts from the beginning, like a power-on).
 */
#pragma once

#define POWER_SLEEP_HOLD_MS  5000

/* Show "Sleeping", wait for the buttons to be released, then deep sleep.
 * Never returns. */
void power_deep_sleep(void) __attribute__((noreturn));

/* Call early at start-up: releases the pins held low during sleep */
void power_on_boot(void);
