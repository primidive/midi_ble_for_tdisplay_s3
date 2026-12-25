/*
 * Battery level of the T-Display S3 (LiPo voltage on GPIO4 through a 1:2
 * divider).
 *
 * On battery the percentage comes from the voltage. While charging, the
 * charger lifts the voltage to ~4.2 V straight away, so instead the
 * percentage is estimated: it starts from the level before USB was plugged
 * in and adds charge over time from USER_BATTERY_CAPACITY_MAH and
 * USER_CHARGE_CURRENT_MA in user_config.h. USB power is detected from the
 * measured voltage: on USB it reads ~4.7-4.8 V, above any battery voltage.
 * (Whether a battery is connected can't be told while on USB.)
 */
#pragma once

void battery_start(void);
