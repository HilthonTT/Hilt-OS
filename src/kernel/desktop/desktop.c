#include "desktop.h"
#include "apps/apps.h"
#include "graphics.h"
#include "image.h"
#include "manager.h"
#include "program.h"
#include "wallpaper.h"
#include <core/arrays.h>
#include <core/ctype.h>
#include <core/memory.h>
#include <core/minmax.h>
#include <core/string.h>
#include <drivers/console/framebuffer.h>
#include <drivers/keyboard.h>
#include <drivers/mouse.h>
#include <drivers/pit.h>
#include <fs/filesystem.h>
#include <mm/heap.h>
#include <process/thread.h>
#include <stddef.h>
#include <stdio.h>

// The main loop of the desktop: it reads the mouse and the keyboard, and draws what
// changed. The rest is in windows.c, taskbar.c and overlay.c.

#define THREAD_STACK_SIZE (32 * 1024)
#define MIN_WIDTH 1000 // of the screen
#define MIN_HEIGHT 700
#define MEMORY_FOR_PROGRAMS (8 * 1024 * 1024)
#define CONFIG_PATH "/desktop.cfg" // the wallpaper and the theme, one in each line
#define SCREENSHOT_DIRECTORY "/shots"

#define TICK_INTERVAL 1000 // milliseconds
#define MAX_DIRTY 16

static bool g_IsRunning = false;
static bool g_IsPaused = false;
static int g_Width, g_Height;
static uint32_t *g_Pixels, *g_Background, *g_Blurred;
static char g_Wallpaper[FS_MAX_PATH] = WALLPAPER_WAVES;
static int g_ThemeIndex = 0;
static bool g_IsNewBackground = false; // to be loaded by the thread of the desktop
static bool g_MustTakeScreenshot = false;

// Areas which have to be drawn again
static Rect g_Dirty[MAX_DIRTY];
static int g_DirtyCount = 0;

static int g_MouseX, g_MouseY;
static bool g_IsLeftDown = false, g_IsRightDown = false;
static bool g_HasMouse = false;

// ---- What has to be drawn ----

void DESKTOP_Invalidate(Rect rect)
{
  rect = RECT_Intersect(rect, (Rect){0, 0, g_Width, g_Height});
  if (RECT_IsEmpty(rect))
  {
    return;
  }

  // together with one that it touches, so nothing is drawn twice
  for (int i = 0; i < g_DirtyCount; i++)
  {
    if (!RECT_IsEmpty(RECT_Intersect(g_Dirty[i], rect)))
    {
      g_Dirty[i] = RECT_Union(g_Dirty[i], rect);
      return;
    }
  }

  if (g_DirtyCount < MAX_DIRTY)
  {
    g_Dirty[g_DirtyCount++] = rect;
  }
  else
  {
    g_Dirty[0] = RECT_Union(g_Dirty[0], rect);
  }
}

Rect DESKTOP_GetScreen(void)
{
  return (Rect){0, 0, g_Width, g_Height};
}

// ---- Mouse cursor ----

// An arrow with round corners, in subpixels: the border and the inside
static const int16_t g_CursorBorder[][2] = {{0, 8}, {10, 0}, {24, 2}, {262, 124}, {270, 138}, {262, 154}, {160, 186}, {110, 280}, {96, 288}, {80, 280}, {2, 26}};
static const int16_t g_CursorInside[][2] = {{28, 30}, {236, 138}, {144, 168}, {95, 254}};
#define CURSOR_SIZE 20

static Rect GetCursorRect(void)
{
  return (Rect){g_MouseX - 1, g_MouseY - 1, CURSOR_SIZE, CURSOR_SIZE};
}

static void DrawCursor(Rect dirty)
{
  if (g_HasMouse && !RECT_IsEmpty(RECT_Intersect(GetCursorRect(), dirty)))
  {
    int x = g_MouseX * GFX_SUBPIXELS;
    int y = g_MouseY * GFX_SUBPIXELS;
    GFX_FillPolygon(g_CursorBorder, SIZE(g_CursorBorder), x, y, 0xF0101114);
    GFX_FillPolygon(g_CursorInside, SIZE(g_CursorInside), x, y, 0xFFFFFFFF);
  }
}

