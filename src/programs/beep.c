#include <hilt.h>

// Plays a tone in the speaker

int main(int argc, char **argv)
{
  int frequency = 880;
  int duration = 200;

  if (argc > 3 || (argc > 1 && !ParseCount(argv[1], &frequency)) || (argc > 2 && !ParseCount(argv[2], &duration)) ||
      !PlayTone(frequency, duration))
  {
    printf("Usage: beep [frequency] [milliseconds], for example: beep 440 500\n"
           "The frequency can be from %d to %d Hz, and the time up to %d.\n",
           SPEAKER_MIN_FREQUENCY, SPEAKER_MAX_FREQUENCY, SPEAKER_MAX_DURATION);
    return 1;
  }
  Sleep(duration);
  return 0;
}
