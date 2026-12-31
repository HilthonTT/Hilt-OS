#include "../controls.h"
#include "../desktop.h"
#include "../image.h"
#include "../themes.h"
#include "../wallpaper.h"
#include "apps.h"
#include <arch/i686/cpu.h>
#include <core/arrays.h>
#include <core/string.h>
#include <drivers/console/framebuffer.h>
#include <fs/filesystem.h>
#include <mm/heap.h>
#include <mm/memory_map.h>
#include <stddef.h>
#include <stdio.h>
#include <version.h>

#define WIDTH 780
#define HEIGHT 540
#define SIDEBAR_WIDTH 204
#define PADDING 22
#define CARD_HEIGHT 44
#define THEMES_Y 46
#define THEME_HEIGHT 72
#define WALLPAPERS_Y 174

#define COLUMNS 3
#define MAX_WALLPAPERS 6
#define PREVIEW_WIDTH 160
#define PREVIEW_HEIGHT 100
#define PREVIEW_GAP 14
#define PREVIEW_ROW_HEIGHT (PREVIEW_HEIGHT + 38)

typedef enum
{
  PAGE_LOOK,
  PAGE_KEYS,
  PAGE_SYSTEM,
  PAGE_STORAGE,
  PAGE_COUNT,
} Page;

static const struct
{
  const char *Label;
  SymbolId Symbol;
} g_Pages[PAGE_COUNT] = {
    [PAGE_LOOK] = {"Personalization", SYMBOL_THEME},
    [PAGE_KEYS] = {"Shortcuts", SYMBOL_KEYBOARD},
    [PAGE_SYSTEM] = {"System", SYMBOL_COMPUTER},
    [PAGE_STORAGE] = {"Storage", SYMBOL_DISK},
};

static Page g_Page = PAGE_LOOK;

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
    .Heading = "Personalization",
    .Frame = {0, 0, WIDTH, HEIGHT},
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

static void AddWaves(void)
{
  Wallpaper *waves = &g_Wallpapers[0];
  strcpy(waves->Path, WALLPAPER_WAVES);
  strcpy(waves->Name, "Waves");
  waves->Preview = (Image){kmalloc(PREVIEW_WIDTH * PREVIEW_HEIGHT * sizeof(uint32_t)), PREVIEW_WIDTH, PREVIEW_HEIGHT};
  if (waves->Preview.Pixels != NULL)
  {
    WALLPAPER_DrawWaves(&g_Themes[DESKTOP_GetTheme()], waves->Preview.Pixels, PREVIEW_WIDTH, PREVIEW_HEIGHT);
    g_WallpaperCount = 1;
  }
}

static void OnOpen(Window *window)
{
  (void)window;
  FAT_File directory;
  AddWaves();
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

  // by name, after the waves
  for (int i = 1; i < g_WallpaperCount; i++)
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
  return (Rect){PADDING + index % COLUMNS * (PREVIEW_WIDTH + PREVIEW_GAP), WALLPAPERS_Y + index / COLUMNS * PREVIEW_ROW_HEIGHT,
                PREVIEW_WIDTH, PREVIEW_HEIGHT};
}

static void DrawWallpapers(Rect content)
{
  GFX_DrawText(content.X + PADDING, content.Y + WALLPAPERS_Y - 28, FONT_BOLD, UI_STRONG, "Wallpaper");
  GFX_DrawTextRight(content.X + content.Width - PADDING, content.Y + WALLPAPERS_Y - 27, FONT_SMALL, UI_MUTED,
                    "JPEG and BMP files in " WALLPAPER_DIRECTORY " appear here too");
  for (int i = 0; i < g_WallpaperCount; i++)
  {
    const Image *preview = &g_Wallpapers[i].Preview;
    Rect rect = CONTROL_Place(content, GetPreview(i));
    bool isSelected = strcmp(g_Wallpapers[i].Path, DESKTOP_GetWallpaper()) == 0;
    char label[FAT_NAME_SIZE];

    strcpy(label, g_Wallpapers[i].Name);
    char *extension = strrchr(label, '.');
    if (extension != NULL)
    {
      *extension = '\0';
    }
    if (label[0] >= 'a' && label[0] <= 'z')
    {
      label[0] += 'A' - 'a';
    }

    if (isSelected)
    {
      GFX_FillRounded(RECT_Grow(rect, 4), 10, UI_ACCENT);
      GFX_FillRounded(RECT_Grow(rect, 2), 8, UI_PLATE);
    }
    GFX_DrawImage(rect, 6, preview->Pixels, preview->Width, preview->Height);
    GFX_DrawTextCentered((Rect){rect.X, rect.Y + PREVIEW_HEIGHT + 8, PREVIEW_WIDTH, 18}, FONT_NORMAL,
                         isSelected ? UI_STRONG : UI_MUTED, label);
  }
}

// ---- Themes ----

static Rect GetTheme(int index)
{
  return (Rect){PADDING + index * (PREVIEW_WIDTH + PREVIEW_GAP), THEMES_Y, PREVIEW_WIDTH, THEME_HEIGHT};
}

