#include "keyboard.h"
#include <arch/i686/io.h>
#include <arch/i686/irq.h>
#include <core/arrays.h>
#include <core/ctype.h>
#include <process/thread.h>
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
#define SCANCODE_F2 0x3C
#define SCANCODE_ALT 0x38
#define SCANCODE_LEFT_SUPER 0x5B  // these are extended
#define SCANCODE_RIGHT_SUPER 0x5C

#define QUEUE_SIZE 256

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

// Ring buffer, so the interrupt handler can write while something else reads
typedef struct
{
  uint16_t Keys[QUEUE_SIZE];
  unsigned ReadPos;
  unsigned WritePos;
} KeyQueue;

static volatile KeyQueue g_ConsoleQueue;
static volatile KeyQueue g_DesktopQueue;
static volatile bool g_HasDesktop = false;

static volatile bool g_Interrupted = false;

static bool g_Extended = false;
static bool g_Shift = false;
static bool g_Ctrl = false;
static bool g_CapsLock = false;
static bool g_Alt = false;
static bool g_Super = false;
static bool g_UsedCommand = false; // was another key pressed together with Alt or Super?

static void Push(volatile KeyQueue *queue, int key)
{
  unsigned next = (queue->WritePos + 1) % QUEUE_SIZE;

  // drop the key if the queue is full
  if (key != KEY_NONE && next != queue->ReadPos)
  {
    queue->Keys[queue->WritePos] = key;
    queue->WritePos = next;
  }
}

static int Pop(volatile KeyQueue *queue)
{
  if (queue->ReadPos == queue->WritePos)
  {
    return KEY_NONE;
  }

  int key = queue->Keys[queue->ReadPos];
  queue->ReadPos = (queue->ReadPos + 1) % QUEUE_SIZE;
  return key;
}

void KEYBOARD_SendToConsole(int key)
{
  uint32_t flags = i686_DisableInterrupts();
  if (key == KEY_CTRL('c'))
  {
    g_Interrupted = true; // even if the queue is full
  }
  Push(&g_ConsoleQueue, key);
  i686_RestoreInterrupts(flags);
}

void KEYBOARD_SetDesktop(bool hasDesktop)
{
  g_HasDesktop = hasDesktop;
}

int KEYBOARD_TryReadDesktopKey(void)
{
  return Pop(&g_DesktopQueue);
}

static void KEYBOARD_PushKey(int key)
{
  if (g_HasDesktop)
  {
    if ((g_Alt || g_Super) && key != KEY_NONE)
    {
      g_UsedCommand = true;
      key |= KEY_COMMAND;
    }
    Push(&g_DesktopQueue, key);
  }
  else if (key < KEY_PRINT_SCREEN)
  {
    KEYBOARD_SendToConsole(key);
  }
}

// Alt and Super do the same, because some virtual machines keep one of them for the host
static void KEYBOARD_UpdateCommand(bool *key, bool pressed)
{
  bool wasPressed = *key;
  *key = pressed;
  if (!g_HasDesktop || wasPressed == pressed || g_Alt || g_Super)
  {
    if (pressed && !wasPressed)
    {
      g_UsedCommand = false;
    }
    return;
  }

  // the last one was released
  if (g_UsedCommand)
  {
    Push(&g_DesktopQueue, KEY_COMMAND_RELEASED);
  }
  else if (key == &g_Super)
  {
    Push(&g_DesktopQueue, KEY_SUPER);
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
  case 0x37:
    return KEY_PRINT_SCREEN;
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
  if (scancode == SCANCODE_F2)
  {
    return KEY_F2;
  }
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
  else if (scancode == SCANCODE_ALT) // here too
  {
    KEYBOARD_UpdateCommand(&g_Alt, pressed);
  }
  else if (extended && (scancode == SCANCODE_LEFT_SUPER || scancode == SCANCODE_RIGHT_SUPER))
  {
    KEYBOARD_UpdateCommand(&g_Super, pressed);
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

bool KEYBOARD_IsInterrupted(void)
{
  return g_Interrupted;
}

void KEYBOARD_Flush(void)
{
  uint32_t flags = i686_DisableInterrupts();
  g_ConsoleQueue.ReadPos = g_ConsoleQueue.WritePos;
  g_Interrupted = false;
  i686_RestoreInterrupts(flags);
}

void KEYBOARD_ClearInterrupted(void)
{
  g_Interrupted = false;
}

int KEYBOARD_TryReadKey(void)
{
  return Pop(&g_ConsoleQueue);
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
    THREAD_Wait();
    i686_EnableInterrupts();
  }
}
