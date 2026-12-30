#include "mouse.h"
#include "pit.h"
#include <arch/i686/io.h>
#include <arch/i686/irq.h>
#include <core/arrays.h>
#include <stddef.h>
#include <stdint.h>

#define DATA_PORT 0x60
#define STATUS_PORT 0x64
#define COMMAND_PORT 0x64

#define STATUS_OUTPUT_FULL 0x01
#define STATUS_INPUT_FULL 0x02

// Commands of the controller
#define CONTROLLER_READ_CONFIG 0x20
#define CONTROLLER_WRITE_CONFIG 0x60
#define CONTROLLER_ENABLE_MOUSE 0xA8
#define CONTROLLER_SEND_TO_MOUSE 0xD4

#define CONFIG_MOUSE_INTERRUPT 0x02
#define CONFIG_MOUSE_DISABLED 0x20

// Commands of the mouse
#define MOUSE_GET_ID 0xF2
#define MOUSE_SET_SAMPLE_RATE 0xF3
#define MOUSE_ENABLE 0xF4
#define MOUSE_SET_DEFAULTS 0xF6
#define MOUSE_ACKNOWLEDGE 0xFA
#define MOUSE_ID_WITH_WHEEL 3

// First byte of a packet
#define PACKET_LEFT_BUTTON 0x01
#define PACKET_RIGHT_BUTTON 0x02
#define PACKET_ALWAYS_SET 0x08
#define PACKET_X_NEGATIVE 0x10
#define PACKET_Y_NEGATIVE 0x20
#define PACKET_OVERFLOW 0xC0

#define TRIES 100000
#define PACKET_TIMEOUT 100 // milliseconds
#define QUEUE_SIZE 128

// Ring buffer: the interrupt handler writes, TryRead reads
static MouseEvent g_Queue[QUEUE_SIZE];
static volatile unsigned g_ReadPos = 0;
static volatile unsigned g_WritePos = 0;

static uint8_t g_Packet[4];
static int g_PacketSize = 3;
static int g_Received = 0;
static uint64_t g_LastByteTime = 0;

static bool WaitForStatus(uint8_t mask, uint8_t value)
{
  for (int i = 0; i < TRIES; i++)
  {
    if ((i686_inb(STATUS_PORT) & mask) == value)
    {
      return true;
    }
  }
  return false;
}

static void Write(uint16_t port, uint8_t value)
{
  WaitForStatus(STATUS_INPUT_FULL, 0);
  i686_outb(port, value);
}

// Returns -1 if nothing arrives
static int Read(void)
{
  return WaitForStatus(STATUS_OUTPUT_FULL, STATUS_OUTPUT_FULL) ? i686_inb(DATA_PORT) : -1;
}

static bool SendToMouse(uint8_t value)
{
  Write(COMMAND_PORT, CONTROLLER_SEND_TO_MOUSE);
  Write(DATA_PORT, value);
  return Read() == MOUSE_ACKNOWLEDGE;
}

static void PushPacket(void)
{
  uint8_t flags = g_Packet[0];
  unsigned next = (g_WritePos + 1) % QUEUE_SIZE;

  if ((flags & PACKET_OVERFLOW) || next == g_ReadPos)
  {
    return;
  }

  // the movement has 9 bits, and up is positive
  g_Queue[g_WritePos] = (MouseEvent){
      .DeltaX = g_Packet[1] - ((flags & PACKET_X_NEGATIVE) ? 256 : 0),
      .DeltaY = -(g_Packet[2] - ((flags & PACKET_Y_NEGATIVE) ? 256 : 0)),
      .Wheel = (g_PacketSize == 4) ? (int8_t)g_Packet[3] : 0,
      .LeftButton = (flags & PACKET_LEFT_BUTTON) != 0,
      .RightButton = (flags & PACKET_RIGHT_BUTTON) != 0,
  };
  g_WritePos = next;
}

static void HandleInterrupt(Registers *regs)
{
  (void)regs;
  uint8_t value = i686_inb(DATA_PORT);
  uint64_t now = PIT_GetMilliseconds();

  // if a byte was lost, start again with the next packet
  if (now - g_LastByteTime > PACKET_TIMEOUT)
  {
    g_Received = 0;
  }
  g_LastByteTime = now;
  if (g_Received == 0 && !(value & PACKET_ALWAYS_SET))
  {
    return;
  }

  g_Packet[g_Received++] = value;
  if (g_Received == g_PacketSize)
  {
    g_Received = 0;
    PushPacket();
  }
}

static bool Configure(void)
{
  Write(COMMAND_PORT, CONTROLLER_ENABLE_MOUSE);
  Write(COMMAND_PORT, CONTROLLER_READ_CONFIG);
  int config = Read();
  if (config < 0)
  {
    return false;
  }
  Write(COMMAND_PORT, CONTROLLER_WRITE_CONFIG);
  Write(DATA_PORT, (config | CONFIG_MOUSE_INTERRUPT) & ~CONFIG_MOUSE_DISABLED);

  if (!SendToMouse(MOUSE_SET_DEFAULTS))
  {
    return false;
  }

  // this sequence enables the wheel, if there is one
  static const uint8_t rates[] = {200, 100, 80};
  for (size_t i = 0; i < SIZE(rates); i++)
  {
    SendToMouse(MOUSE_SET_SAMPLE_RATE);
    SendToMouse(rates[i]);
  }
  if (SendToMouse(MOUSE_GET_ID) && Read() == MOUSE_ID_WITH_WHEEL)
  {
    g_PacketSize = 4;
  }

  return SendToMouse(MOUSE_ENABLE);
}

bool MOUSE_Initialize(void)
{
  // the answers must not arrive as keys
  uint32_t flags = i686_DisableInterrupts();
  bool result = Configure();
  i686_RestoreInterrupts(flags);

  if (result)
  {
    i686_IRQ_RegisterHandler(IRQ_MOUSE, HandleInterrupt);
  }
  return result;
}

bool MOUSE_TryRead(MouseEvent *eventOut)
{
  if (g_ReadPos == g_WritePos)
  {
    return false;
  }
  *eventOut = g_Queue[g_ReadPos];
  g_ReadPos = (g_ReadPos + 1) % QUEUE_SIZE;
  return true;
}
