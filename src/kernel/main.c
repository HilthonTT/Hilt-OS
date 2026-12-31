#include <arch/i686/io.h>
#include <boot/bootparams.h>
#include <desktop/desktop.h>
#include <drivers/acpi.h>
#include <drivers/console/console.h>
#include <drivers/console/framebuffer.h>
#include <drivers/console/vga_text.h>
#include <drivers/keyboard.h>
#include <drivers/pci.h>
#include <drivers/pit.h>
#include <drivers/serial.h>
#include <fs/filesystem.h>
#include <hal/hal.h>
#include <mm/memory_map.h>
#include <process/syscall.h>
#include <shell/shell.h>
#include <shell/statusbar.h>
#include <stdio.h>
#include <version.h>

#define BIOS_HARD_DISK 0x80 // set in the drive number

static BootParams g_BootParams;

static void __attribute__((noreturn)) Fail(const char *message)
{
  eprintf("KERNEL PANIC: %s\n", message);
  i686_Panic();
}

static void InitializeConsole(void)
{
  FRAMEBUFFER_Initialize(&g_BootParams.Framebuffer);

  const ConsoleDriver *driver = FRAMEBUFFER_GetDriver();
  if (driver == NULL)
  {
    VGATEXT_Initialize();
    driver = VGATEXT_GetDriver();
  }

  if (!CONSOLE_Initialize(driver))
  {
    Fail("Not enough memory for the console!");
  }
}

static void PrintBanner(void)
{
  // drawn with the block characters of code page 437: full, upper half
  static const char *const logo[] = {
      "\xDB \xDB \xDB \xDB   \xDF\xDB\xDF",
      "\xDB\xDF\xDB \xDB \xDB    \xDB ",
      "\xDF \xDF \xDF \xDF\xDF\xDF  \xDF ",
  };

  printf("\n");
  cprintf(COLOR_ACCENT, "%s", logo[0]);
  cprintf(COLOR_STRONG, "    " OS_NAME " " OS_VERSION "\n");

  cprintf(COLOR_ACCENT, "%s", logo[1]);
  cprintf(COLOR_MUTED, "    %llu MB of memory, started from the %s\n",
          (MEMORY_GetUsableSize() + 0xFFFFF) >> 20,
          (g_BootParams.BootDrive & BIOS_HARD_DISK) ? "hard disk" : "floppy disk");

  cprintf(COLOR_ACCENT, "%s", logo[2]);
  cprintf(COLOR_MUTED, "    Type ");
  printf("help");
  cprintf(COLOR_MUTED, " for a list of commands\n\n");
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
  dprintf(OS_NAME " " OS_VERSION " with %llu KB of memory.\n", MEMORY_GetUsableSize() / 1024);

  HAL_Initialize();
  PIT_Initialize();
  KEYBOARD_Initialize();
  ACPI_Initialize();
  PCI_Initialize();

  if (!FS_MountRamdisk(g_BootParams.RamdiskAddress, g_BootParams.RamdiskSize))
  {
    Fail("Failed to mount the ramdisk!");
  }
  if (g_BootParams.BootDrive & BIOS_HARD_DISK)
  {
    FS_MountDisk(); // if it fails, we continue with the ramdisk
  }
  dprintf("The files are %s, in FAT%d.\n", FS_IsPersistent() ? "on the hard disk" : "in memory",
          FS_GetVolume()->Type);

  SYSCALL_Initialize();
  DESKTOP_Start();
  dprintf("The screen is %s, %s the desktop.\n", CONSOLE_GetDriver()->Name,
          DESKTOP_IsRunning() ? "with" : "without");

  STATUSBAR_Update();
  PrintBanner();
  SHELL_Run();
}
