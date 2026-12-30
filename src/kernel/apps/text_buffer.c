#include "text_buffer.h"
#include <core/memory.h>
#include <core/minmax.h>
#include <drivers/keyboard.h>

#define TAB_WIDTH 2 // the tab key inserts spaces

size_t TEXT_GetLineStart(const TextBuffer *buffer, size_t position)
{
  while (position > 0 && buffer->Text[position - 1] != '\n')
  {
    position--;
  }
  return position;
}

size_t TEXT_GetLineEnd(const TextBuffer *buffer, size_t position)
{
  while (position < buffer->Length && buffer->Text[position] != '\n')
  {
    position++;
  }
  return position;
}

int TEXT_GetLineNumber(const TextBuffer *buffer)
{
  int line = 0;
  for (size_t i = 0; i < buffer->Cursor; i++)
  {
    line += (buffer->Text[i] == '\n');
  }
  return line;
}

int TEXT_GetColumn(const TextBuffer *buffer)
{
  return buffer->Cursor - TEXT_GetLineStart(buffer, buffer->Cursor);
}

size_t TEXT_FindLine(const TextBuffer *buffer, int line)
{
  size_t position = 0;
  for (; line > 0; line--)
  {
    size_t end = TEXT_GetLineEnd(buffer, position);
    if (end >= buffer->Length)
    {
      break;
    }
    position = end + 1;
  }
  return position;
}

void TEXT_SetCursor(TextBuffer *buffer, size_t position)
{
  buffer->Cursor = min(position, buffer->Length);
  buffer->WantedColumn = TEXT_GetColumn(buffer);
}

static void Insert(TextBuffer *buffer, char c)
{
  if (buffer->Length >= TEXT_MAX_SIZE)
  {
    return;
  }

  char *position = &buffer->Text[buffer->Cursor];
  memmove(position + 1, position, buffer->Length - buffer->Cursor);
  *position = c;
  buffer->Length++;
  buffer->Cursor++;
  buffer->Modified = true;
}

static void Delete(TextBuffer *buffer)
{
  if (buffer->Cursor < buffer->Length)
  {
    char *position = &buffer->Text[buffer->Cursor];
    buffer->Length--;
    memmove(position, position + 1, buffer->Length - buffer->Cursor);
    buffer->Modified = true;
  }
}

static void MoveVertically(TextBuffer *buffer, int lines)
{
  size_t start = TEXT_GetLineStart(buffer, buffer->Cursor);

  for (; lines < 0 && start > 0; lines++)
  {
    start = TEXT_GetLineStart(buffer, start - 1);
  }
  for (; lines > 0 && TEXT_GetLineEnd(buffer, start) < buffer->Length; lines--)
  {
    start = TEXT_GetLineEnd(buffer, start) + 1;
  }

  buffer->Cursor = min(start + buffer->WantedColumn, TEXT_GetLineEnd(buffer, start));
}

void TEXT_HandleKey(TextBuffer *buffer, int key, int pageSize)
{
  switch (key)
  {
  case KEY_UP:
    MoveVertically(buffer, -1);
    return; // without changing the wanted column
  case KEY_DOWN:
    MoveVertically(buffer, 1);
    return;
  case KEY_PAGE_UP:
    MoveVertically(buffer, -pageSize);
    return;
  case KEY_PAGE_DOWN:
    MoveVertically(buffer, pageSize);
    return;

  case KEY_LEFT:
    if (buffer->Cursor > 0)
    {
      buffer->Cursor--;
    }
    break;
  case KEY_RIGHT:
    if (buffer->Cursor < buffer->Length)
    {
      buffer->Cursor++;
    }
    break;
  case KEY_HOME:
    buffer->Cursor = TEXT_GetLineStart(buffer, buffer->Cursor);
    break;
  case KEY_END:
    buffer->Cursor = TEXT_GetLineEnd(buffer, buffer->Cursor);
    break;

  case KEY_DELETE:
    Delete(buffer);
    break;
  case '\b':
    if (buffer->Cursor > 0)
    {
      buffer->Cursor--;
      Delete(buffer);
    }
    break;
  case '\t':
    for (int i = 0; i < TAB_WIDTH; i++)
    {
      Insert(buffer, ' ');
    }
    break;

  default:
    if (key == '\n' || (key >= ' ' && key <= '~'))
    {
      Insert(buffer, key);
    }
    break;
  }

  buffer->WantedColumn = TEXT_GetColumn(buffer);
}
