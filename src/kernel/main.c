#include <arch/i686/io.h>
#include <boot/bootparams.h>
#include <drivers/console/console.h>
#include <drivers/console/framebuffer.h>
#include <drivers/console/vga_text.h>
#include <drivers/keyboard.h>
#include <drivers/pit.h>
#include <drivers/serial.h>
#include <fs/filesystem.h>
#include <hal/hal.h>
#include <mm/memory_map.h>
#include <shell/shell.h>
#include <stdio.h>

static BootParams g_BootParams;

static void __attribute__((noreturn)) Fail(const char *message)
{
  printf("%s\nKERNEL PANIC!\n", message);
  i686_Panic();
}

static void InitializeConsole(void)
{
  FRAMEBUFFER_Initialize(&g_BootParams.Framebuffer);

  const ConsoleDriver *driver = FRAMEBUFFER_GetDriver();
  if (driver == NULL)
  {
    driver = VGATEXT_GetDriver();
  }

  if (!CONSOLE_Initialize(driver))
  {
    Fail("Not enough memory for the console!");
  }
}

static void PrintBanner(void)
{
  cprintf(CONSOLE_COLOR(COLOR_LIGHT_CYAN, COLOR_BLACK),
          "\n"
          "  _  _               _         _          ___  ___\n"
          " | \\| |__ _ _ _  ___| |__ _  _| |_ ___   / _ \\/ __|\n"
          " | .` / _` | ' \\/ _ \\ '_ \\ || |  _/ -_) | (_) \\__ \\\n"
          " |_|\\_\\__,_|_||_\\___/_.__/\\_, |\\__\\___|  \\___/|___/\n"
          "                          |__/\n"
          "\n");
}

// called from arch/i686/entry.asm
void __attribute__((cdecl, noreturn)) KernelMain(const BootParams *bootParams)
{
  SERIAL_Initialize();

  // the original is in memory which belongs to the bootloader
  g_BootParams = *bootParams;
  if (g_BootParams.Magic != BOOT_MAGIC)
  {
    Fail("Invalid boot parameters!");
  }

  // the console needs memory, and everything else needs the console
  if (!MEMORY_Initialize(&g_BootParams))
  {
    Fail("Not enough memory!");
  }
  InitializeConsole();
  PrintBanner();

  HAL_Initialize();
  PIT_Initialize();
  KEYBOARD_Initialize();

  if (!FS_Initialize(g_BootParams.RamdiskAddress, g_BootParams.RamdiskSize))
  {
    Fail("Failed to mount the ramdisk!");
  }

  printf("Booted from drive %02lxh, %llu KB of memory, %u KB ramdisk.\n",
         (unsigned long)g_BootParams.BootDrive,
         MEMORY_GetUsableSize() / 1024,
         (unsigned)(g_BootParams.RamdiskSize / 1024));
  printf("Type 'help' for a list of commands.\n\n");

  SHELL_Run();
}
