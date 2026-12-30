#include "../controls.h"
#include "../desktop.h"
#include "../image.h"
#include "../wallpaper.h"
#include "apps.h"
#include <core/minmax.h>
#include <core/string.h>
#include <drivers/keyboard.h>
#include <fs/filesystem.h>
#include <stddef.h>

// Shows the images of a directory, one at a time

#define WIDTH 780
#define HEIGHT 560
#define PADDING 16
#define FOOTER_HEIGHT 58
#define BUTTON_SIZE 36
#define WALLPAPER_BUTTON_WIDTH 170
#define MAX_PATH_WITHOUT_NAME (FS_MAX_PATH - FAT_NAME_SIZE)

static char g_Path[FS_MAX_PATH] = WALLPAPER_DIRECTORY "/dusk.jpg";
static Image g_Image;

static void Draw(Window *window, Rect content);
static void OnOpen(Window *window);
static void OnClick(Window *window, int x, int y);
static void OnKey(Window *window, int key);
static bool OnClose(Window *window);

Window g_PicturesWindow = {
    .Title = "Pictures",
    .Frame = {0, 0, WIDTH, HEIGHT},
    .CanResize = true,
    .Draw = Draw,
    .OnOpen = OnOpen,
    .OnClick = OnClick,
    .OnKey = OnKey,
    .OnClose = OnClose,
};

static void Load(void)
{
  IMAGE_Free(&g_Image);
  IMAGE_Load(g_Path, false, &g_Image);
  g_PicturesWindow.Title = strrchr(g_Path, '/') + 1;
  WINDOW_Invalidate(&g_PicturesWindow);
}

static void OnOpen(Window *window)
{
  (void)window;
  Load();
}

static bool OnClose(Window *window)
{
  (void)window;
  IMAGE_Free(&g_Image); // it is big
  return true;
}

void PICTURES_OpenFile(const char *path)
{
  bool wasOpen = g_PicturesWindow.IsOpen;
  strcpy(g_Path, path);
  WINDOW_Open(&g_PicturesWindow);
  if (wasOpen)
  {
    Load();
  }
}

// The order is the one of the directory. After the last one comes the first one.
static void GoToNeighbor(bool isNext)
{
  char directoryPath[FS_MAX_PATH];
  char name[FAT_NAME_SIZE], previous[FAT_NAME_SIZE] = "", first[FAT_NAME_SIZE] = "", found[FAT_NAME_SIZE] = "";
  const char *current = strrchr(g_Path, '/') + 1;
  size_t length = current - g_Path;
  FAT_File directory;
  FAT_DirectoryEntry entry;
  bool isAfterCurrent = false;

  strcpy(directoryPath, g_Path);
  directoryPath[max(length - 1, 1u)] = '\0'; // without the last slash, except in "/"
  if (length > MAX_PATH_WITHOUT_NAME || !FS_Open(directoryPath, &directory))
  {
    return;
  }

  while (FAT_ReadEntry(&directory, &entry))
  {
    FAT_GetEntryName(&entry, name);
    if ((entry.Attributes & FAT_ATTRIBUTE_DIRECTORY) || !IMAGE_IsSupported(name))
    {
      continue;
    }
    if (first[0] == '\0')
    {
      strcpy(first, name);
    }
    if (isNext && isAfterCurrent)
    {
      strcpy(found, name);
      break;
    }
    if (strcmp(name, current) == 0)
    {
      isAfterCurrent = true;
      if (!isNext && previous[0] != '\0')
      {
        break; // it's the one before
      }
    }
    strcpy(previous, name);
  }

  // when going back from the first one, the previous one is the last of the directory
  const char *result = !isNext ? previous : (found[0] != '\0') ? found : first;
  if (result[0] != '\0')
  {
    strcpy(&g_Path[length], result);
    Load();
  }
}

// ---- Drawing ----

static Rect GetButton(int index) // previous, next, and use as wallpaper
{
  Rect content = WINDOW_GetContent(&g_PicturesWindow);
  int y = content.Height - FOOTER_HEIGHT + 10;
  return (index < 2) ? (Rect){PADDING + 4 + index * (BUTTON_SIZE + 8), y, BUTTON_SIZE, BUTTON_SIZE}
                     : (Rect){content.Width - PADDING - 4 - WALLPAPER_BUTTON_WIDTH, y, WALLPAPER_BUTTON_WIDTH, BUTTON_SIZE};
}

static void Draw(Window *window, Rect content)
{
  (void)window;
  Rect area = {content.X + PADDING, content.Y + PADDING, content.Width - 2 * PADDING, content.Height - FOOTER_HEIGHT - PADDING};

  if (g_Image.Pixels != NULL)
  {
    // as big as possible, without cutting anything
    Rect image = area;
    if (g_Image.Width * area.Height > g_Image.Height * area.Width)
    {
      image.Height = max(area.Width * g_Image.Height / g_Image.Width, 1);
    }
    else
    {
      image.Width = max(area.Height * g_Image.Width / g_Image.Height, 1);
    }
    image.X += (area.Width - image.Width) / 2;
    image.Y += (area.Height - image.Height) / 2;
    GFX_DrawImage(image, 4, g_Image.Pixels, g_Image.Width, g_Image.Height);
  }
  else
  {
    GFX_DrawTextCentered(area, FONT_NORMAL, UI_MUTED, "This picture can't be shown.");
  }

  CONTROL_DrawSymbolButton(CONTROL_Place(content, GetButton(0)), SYMBOL_LEFT, true);
  CONTROL_DrawSymbolButton(CONTROL_Place(content, GetButton(1)), SYMBOL_RIGHT, true);
  CONTROL_DrawButton(CONTROL_Place(content, GetButton(2)), BUTTON_PRIMARY, "Use as wallpaper");
}

static void OnClick(Window *window, int x, int y)
{
  (void)window;
  if (RECT_Contains(GetButton(0), x, y))
  {
    GoToNeighbor(false);
  }
  else if (RECT_Contains(GetButton(1), x, y))
  {
    GoToNeighbor(true);
  }
  else if (RECT_Contains(GetButton(2), x, y) && g_Image.Pixels != NULL)
  {
    DESKTOP_SetWallpaper(g_Path);
  }
}

static void OnKey(Window *window, int key)
{
  (void)window;
  if (key == KEY_LEFT || key == KEY_RIGHT)
  {
    GoToNeighbor(key == KEY_RIGHT);
  }
}