// ---- Drawing ----

static void CopyToScreen(Rect rect)
{
  const FramebufferInfo *info = FRAMEBUFFER_GetInfo();
  bool isSameFormat = info->RedPosition == 16 && info->GreenPosition == 8 && info->BluePosition == 0;

  for (int y = rect.Y; y < rect.Y + rect.Height; y++)
  {
    const uint32_t *source = &g_Pixels[y * g_Width];
    volatile uint32_t *line = FRAMEBUFFER_GetLine(y);

    if (isSameFormat)
    {
      memcpy((void *)&line[rect.X], &source[rect.X], rect.Width * sizeof(uint32_t));
      continue;
    }
    for (int x = rect.X; x < rect.X + rect.Width; x++)
    {
      line[x] = FRAMEBUFFER_MapColor(source[x] >> 16, source[x] >> 8, source[x]);
    }
  }
}

static void DrawDirtyAreas(void)
{
  for (int i = 0; i < g_DirtyCount; i++)
  {
    Rect dirty = g_Dirty[i];
    GFX_SetClip(dirty);
    GFX_DrawBackground();
    WINDOWS_Draw(dirty);
    TASKBAR_Draw(dirty);
    OVERLAY_Draw(dirty);
    DrawCursor(dirty);
    CopyToScreen(dirty);
  }
  g_DirtyCount = 0;
}

static void SaveScreenshot(void)
{
  char path[FS_MAX_PATH];
  const char *error = IMAGE_SaveNew(SCREENSHOT_DIRECTORY, "shot", g_Pixels, g_Width, g_Height, path);
  DESKTOP_Notify((error == NULL) ? "Screenshot saved" : "The screenshot can't be saved", (error == NULL) ? path : error);
}

// ---- Mouse ----

static void MoveMouse(int deltaX, int deltaY)
{
  DESKTOP_Invalidate(GetCursorRect());
  g_MouseX = max(min(g_MouseX + deltaX, g_Width - 1), 0);
  g_MouseY = max(min(g_MouseY + deltaY, g_Height - 1), 0);
  DESKTOP_Invalidate(GetCursorRect());
  WINDOWS_MoveMouse(g_MouseX, g_MouseY);
  TASKBAR_MoveMouse(g_MouseX, g_MouseY);
}

static void HandleMouse(MouseEvent event)
{
  if (event.DeltaX != 0 || event.DeltaY != 0)
  {
    MoveMouse(event.DeltaX, event.DeltaY);
  }
  if (event.LeftButton && !g_IsLeftDown && !TASKBAR_Press(g_MouseX, g_MouseY))
  {
    WINDOWS_Press(g_MouseX, g_MouseY, MOUSE_LEFT);
  }
  if (event.RightButton && !g_IsRightDown && !event.LeftButton && g_MouseY < g_Height - TASKBAR_HEIGHT)
  {
    WINDOWS_Press(g_MouseX, g_MouseY, MOUSE_RIGHT);
  }
  if (!event.LeftButton && g_IsLeftDown)
  {
    WINDOWS_ReleaseMouse();
  }
  g_IsLeftDown = event.LeftButton;
  g_IsRightDown = event.RightButton;

  Window *focused = WINDOWS_GetFocused();
  if (event.Wheel != 0 && focused != NULL && focused->OnWheel != NULL)
  {
    focused->OnWheel(focused, event.Wheel);
  }
}

// ---- Keyboard ----

static void ToggleLauncher(void)
{
  if (WINDOW_IsFocused(&g_LauncherWindow))
  {
    WINDOW_Close(&g_LauncherWindow);
  }
  else
  {
    WINDOW_Open(&g_LauncherWindow);
  }
}

static void HandleWindowShortcut(Window *window, int key)
{
  switch (key)
  {
  case KEY_LEFT:
    WINDOWS_Snap(window, SNAP_LEFT);
    break;
  case KEY_RIGHT:
    WINDOWS_Snap(window, SNAP_RIGHT);
    break;
  case KEY_UP:
    WINDOWS_Snap(window, SNAP_FULL);
    break;
  case KEY_DOWN:
    if (window->IsSnapped)
    {
      WINDOWS_Restore(window);
    }
    else
    {
      WINDOWS_Minimize(window);
    }
    break;
  case 'q':
    WINDOW_Close(window);
    break;
  }
}

