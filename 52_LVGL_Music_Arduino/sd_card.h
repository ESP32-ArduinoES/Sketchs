#pragma once

#include <Arduino.h>

bool sd_card_init(uint8_t clk_pin, uint8_t cmd_pin, uint8_t d0_pin,
                  uint8_t d1_pin, uint8_t d2_pin, uint8_t d3_pin);
bool sd_card_is_mounted();
uint64_t sd_card_size_mb();
