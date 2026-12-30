#pragma once

#include <stdbool.h>
#include <stddef.h>

// Text which is being edited, for the editors of the terminal and of the desktop

#define TEXT_MAX_SIZE (64 * 1024)

typedef struct
{
  char *Text; // allocated by TEXT_Initialize; it isn't null terminated
  size_t Length;
  size_t Cursor;
  int WantedColumn; // where the cursor goes when moving to a longer line
  bool Modified;
} TextBuffer;

bool TEXT_Initialize(TextBuffer *buffer); // false if there isn't enough memory
void TEXT_Free(TextBuffer *buffer);

// These return NULL, or an error message. A file which doesn't exist is empty, and it
// is created by TEXT_Save. The path must be absolute.
const char *TEXT_Load(TextBuffer *buffer, const char *path);
const char *TEXT_Save(TextBuffer *buffer, const char *path);

size_t TEXT_GetLineStart(const TextBuffer *buffer, size_t position);
size_t TEXT_GetLineEnd(const TextBuffer *buffer, size_t position);
int TEXT_GetLineNumber(const TextBuffer *buffer); // of the cursor, from 0
int TEXT_GetColumn(const TextBuffer *buffer);
size_t TEXT_FindLine(const TextBuffer *buffer, int line); // the last one if it doesn't exist

void TEXT_SetCursor(TextBuffer *buffer, size_t position);

// Writes, deletes or moves the cursor. Other keys are ignored.
void TEXT_HandleKey(TextBuffer *buffer, int key, int pageSize);
