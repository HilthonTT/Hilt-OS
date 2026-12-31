#pragma once

#include <stdbool.h>
#include <stdint.h>

// The speaker inside of the computer. It can only play one tone at a time.

#define SPEAKER_MIN_FREQUENCY 20 // Hz
#define SPEAKER_MAX_FREQUENCY 20000
#define SPEAKER_MAX_DURATION 10000 // milliseconds

// Starts a tone, which replaces the previous one, and doesn't wait until it ends. False if
// the frequency or the duration are out of range.
bool SPEAKER_Play(uint32_t frequency, uint32_t milliseconds);

// For the timer interrupt, every millisecond
void SPEAKER_HandleTick(void);