// The list for the user is in apps/settings.c. False if it isn't one.
static bool HandleShortcut(int key)
{
  static const char shiftedDigits[WORKSPACE_COUNT + 1] = "!@#$";
  Window *focused = WINDOWS_GetFocused();
  bool hasWindow = focused != NULL && focused->Popup == POPUP_NONE;

  switch (key)
  {
  case KEY_SUPER:
    ToggleLauncher();
    return true;
  case KEY_COMMAND_RELEASED:
    SWITCHER_Accept();
    return true;
  case KEY_PRINT_SCREEN:
    DESKTOP_TakeScreenshot();
    return true;
  }
  if (!(key & KEY_COMMAND))
  {
    return false;
  }

  key = tolower(key & ~KEY_COMMAND); // Caps Lock doesn't matter
  const char *digit = (key > 0 && key < 128) ? strchr(shiftedDigits, key) : NULL;
  if (key == '\t')
  {
    SWITCHER_Next();
  }
  else if (key == KEY_ESCAPE)
  {
    SWITCHER_Cancel();
  }
  else if (key == ' ')
  {
    ToggleLauncher();
  }
  else if (key == 't')
  {
    WINDOWS_TileAll();
  }
  else if (key >= '1' && key < '1' + WORKSPACE_COUNT)
  {
    WINDOWS_SetWorkspace(key - '1');
  }
  else if (digit != NULL && hasWindow)
  {
    WINDOWS_MoveToWorkspace(focused, digit - shiftedDigits);
  }
  else if (hasWindow)
  {
    HandleWindowShortcut(focused, key);
  }
  return true;
}

static void HandleInput(void)
{
  if (PROGRAM_IsStarting())
  {
    return; // what is written now is for its window
  }

  MouseEvent event;
  while (MOUSE_TryRead(&event))
  {
    if (!g_IsPaused)
    {
      HandleMouse(event);
    }
  }

  int key;
  while ((key = KEYBOARD_TryReadDesktopKey()) != KEY_NONE)
  {
    if (g_IsPaused)
    {
      if (key < KEY_PRINT_SCREEN)
      {
        KEYBOARD_SendToConsole(key);
      }
      continue;
    }

    Window *focused = WINDOWS_GetFocused();
    if (!HandleShortcut(key) && focused != NULL && focused->OnKey != NULL)
    {
      focused->OnKey(focused, key);
    }
    if (PROGRAM_IsStarting())
    {
      return;
    }
  }
}

// ---- Main loop ----

static void LoadBackground(void)
{
  WALLPAPER_Load(g_Wallpaper, &g_Themes[g_ThemeIndex], g_Background, g_Blurred, g_Width, g_Height);
  GFX_Initialize(g_Pixels, g_Background, g_Blurred, g_Width, g_Height);
}

static void Run(void)
{
  uint64_t nextTick = 0;

  for (;;)
  {
    HandleInput();
    WINDOWS_UpdateFocus();

    if (g_IsNewBackground)
    {
      g_IsNewBackground = false;
      LoadBackground();
      DESKTOP_Invalidate(DESKTOP_GetScreen());
    }

    if (PIT_GetMilliseconds() >= nextTick)
    {
      nextTick = PIT_GetMilliseconds() + TICK_INTERVAL;
      TASKBAR_Tick();
      OVERLAY_Tick();
      WINDOWS_Tick();
    }
    TERMINAL_InvalidateChanges();
    if (!g_IsPaused)
    {
      DrawDirtyAreas();
      if (g_MustTakeScreenshot)
      {
        g_MustTakeScreenshot = false;
        SaveScreenshot();
      }
    }
    THREAD_Wait();
  }
}

// ---- Settings ----

