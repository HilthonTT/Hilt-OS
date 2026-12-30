#include "../controls.h"
#include "../desktop.h"
#include "../image.h"
#include "../wallpaper.h"
#include "apps.h"
#include <arch/i686/cpu.h>
#include <core/arrays.h>
#include <core/string.h>
#include <drivers/console/framebuffer.h>
#include <fs/filesystem.h>
#include <mm/memory_map.h>
#include <stddef.h>
#include <stdio.h>
#include <version.h>

#define WIDTH 780
#define HEIGHT 460
#define SIDEBAR_WIDTH 204
#define PADDING 22
#define CARD_HEIGHT 48

#define COLUMNS 3
#define MAX_WALLPAPERS 6
#define PREVIEW_WIDTH 160
#define PREVIEW_HEIGHT 100
#define PREVIEW_GAP 14
#define PREVIEW_ROW_HEIGHT (PREVIEW_HEIGHT + 38)

typedef enum
{
  PAGE_WALLPAPER,
  PAGE_SYSTEM,
  PAGE_STORAGE,
  PAGE_COUNT,
} Page;

static const struct
{
  const char *Label;
  SymbolId Symbol;
  uint32_t Color;
} g_Pages[PAGE_COUNT] = {
    [PAGE_WALLPAPER] = {"Wallpaper", SYMBOL_BRUSH, 0xFFD9447A},
    [PAGE_SYSTEM] = {"System", SYMBOL_COMPUTER, 0xFF8A5BE0},
    [PAGE_STORAGE] = {"Storage", SYMBOL_DISK, 0xFF3FA66A},
};

static Page g_Page = PAGE_WALLPAPER;

typedef struct
{
  char Path[FS_MAX_PATH];
  char Name[FAT_NAME_SIZE];
  Image Preview;
} Wallpaper;

static Wallpaper g_Wallpapers[MAX_WALLPAPERS];
static int g_WallpaperCount = 0;

static void Draw(Window *window, Rect content);
static void DrawSidebar(Window *window, Rect sidebar);
static void OnOpen(Window *window);
static void OnClick(Window *window, int x, int y);
static void OnSidebarClick(Window *window, int x, int y);
static bool OnClose(Window *window);

Window g_SettingsWindow = {
    .Title = "Settings",
    .Heading = "Wallpaper",
    .Frame = {400, 140, WIDTH, HEIGHT},
    .SidebarWidth = SIDEBAR_WIDTH,
    .Draw = Draw,
    .DrawSidebar = DrawSidebar,
    .OnOpen = OnOpen,
    .OnClick = OnClick,
    .OnSidebarClick = OnSidebarClick,
    .OnClose = OnClose,
};

// ---- Wallpapers ----

static bool OnClose(Window *window)
{
  (void)window;
  while (g_WallpaperCount > 0)
  {
    IMAGE_Free(&g_Wallpapers[--g_WallpaperCount].Preview);
  }
  return true;
}

static void OnOpen(Window *window)
{
  (void)window;
  FAT_File directory;
  FAT_DirectoryEntry entry;

  if (!FS_Open(WALLPAPER_DIRECTORY, &directory) || !directory.IsDirectory)
  {
    return;
  }
  while (g_WallpaperCount < MAX_WALLPAPERS && FAT_ReadEntry(&directory, &entry))
  {
    char *name = g_Wallpapers[g_WallpaperCount].Name;
    char *path = g_Wallpapers[g_WallpaperCount].Path;
    FAT_GetEntryName(&entry, name);
    snprintf(path, FS_MAX_PATH, WALLPAPER_DIRECTORY "/%s", name);
    g_WallpaperCount += IMAGE_IsSupported(name) && IMAGE_Load(path, true, &g_Wallpapers[g_WallpaperCount].Preview);
  }

  // by name
  for (int i = 0; i < g_WallpaperCount; i++)
  {
    for (int j = i + 1; j < g_WallpaperCount; j++)
    {
      if (strcmp(g_Wallpapers[j].Name, g_Wallpapers[i].Name) < 0)
      {
        static Wallpaper other; // too big for the stack
        other = g_Wallpapers[i];
        g_Wallpapers[i] = g_Wallpapers[j];
        g_Wallpapers[j] = other;
      }
    }
  }
}

static Rect GetPreview(int index)
{
  return (Rect){PADDING + index % COLUMNS * (PREVIEW_WIDTH + PREVIEW_GAP), 6 + index / COLUMNS * PREVIEW_ROW_HEIGHT,
                PREVIEW_WIDTH, PREVIEW_HEIGHT};
}