static void DrawThemes(Rect content)
{
  GFX_DrawText(content.X + PADDING, content.Y + THEMES_Y - 28, FONT_BOLD, UI_STRONG, "Theme");
  for (int i = 0; i < THEME_COUNT; i++)
  {
    const Style *style = &g_Themes[i].Style;
    Rect rect = CONTROL_Place(content, GetTheme(i));
    if (i == DESKTOP_GetTheme())
    {
      GFX_FillRounded(RECT_Grow(rect, 4), 10, UI_ACCENT);
      GFX_FillRounded(RECT_Grow(rect, 2), 8, UI_PLATE);
    }
    GFX_FillRounded(rect, 6, style->Plate);
    GFX_DrawOutline(rect, CORNERS_All(6), 0x60808088);
    GFX_DrawText(rect.X + 14, rect.Y + 12, FONT_BOLD, style->Strong, g_Themes[i].Name);
    GFX_FillRounded((Rect){rect.X + 14, rect.Y + 44, 44, 14}, 4, style->Accent);
    GFX_FillRounded((Rect){rect.X + 64, rect.Y + 44, 30, 14}, 4, style->Muted);
    GFX_FillRounded((Rect){rect.X + 100, rect.Y + 44, 30, 14}, 4, style->CardActive);
  }
}

static void DrawLook(Rect content)
{
  DrawThemes(content);
  DrawWallpapers(content);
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
    Rect card = {content.X + PADDING, content.Y + 20 + i * (CARD_HEIGHT + 3), content.Width - 2 * PADDING, CARD_HEIGHT};
    int textY = card.Y + (CARD_HEIGHT - FONT_GetLineHeight(FONT_NORMAL)) / 2;
    CONTROL_DrawCard(card, i == 0, i == count - 1);
    GFX_DrawText(card.X + 18, textY, FONT_BOLD, UI_STRONG, rows[i].Label);
    GFX_DrawTextRight(card.X + card.Width - 18, textY, FONT_NORMAL, UI_MUTED, rows[i].Value);
  }
}

// They are handled in ../desktop.c
static void DrawKeys(Rect content)
{
  static const Row rows[] = {
      {"Start menu", "Super, or Alt + Space"},
      {"Next window", "Alt + Tab"},
      {"Left or right half", "Alt + Left, Right"},
      {"Maximize", "Alt + Up"},
      {"Restore, minimize", "Alt + Down"},
      {"Tile the windows", "Alt + T"},
      {"Close the window", "Alt + Q"},
      {"Go to a workspace", "Alt + 1 to 4"},
      {"Move the window there", "Alt + Shift + 1 to 4"},
      {"Screenshot", "Print Screen"},
  };
  DrawRows(content, rows, SIZE(rows));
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
  uint32_t freeSpace, total;
  Row rows[] = {{"Place", ""}, {"Size", ""}, {"Free", "Unknown"}, {"File system", ""}, {"When you turn it off", ""}};
  strcpy(rows[0].Value, isPersistent ? "Hard disk" : "Memory");
  snprintf(rows[1].Value, sizeof(rows[1].Value), "%lu KB", volume->TotalSectors / (1024 / FAT_SECTOR_SIZE));
  if (FS_GetSpace(&freeSpace, &total))
  {
    snprintf(rows[2].Value, sizeof(rows[2].Value), "%lu KB", freeSpace);
  }
  snprintf(rows[3].Value, sizeof(rows[3].Value), "FAT%d", volume->Type);
  strcpy(rows[4].Value, isPersistent ? "Files are kept" : "Changes are lost");
  DrawRows(content, rows, SIZE(rows));
}

static void Draw(Window *window, Rect content)
{
  static void (*const functions[PAGE_COUNT])(Rect content) = {
      [PAGE_LOOK] = DrawLook, [PAGE_KEYS] = DrawKeys, [PAGE_SYSTEM] = DrawSystem, [PAGE_STORAGE] = DrawStorage};
  (void)window;
  functions[g_Page](content);
}

static void DrawSidebar(Window *window, Rect sidebar)
{
  (void)window;
  for (int i = 0; i < PAGE_COUNT; i++)
  {
    CONTROL_DrawSidebarItem(sidebar, i, g_Pages[i].Symbol, g_Pages[i].Label, i == (int)g_Page);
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
  for (int i = 0; g_Page == PAGE_LOOK && i < THEME_COUNT; i++)
  {
    if (RECT_Contains(GetTheme(i), x, y) && i != DESKTOP_GetTheme())
    {
      DESKTOP_SetTheme(i);
      if (g_WallpaperCount > 0 && strcmp(g_Wallpapers[0].Path, WALLPAPER_WAVES) == 0) // without memory it isn't there
      {
        WALLPAPER_DrawWaves(&g_Themes[i], g_Wallpapers[0].Preview.Pixels, PREVIEW_WIDTH, PREVIEW_HEIGHT);
      }
    }
  }
  for (int i = 0; g_Page == PAGE_LOOK && i < g_WallpaperCount; i++)
  {
    if (RECT_Contains(GetPreview(i), x, y) && strcmp(g_Wallpapers[i].Path, DESKTOP_GetWallpaper()) != 0)
    {
      DESKTOP_SetWallpaper(g_Wallpapers[i].Path);
    }
  }
}
