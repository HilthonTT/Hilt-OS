#include "program.h"
#include "apps/apps.h"
#include "desktop.h"
#include "icons.h"
#include <core/memory.h>
#include <core/string.h>
#include <drivers/pit.h>
#include <mm/heap.h>
#include <process/thread.h>
#include <stdio.h>

#define MAX_TITLE 64
#define MAX_EVENTS 64
#define MIN_SIZE 100
#define START_TIMEOUT 1000 // milliseconds
#define CLOSE_TIMEOUT 2000

typedef struct ProgramWindow
{
  Window Window; // the first field, so a pointer to it is also a pointer to this
  char Path[FS_MAX_PATH];
  char Title[MAX_TITLE], Heading[MAX_TITLE];
  WindowContents Contents; // in our memory

  // Keys, clicks and the wheel. If the program doesn't read them, the new ones are lost.
  WindowEvent *Events;
  int FirstEvent, EventCount;

  // only the last one of these matters
  bool WasResized, HasNewFocus, IsFocused, HasNewStyle, MustOpen, MustClose;
  char FileToOpen[FS_MAX_PATH];
} ProgramWindow;

static int g_StartingId = 0; // of the process
static uint64_t g_StartingLimit;

// ---- Drawing ----

static bool IsText(const WindowShape *shape)
{
  return shape->Kind == SHAPE_TEXT || shape->Kind == SHAPE_TEXT_LIMITED ||
         shape->Kind == SHAPE_TEXT_RIGHT || shape->Kind == SHAPE_TEXT_CENTERED;
}

static void DrawShape(const WindowShape *shape, Rect rect, const char *text, Rect clip)
{
  Corners corners = {shape->Corners[0], shape->Corners[1], shape->Corners[2], shape->Corners[3]};

  switch (shape->Kind)
  {
  case SHAPE_FILL:
    GFX_FillGradient(rect, corners, shape->Color, shape->BottomColor);
    break;
  case SHAPE_OUTLINE:
    GFX_DrawOutline(rect, corners, shape->Color);
    break;
  case SHAPE_TEXT:
    GFX_DrawText(rect.X, rect.Y, shape->Style, shape->Color, text);
    break;
  case SHAPE_TEXT_LIMITED:
    GFX_DrawTextLimited(rect.X, rect.Y, rect.Width, shape->Style, shape->Color, text);
    break;
  case SHAPE_TEXT_RIGHT:
    GFX_DrawTextRight(rect.X, rect.Y, shape->Style, shape->Color, text);
    break;
  case SHAPE_TEXT_CENTERED:
    GFX_DrawTextCentered(rect, shape->Style, shape->Color, text);
    break;
  case SHAPE_SYMBOL:
    SYMBOL_Draw(shape->Style, rect.X, rect.Y, shape->Color);
    break;
  case SHAPE_CLIP:
    GFX_SetClip(RECT_Intersect(clip, rect));
    break;
  }
}

// The content and the sidebar have the same shapes, but not the same clip rectangle
static void Draw(Window *window, Rect area)
{
  (void)area;
  const WindowContents *contents = &((ProgramWindow *)window)->Contents;
  Rect origin = WINDOW_GetContent(window);
  Rect clip = GFX_GetClip();

  for (uint32_t i = 0; i < contents->ShapeCount; i++)
  {
    const WindowShape *shape = &contents->Shapes[i];
    Rect rect = {origin.X + shape->X, origin.Y + shape->Y, shape->Width, shape->Height};
    DrawShape(shape, rect, IsText(shape) ? &contents->Texts[shape->Text] : NULL, clip);
  }
}

static bool AreValid(const WindowContents *contents)
{
  // all the texts end, at the latest, at the end of the last one
  if (contents->TextsSize > 0 && contents->Texts[contents->TextsSize - 1] != '\0')
  {
    return false;
  }

  for (uint32_t i = 0; i < contents->ShapeCount; i++)
  {
    const WindowShape *shape = &contents->Shapes[i];
    if (shape->Kind > SHAPE_CLIP || (shape->Kind == SHAPE_SYMBOL && shape->Style >= SYMBOL_COUNT) ||
        (IsText(shape) && (shape->Style >= FONT_COUNT || shape->Text >= contents->TextsSize)))
    {
      return false;
    }
  }
  return true;
}