static void DrawWallpapers(Rect content)
{
  for (int i = 0; i < g_WallpaperCount; i++)
  {
    const Image *preview = &g_Wallpapers[i].Preview;
    Rect rect = CONTROL_Place(content, GetPreview(i));
    bool isSelected = strcmp(g_Wallpapers[i].Path, DESKTOP_GetWallpaper()) == 0;
    char label[FAT_NAME_SIZE];

    strcpy(label, g_Wallpapers[i].Name);
    *strrchr(label, '.') = '\0';
    if (label[0] >= 'a' && label[0] <= 'z')
    {
      label[0] += 'A' - 'a';
    }

    if (isSelected)
    {
      GFX_FillRounded(RECT_Grow(rect, 3), 15, UI_ACCENT);
    }
    GFX_DrawImage(rect, 12, preview->Pixels, preview->Width, preview->Height);
    GFX_DrawTextCentered((Rect){rect.X, rect.Y + PREVIEW_HEIGHT + 8, PREVIEW_WIDTH, 18}, FONT_NORMAL,
                         isSelected ? UI_STRONG : UI_MUTED, label);
  }

  int rows = (g_WallpaperCount + COLUMNS - 1) / COLUMNS;
  Rect help = {content.X + PADDING, content.Y + 14 + rows * PREVIEW_ROW_HEIGHT, content.Width - 2 * PADDING, 64};
  CONTROL_DrawCard(help, true, true);
  GFX_DrawText(help.X + 18, help.Y + 13, FONT_BOLD, UI_STRONG, "Your own pictures");
  GFX_DrawText(help.X + 18, help.Y + 35, FONT_SMALL, UI_MUTED, "JPEG files in " WALLPAPER_DIRECTORY " appear here too.");
}

// ---- Information ----

typedef struct
{
  const char *Label;
  char Value[64];
} Row;

static void DrawRows(Rect content, const Row *rows, int count)
{
  for (int i = 0; i < count; i++)
  {
    Rect card = {content.X + PADDING, content.Y + 6 + i * (CARD_HEIGHT + 3), content.Width - 2 * PADDING, CARD_HEIGHT};
    int textY = card.Y + (CARD_HEIGHT - FONT_GetLineHeight(FONT_NORMAL)) / 2;
    CONTROL_DrawCard(card, i == 0, i == count - 1);
    GFX_DrawText(card.X + 18, textY, FONT_BOLD, UI_STRONG, rows[i].Label);
    GFX_DrawTextRight(card.X + card.Width - 18, textY, FONT_NORMAL, UI_MUTED, rows[i].Value);
  }
}

static void DrawSystem(Rect content)
{
  const FramebufferInfo *screen = FRAMEBUFFER_GetInfo();
  Row rows[] = {{"Version", OS_NAME " " OS_VERSION}, {"Processor", ""}, {"Memory", ""}, {"Screen", ""}};
  CPU_GetName(rows[1].Value);
  snprintf(rows[2].Value, sizeof(rows[2].Value), "%llu MB", (MEMORY_GetUsableSize() + 0xFFFFF) >> 20);
  snprintf(rows[3].Value, sizeof(rows[3].Value), "%lu x %lu", (unsigned long)screen->Width, (unsigned long)screen->Height);
  DrawRows(content, rows, SIZE(rows));
}

static void DrawStorage(Rect content)
{
  const FAT_Volume *volume = FS_GetVolume();
  bool isPersistent = FS_IsPersistent();
  Row rows[] = {{"Place", ""}, {"Size", ""}, {"File system", ""}, {"When you turn it off", ""}};
  strcpy(rows[0].Value, isPersistent ? "Hard disk" : "Memory");
  snprintf(rows[1].Value, sizeof(rows[1].Value), "%lu KB", volume->TotalSectors / (1024 / FAT_SECTOR_SIZE));
  snprintf(rows[2].Value, sizeof(rows[2].Value), "FAT%d", volume->Type);
  strcpy(rows[3].Value, isPersistent ? "Files are kept" : "Changes are lost");
  DrawRows(content, rows, SIZE(rows));
}

static void Draw(Window *window, Rect content)
{
  static void (*const functions[PAGE_COUNT])(Rect content) = {
      [PAGE_WALLPAPER] = DrawWallpapers, [PAGE_SYSTEM] = DrawSystem, [PAGE_STORAGE] = DrawStorage};
  (void)window;
  functions[g_Page](content);
}

static void DrawSidebar(Window *window, Rect sidebar)
{
  (void)window;
  for (int i = 0; i < PAGE_COUNT; i++)
  {
    CONTROL_DrawSidebarItem(sidebar, i, g_Pages[i].Symbol, g_Pages[i].Color, g_Pages[i].Label, i == (int)g_Page);
  }
}

static void OnSidebarClick(Window *window, int x, int y)
{
  (void)window;
  int index = CONTROL_FindSidebarItem(SIDEBAR_WIDTH, x, y);
  if (index >= 0 && index < PAGE_COUNT)
  {
    g_Page = index;
    g_SettingsWindow.Heading = g_Pages[index].Label;
    WINDOW_Invalidate(&g_SettingsWindow);
  }
}

static void OnClick(Window *window, int x, int y)
{
  (void)window;
  for (int i = 0; g_Page == PAGE_WALLPAPER && i < g_WallpaperCount; i++)
  {
    if (RECT_Contains(GetPreview(i), x, y) && strcmp(g_Wallpapers[i].Path, DESKTOP_GetWallpaper()) != 0)
    {
      DESKTOP_SetWallpaper(g_Wallpapers[i].Path);
    }
  }
}