static void LoadConfig(void)
{
  FAT_File file;
  char text[FS_MAX_PATH + 32];
  if (!FS_Open(CONFIG_PATH, &file) || file.Size >= sizeof(text) || FAT_Read(&file, file.Size, text) != file.Size)
  {
    return;
  }

  text[file.Size] = '\0';
  char *theme = strchr(text, '\n'); // older versions only had the wallpaper
  if (theme != NULL)
  {
    *theme++ = '\0';
    char *end = strchr(theme, '\n');
    if (end != NULL)
    {
      *end = '\0';
    }
    g_ThemeIndex = max(THEME_Find(theme), 0);
  }
  if (text[0] == '/' && strlen(text) < sizeof(g_Wallpaper))
  {
    strcpy(g_Wallpaper, text);
  }
}

static void SaveConfig(void)
{
  char text[FS_MAX_PATH + 32];
  snprintf(text, sizeof(text), "%s\n%s\n", g_Wallpaper, g_Themes[g_ThemeIndex].Name);
  FS_WriteFile(CONFIG_PATH, text, strlen(text)); // if it fails, it is only forgotten
}

const char *DESKTOP_GetWallpaper(void)
{
  return g_Wallpaper;
}

void DESKTOP_SetWallpaper(const char *path)
{
  snprintf(g_Wallpaper, sizeof(g_Wallpaper), "%s", path);
  g_IsNewBackground = true;
  SaveConfig();
}

int DESKTOP_GetTheme(void)
{
  return g_ThemeIndex;
}

void DESKTOP_SetTheme(int theme)
{
  g_ThemeIndex = theme;
  g_Style = g_Themes[theme].Style;
  g_IsNewBackground = true; // the waves have its colors
  PROGRAM_NotifyStyle();
  SaveConfig();
}

// ---- Interface for the rest of the system ----

bool DESKTOP_Start(void)
{
  const FramebufferInfo *info = FRAMEBUFFER_GetInfo();
  if (info == NULL || info->Width < MIN_WIDTH || info->Height < MIN_HEIGHT)
  {
    return false;
  }

  g_Width = info->Width;
  g_Height = info->Height;
  size_t size = g_Width * g_Height * sizeof(uint32_t);
  HeapStats heap = HEAP_GetStats();
  if (heap.Total - heap.Used < 3 * size + MEMORY_FOR_PROGRAMS)
  {
    return false;
  }

  g_Pixels = kmalloc(size);
  g_Background = kmalloc(size);
  g_Blurred = kmalloc(size);
  if (g_Pixels == NULL || g_Background == NULL || g_Blurred == NULL ||
      !THREAD_Create(Run, THREAD_STACK_SIZE, NULL))
  {
    kfree(g_Pixels);
    kfree(g_Background);
    kfree(g_Blurred);
    return false;
  }

  LoadConfig();
  g_Style = g_Themes[g_ThemeIndex].Style;
  LoadBackground();
  WINDOWS_Initialize();

  g_HasMouse = MOUSE_Initialize();
  g_MouseX = g_Width / 2;
  g_MouseY = g_Height - TASKBAR_HEIGHT - 40;
  DESKTOP_Invalidate(DESKTOP_GetScreen());

  CONSOLE_SetDriver(TERMINAL_GetConsoleDriver());
  KEYBOARD_SetDesktop(true);
  g_TerminalWindow.IsOpen = true;
  g_IsRunning = true;
  return true;
}

bool DESKTOP_IsRunning(void)
{
  return g_IsRunning;
}

void DESKTOP_SetPaused(bool paused)
{
  g_IsPaused = paused;
  if (g_IsRunning && !paused)
  {
    DESKTOP_Invalidate(DESKTOP_GetScreen());
  }
}

void DESKTOP_TakeScreenshot(void)
{
  g_MustTakeScreenshot = true;
}

void DESKTOP_OpenPath(const char *path)
{
  FAT_File file;
  if (FS_Open(path, &file) && file.IsDirectory)
  {
    FILES_OpenDirectoryWindow(path);
  }
  else if (IMAGE_IsSupported(path))
  {
    PICTURES_OpenFile(path);
  }
  else
  {
    PROGRAM_Launch(NOTES_PATH, path);
  }
}

void DESKTOP_PrepareShutdown(void)
{
  if (g_IsRunning)
  {
    WINDOW_Close(&g_PaintWindow); // which saves the drawing
    PROGRAM_CloseAll();
  }
}
