#include <hilt.h>

// Plays a melody in the speaker, for example: play c d e f g- g-
//
// A note is a letter from a to g, or r for a silence. After it there can be a # (half a
// tone more), the octave (4 if there isn't any), and a - for each beat that it is longer.

#define BEAT 220 // milliseconds
#define GAP 20   // between the notes, to hear two equal ones
#define DEFAULT_OCTAVE 4
#define MAX_OCTAVE 8
#define MAX_BEATS 16

static char g_Text[64 * 1024];

// Of the highest octave, in Hz: c, c#, d... Each octave has half the frequency of the next one.
static const uint16_t g_Frequencies[] = {4186, 4435, 4699, 4978, 5274, 5588, 5920, 6272, 6645, 7040, 7459, 7902};

typedef struct
{
  uint32_t Frequency; // 0 for a silence
  uint32_t Beats;
} Note;

static bool ParseNote(const char *text, Note *noteOut)
{
  static const uint8_t indices[] = {9, 11, 0, 2, 4, 5, 7}; // a, b, c...
  char letter = tolower(*text++);
  bool isSilence = letter == 'r';
  int octave = DEFAULT_OCTAVE;
  uint32_t index = 0;

  if (!isSilence)
  {
    if (letter < 'a' || letter > 'g')
    {
      return false;
    }
    index = indices[letter - 'a'];
    if (*text == '#')
    {
      index++;
      text++;
    }
    if (isdigit(*text))
    {
      octave = *text++ - '0';
    }
    if (index >= SIZE(g_Frequencies) || octave < 1 || octave > MAX_OCTAVE)
    {
      return false;
    }
  }

  noteOut->Frequency = isSilence ? 0 : g_Frequencies[index] >> (MAX_OCTAVE - octave);
  noteOut->Beats = 1;
  for (; *text == '-'; text++)
  {
    noteOut->Beats++;
  }
  return *text == '\0' && noteOut->Beats <= MAX_BEATS;
}

static bool Play(const char *text)
{
  Note note;
  if (!ParseNote(text, &note))
  {
    printf("%s: not a note. For example: play c d# e5 r g--\n", text);
    return false;
  }

  uint32_t duration = note.Beats * BEAT;
  if (note.Frequency != 0)
  {
    PlayTone(note.Frequency, duration - GAP);
  }
  Sleep(duration);
  return true;
}

// Plays the notes which are separated by spaces. The text is modified.
static bool PlayText(char *text)
{
  while (*text)
  {
    while (isspace(*text))
    {
      text++;
    }
    char *note = text;
    while (*text && !isspace(*text))
    {
      text++;
    }
    if (*text)
    {
      *text++ = '\0';
    }
    if (*note && !Play(note))
    {
      return false;
    }
  }
  return true;
}

int main(int argc, char **argv)
{
  if (argc == 1)
  {
    if (ReadText(NULL, g_Text, sizeof(g_Text)) == 0)
    {
      printf("Usage: play <notes>, for example: play c d e f g- g-\n"
             "       cat docs/ode.txt | play\n");
      return 1;
    }
    return PlayText(g_Text) ? 0 : 1;
  }

  for (int i = 1; i < argc; i++)
  {
    if (!PlayText(argv[i]))
    {
      return 1;
    }
  }
  return 0;
}