bool PROGRAM_Show(ProgramWindow *program, const WindowContents *contents)
{
  if (contents->ShapeCount > WINDOW_MAX_SHAPES || contents->TextsSize > WINDOW_MAX_TEXTS || !AreValid(contents))
  {
    return false;
  }

  // the shapes, followed by the texts
  uint32_t shapesSize = contents->ShapeCount * sizeof(WindowShape);
  uint8_t *memory = kmalloc(shapesSize + contents->TextsSize + 1); // it could be empty
  if (memory == NULL)
  {
    return false;
  }
  memcpy(memory, contents->Shapes, shapesSize);
  memcpy(memory + shapesSize, contents->Texts, contents->TextsSize);

  kfree((void *)program->Contents.Shapes);
  program->Contents = (WindowContents){
      .Shapes = (const WindowShape *)memory,
      .ShapeCount = contents->ShapeCount,
      .Texts = (const char *)(memory + shapesSize),
      .TextsSize = contents->TextsSize,
  };
  WINDOW_Invalidate(&program->Window);
  return true;
}

// ---- Events ----

static void PushEvent(Window *window, WindowEventKind kind, int x, int y, int value)
{
  ProgramWindow *program = (ProgramWindow *)window;
  if (program->EventCount < MAX_EVENTS)
  {
    WindowEvent *event = &program->Events[(program->FirstEvent + program->EventCount++) % MAX_EVENTS];
    *event = (WindowEvent){.Kind = kind, .X = x, .Y = y, .Value = value};
  }
}

static void OnClick(Window *window, int x, int y)
{
  PushEvent(window, EVENT_CLICK, x, y, 0);
}

static void OnRightClick(Window *window, int x, int y)
{
  PushEvent(window, EVENT_CLICK, x, y, 1);
}

static void OnSidebarClick(Window *window, int x, int y)
{
  PushEvent(window, EVENT_CLICK, x - window->SidebarWidth - WINDOW_GAP, y, 0);
}

static void OnWheel(Window *window, int amount)
{
  PushEvent(window, EVENT_WHEEL, 0, 0, amount);
}

static void OnKey(Window *window, int key)
{
  PushEvent(window, EVENT_KEY, 0, 0, key);
}

static void OnResize(Window *window)
{
  ((ProgramWindow *)window)->WasResized = true;
}

static void OnFocus(Window *window, bool isFocused)
{
  ProgramWindow *program = (ProgramWindow *)window;
  program->HasNewFocus = true;
  program->IsFocused = isFocused;
}

static Process *FindProcess(const ProgramWindow *program)
{
  for (int i = 0; i < PROCESS_MAX_COUNT; i++)
  {
    Process *process = PROCESS_Get(i);
    if (process != NULL && process->Window == program)
    {
      return process;
    }
  }
  return NULL;
}

// The window disappears when the program ends
static bool OnClose(Window *window)
{
  ProgramWindow *program = (ProgramWindow *)window;
  if (program->MustClose)
  {
    // it didn't even notice that we asked before
    FindProcess(program)->MustStop = true;
  }
  program->MustClose = true;
  return false;
}

bool PROGRAM_TryReadEvent(ProgramWindow *program, WindowEvent *eventOut)
{
  *eventOut = (WindowEvent){0};
  if (program->WasResized)
  {
    Rect content = WINDOW_GetContent(&program->Window);
    *eventOut = (WindowEvent){.Kind = EVENT_RESIZE, .X = content.Width, .Y = content.Height};
    program->WasResized = false;
  }
  else if (program->HasNewFocus)
  {
    *eventOut = (WindowEvent){.Kind = EVENT_FOCUS, .Value = program->IsFocused};
    program->HasNewFocus = false;
  }
  else if (program->HasNewStyle)
  {
    eventOut->Kind = EVENT_STYLE;
    program->HasNewStyle = false;
  }
  else if (program->EventCount > 0)
  {
    *eventOut = program->Events[program->FirstEvent];
    program->FirstEvent = (program->FirstEvent + 1) % MAX_EVENTS;
    program->EventCount--;
  }
  else if (program->MustOpen)
  {
    eventOut->Kind = EVENT_OPEN;
    strcpy(eventOut->Path, program->FileToOpen);
    program->MustOpen = false;
  }
  else if (program->MustClose) // after the keys that were pressed before
  {
    eventOut->Kind = EVENT_CLOSE;
    program->MustClose = false;
  }
  else
  {
    return false;
  }
  return true;
}

// ---- Windows ----

static void Free(ProgramWindow *program)
{
  if (program != NULL)
  {
    kfree(program->Events);
    kfree((void *)program->Contents.Shapes);
    kfree(program);
  }
}

