#include "keyboard.h"
#include <arch/i686/io.h>
#include <arch/i686/irq.h>
#include <core/arrays.h>
#include <core/ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KBD_DATA_PORT 0x60
#define KBD_STATUS_PORT 0x64
#define KBD_STATUS_OUTPUT_FULL 0x01

// Scancode set 1
#define SCANCODE_EXTENDED 0xE0
#define SCANCODE_RELEASED 0x80
#define SCANCODE_CTRL 0x1D
#define SCANCODE_LEFT_SHIFT 0x2A
#define SCANCODE_RIGHT_SHIFT 0x36
#define SCANCODE_CAPS_LOCK 0x3A

#define BUFFER_SIZE 64

static const char g_Keymap[] =
    "\0\x1b"
    "1234567890-=\b\t"
    "qwertyuiop[]\n\0"
    "asdfghjkl;'`\0\\"
    "zxcvbnm,./\0*\0 "
    "\0\0\0\0\0\0\0\0\0\0\0\0\0" // caps lock, F1 - F10, num lock, scroll lock
    "789-456+1230.";             // keypad

static const char g_KeymapShift[] =
    "\0\x1b"
    "!@#$%^&*()_+\b\t"
    "QWERTYUIOP{}\n\0"
    "ASDFGHJKL:\"~\0|"
    "ZXCVBNM<>?\0*\0 "
    "\0\0\0\0\0\0\0\0\0\0\0\0\0"
    "789-456+1230.";

_Static_assert(sizeof(g_Keymap) == sizeof(g_KeymapShift), "the keymaps must have the same keys");
_Static_assert(sizeof(g_Keymap) == 0x53 + 2, "the last key of the keymaps must be 0x53");

// Ring buffer: the interrupt handler writes, ReadKey reads
static volatile uint16_t g_Buffer[BUFFER_SIZE];
static volatile unsigned g_ReadPos = 0;
static volatile unsigned g_WritePos = 0;

static bool g_Extended = false;
static bool g_Shift = false;
static bool g_Ctrl = false;
static bool g_CapsLock = false;

static void KEYBOARD_PushKey(int key)
{
  unsigned next = (g_WritePos + 1) % BUFFER_SIZE;

  // drop the key if the buffer is full
  if (key != KEY_NONE && next != g_ReadPos)
  {
    g_Buffer[g_WritePos] = key;
    g_WritePos = next;
  }
}

static int KEYBOARD_TranslateExtended(uint8_t scancode)
{
  switch (scancode)
  {
  case 0x1C:
    return '\n'; // keypad
  case 0x35:
    return '/'; // keypad
  case 0x47:
    return KEY_HOME;
  case 0x48:
    return KEY_UP;
  case 0x49:
    return KEY_PAGE_UP;
  case 0x4B:
    return KEY_LEFT;
  case 0x4D:
    return KEY_RIGHT;
  case 0x4F:
    return KEY_END;
  case 0x50:
    return KEY_DOWN;
  case 0x51:
    return KEY_PAGE_DOWN;
  case 0x53:
    return KEY_DELETE;
  default:
    return KEY_NONE;
  }
}

static int KEYBOARD_Translate(uint8_t scancode)
{
  if (scancode >= SIZE(g_Keymap) - 1)
  {
    return KEY_NONE;
  }

  char key = g_Keymap[scancode];

  if (isalpha(key))
  {
    if (g_Ctrl)
    {
      return KEY_CTRL(key);
    }
    return (g_Shift != g_CapsLock) ? toupper(key) : key;
  }

  return g_Shift ? g_KeymapShift[scancode] : key;
}

static void KEYBOARD_HandleInterrupt(Registers *regs)
{
  (void)regs;
  uint8_t scancode = i686_inb(KBD_DATA_PORT);

  if (scancode == SCANCODE_EXTENDED)
  {
    g_Extended = true; // the next scancode is the actual key
    return;
  }

  bool extended = g_Extended;
  bool pressed = !(scancode & SCANCODE_RELEASED);
  scancode &= ~SCANCODE_RELEASED;
  g_Extended = false;

  if (scancode == SCANCODE_CTRL) // the right one is extended
  {
    g_Ctrl = pressed;
  }
  else if (extended)
  {
    if (pressed)
    {
      KEYBOARD_PushKey(KEYBOARD_TranslateExtended(scancode));
    }
  }
  else if (scancode == SCANCODE_LEFT_SHIFT || scancode == SCANCODE_RIGHT_SHIFT)
  {
    g_Shift = pressed;
  }
  else if (pressed)
  {
    if (scancode == SCANCODE_CAPS_LOCK)
    {
      g_CapsLock = !g_CapsLock;
    }
    else
    {
      KEYBOARD_PushKey(KEYBOARD_Translate(scancode));
    }
  }
}

void KEYBOARD_Initialize(void)
{
  i686_IRQ_RegisterHandler(IRQ_KEYBOARD, KEYBOARD_HandleInterrupt);

  // The controller doesn't send new interrupts until its buffer is empty. It may
  // contain a key which was pressed while booting.
  uint32_t flags = i686_DisableInterrupts();
  while (i686_inb(KBD_STATUS_PORT) & KBD_STATUS_OUTPUT_FULL)
  {
    i686_inb(KBD_DATA_PORT);
  }
  i686_RestoreInterrupts(flags);
}

int KEYBOARD_TryReadKey(void)
{
  if (g_ReadPos == g_WritePos)
  {
    return KEY_NONE;
  }

  int key = g_Buffer[g_ReadPos];
  g_ReadPos = (g_ReadPos + 1) % BUFFER_SIZE;
  return key;
}

int KEYBOARD_ReadKey(void (*onIdle)(void))
{
  for (;;)
  {
    if (onIdle != NULL)
    {
      onIdle();
    }

    i686_DisableInterrupts();
    int key = KEYBOARD_TryReadKey();
    if (key != KEY_NONE)
    {
      i686_EnableInterrupts();
      return key;
    }
    i686_WaitForInterrupt(); // also enables them
  }
}
