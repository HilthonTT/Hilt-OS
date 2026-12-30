#pragma once

#include <stdbool.h>
#include <stddef.h>

// Text which is being edited, for the "edit" command and for the Notes program

#define TEXT_MAX_SIZE (64 * 1024)

typedef struct
{
  char *Text; // TEXT_MAX_SIZE bytes; it isn't null terminated
  size_t Length;
  size_t Cursor;
  int WantedColumn; // where the cursor goes when moving to a longer line
  bool Modified;
} TextBuffer;

size_t TEXT_GetLineStart(const TextBuffer *buffer, size_t position);
size_t TEXT_GetLineEnd(const TextBuffer *buffer, size_t position);
int TEXT_GetLineNumber(const TextBuffer *buffer); // of the cursor, from 0
int TEXT_GetColumn(const TextBuffer *buffer);
size_t TEXT_FindLine(const TextBuffer *buffer, int line); // the last one if it doesn't exist

void TEXT_SetCursor(TextBuffer *buffer, size_t position);

// Writes, deletes or moves the cursor. Other keys are ignored.
void TEXT_HandleKey(TextBuffer *buffer, int key, int pageSize);