ProgramWindow *PROGRAM_CreateWindow(const char *path, const WindowOptions *options)
{
  if (!DESKTOP_IsRunning() || options->Width < MIN_SIZE || options->Height < MIN_SIZE)
  {
    return NULL;
  }

  ProgramWindow *program = kmalloc(sizeof(ProgramWindow));
  WindowEvent *events = kmalloc(MAX_EVENTS * sizeof(WindowEvent));
  if (program == NULL || events == NULL)
  {
    kfree(program);
    kfree(events);
    return NULL;
  }

  int sidebar = (options->SidebarWidth > 0) ? options->SidebarWidth + WINDOW_GAP : 0;
  *program = (ProgramWindow){
      .Window = {
          .Title = program->Title,
          .Heading = program->Heading,
          .Frame = {0, 0, options->Width + sidebar, options->Height + WINDOW_HEADER_HEIGHT},
          .SidebarWidth = options->SidebarWidth,
          .CanResize = options->CanResize,
          .Draw = Draw,
          .DrawSidebar = Draw,
          .OnClick = OnClick,
          .OnRightClick = OnRightClick,
          .OnSidebarClick = OnSidebarClick,
          .OnWheel = OnWheel,
          .OnKey = OnKey,
          .OnResize = OnResize,
          .OnFocus = OnFocus,
          .OnClose = OnClose,
      },
      .Events = events,
      .WasResized = true,
  };
  strcpy(program->Path, path);
  snprintf(program->Title, sizeof(program->Title), "%s", options->Title);

  if (!WINDOW_Add(&program->Window))
  {
    Free(program);
    return NULL;
  }
  WINDOW_Open(&program->Window);
  return program;
}

void PROGRAM_DestroyWindow(ProgramWindow *program)
{
  WINDOW_Remove(&program->Window);
  Free(program);
}

void PROGRAM_SetHeading(ProgramWindow *program, const char *heading)
{
  snprintf(program->Heading, sizeof(program->Heading), "%s", heading);
  WINDOW_Invalidate(&program->Window);
}

// ---- Starting and closing programs ----

static ProgramWindow *Find(const char *path)
{
  for (int i = 0; i < PROCESS_MAX_COUNT; i++)
  {
    const Process *process = PROCESS_Get(i);
    if (process != NULL && process->Window != NULL && strcmp(process->Path, path) == 0)
    {
      return process->Window;
    }
  }
  return NULL;
}

Window *PROGRAM_FindWindow(const char *path)
{
  ProgramWindow *program = Find(path);
  return (program != NULL) ? &program->Window : NULL;
}

void PROGRAM_Launch(const char *path, const char *file)
{
  ProgramWindow *program = Find(path);
  if (program != NULL)
  {
    if (file != NULL)
    {
      strcpy(program->FileToOpen, file);
      program->MustOpen = true;
    }
    WINDOW_Open(&program->Window);
    return;
  }

  char *arguments[] = {(char *)path, (char *)file};
  g_StartingId = PROCESS_Start(path, (file != NULL) ? 2 : 1, arguments, "/");
  g_StartingLimit = PIT_GetMilliseconds() + START_TIMEOUT;
  if (g_StartingId == 0)
  {
    WINDOW_Open(&g_TerminalWindow); // the error is there
  }
}

bool PROGRAM_IsStarting(void)
{
  if (g_StartingId != 0)
  {
    const Process *process = PROCESS_Find(g_StartingId);
    if (process == NULL || process->Window != NULL || PIT_GetMilliseconds() > g_StartingLimit)
    {
      g_StartingId = 0;
    }
  }
  return g_StartingId != 0;
}

void PROGRAM_NotifyStyle(void)
{
  for (int i = 0; i < PROCESS_MAX_COUNT; i++)
  {
    const Process *process = PROCESS_Get(i);
    if (process != NULL && process->Window != NULL)
    {
      process->Window->HasNewStyle = true;
    }
  }
}

void PROGRAM_CloseAll(void)
{
  uint64_t limit = PIT_GetMilliseconds() + CLOSE_TIMEOUT;
  bool areOpen = true;

  for (int i = 0; i < PROCESS_MAX_COUNT; i++)
  {
    const Process *process = PROCESS_Get(i);
    if (process != NULL && process->Window != NULL)
    {
      process->Window->MustClose = true;
    }
  }

  while (areOpen && PIT_GetMilliseconds() < limit)
  {
    THREAD_Wait();
    areOpen = false;
    for (int i = 0; i < PROCESS_MAX_COUNT; i++)
    {
      const Process *process = PROCESS_Get(i);
      areOpen = areOpen || (process != NULL && process->Window != NULL);
    }
  }
}
