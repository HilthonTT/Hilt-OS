#include "video.h"
#include "x86.h"
#include <core/memory.h>

#define DESIRED_BPP 32

#define VBE_END_OF_MODES 0xFFFF
#define VBE_ATTRIBUTE_SUPPORTED 0x01
#define VBE_ATTRIBUTE_GRAPHICS 0x10
#define VBE_ATTRIBUTE_FRAMEBUFFER 0x80
#define VBE_REQUIRED_ATTRIBUTES (VBE_ATTRIBUTE_SUPPORTED | VBE_ATTRIBUTE_GRAPHICS | VBE_ATTRIBUTE_FRAMEBUFFER)
#define VBE_MEMORY_MODEL_DIRECT_COLOR 0x06
#define VBE_SET_MODE_LINEAR_FRAMEBUFFER 0x4000

typedef struct
{
  char VbeSignature[4];     // set to "VBE2" to request the VBE 2.0+ fields; becomes "VESA"
  uint16_t VbeVersion;      // == 0x0300 for VBE 3.0
  uint16_t OemStringPtr[2]; // real mode far pointer
  uint8_t Capabilities[4];
  uint16_t VideoModeOffset; // list of modes, ends with 0xFFFF
  uint16_t VideoModeSegment;
  uint16_t TotalMemory;  // as # of 64KB blocks
  uint8_t _Reserved[236 + 256];
} __attribute__((packed)) VbeInfoBlock;

typedef struct
{
  uint16_t attributes;  // deprecated, only bit 7 should be of interest to you, and it indicates the mode supports a linear frame buffer.
  uint8_t window_a;     // deprecated
  uint8_t window_b;     // deprecated
  uint16_t granularity; // deprecated; used while calculating bank numbers
  uint16_t window_size;
  uint16_t segment_a;
  uint16_t segment_b;
  uint32_t win_func_ptr; // deprecated; used to switch banks from protected mode without returning to real mode
  uint16_t pitch;        // number of bytes per horizontal line
  uint16_t width;        // width in pixels
  uint16_t height;       // height in pixels
  uint8_t w_char;        // unused...
  uint8_t y_char;        // ...
  uint8_t planes;
  uint8_t bpp;   // bits per pixel in this mode
  uint8_t banks; // deprecated; total number of banks in this mode
  uint8_t memory_model;
  uint8_t bank_size; // deprecated; size of a bank, almost always 64 KB but may be 16 KB...
  uint8_t image_pages;
  uint8_t reserved0;

  uint8_t red_mask;
  uint8_t red_position;
  uint8_t green_mask;
  uint8_t green_position;
  uint8_t blue_mask;
  uint8_t blue_position;
  uint8_t reserved_mask;
  uint8_t reserved_position;
  uint8_t direct_color_attributes;

  uint32_t framebuffer; // physical address of the linear frame buffer; write here to draw to the screen
  uint32_t off_screen_mem_off;
  uint16_t off_screen_mem_size; // size of memory in the framebuffer but not being displayed on the screen
  uint8_t reserved1[206];
} __attribute__((packed)) VbeModeInfo;

_Static_assert(sizeof(VbeInfoBlock) == 512, "wrong VbeInfoBlock layout");
_Static_assert(sizeof(VbeModeInfo) == 256, "wrong VbeModeInfo layout");

// The best ones first
static const struct
{
  uint16_t Width, Height;
} g_Sizes[] = {{1280, 800}, {1280, 720}, {1024, 768}};

#define SIZE_COUNT (int)(sizeof(g_Sizes) / sizeof(g_Sizes[0]))

// Position in the list of sizes; SIZE_COUNT if the mode can't be used
static int GetRank(const VbeModeInfo *mode)
{
  int rank = 0;
  if ((mode->attributes & VBE_REQUIRED_ATTRIBUTES) != VBE_REQUIRED_ATTRIBUTES ||
      mode->memory_model != VBE_MEMORY_MODEL_DIRECT_COLOR || mode->bpp != DESIRED_BPP)
  {
    return SIZE_COUNT;
  }
  while (rank < SIZE_COUNT && (mode->width != g_Sizes[rank].Width || mode->height != g_Sizes[rank].Height))
  {
    rank++;
  }
  return rank;
}

void VIDEO_Initialize(FramebufferInfo *framebufferOut)
{
  // static, to keep them off our small stack
  static VbeInfoBlock info;
  static VbeModeInfo modeInfo;

  memset(framebufferOut, 0, sizeof(*framebufferOut));

  memcpy(info.VbeSignature, "VBE2", sizeof(info.VbeSignature));
  if (!x86_Video_GetVbeInfo(&info))
  {
    return;
  }

  int bestRank = SIZE_COUNT;
  uint16_t bestMode = 0;
  const uint16_t *modes = (const uint16_t *)(((uint32_t)info.VideoModeSegment << 4) + info.VideoModeOffset);
  for (; *modes != VBE_END_OF_MODES; modes++)
  {
    if (x86_Video_GetModeInfo(*modes, &modeInfo) && GetRank(&modeInfo) < bestRank)
    {
      bestRank = GetRank(&modeInfo);
      bestMode = *modes;
    }
  }

  uint32_t font = x86_Video_GetFont();
  if (bestRank == SIZE_COUNT || !x86_Video_GetModeInfo(bestMode, &modeInfo) ||
      !x86_Video_SetMode(bestMode | VBE_SET_MODE_LINEAR_FRAMEBUFFER))
  {
    return;
  }
  framebufferOut->Address = modeInfo.framebuffer;
  framebufferOut->Pitch = modeInfo.pitch;
  framebufferOut->Width = modeInfo.width;
  framebufferOut->Height = modeInfo.height;
  framebufferOut->RedPosition = modeInfo.red_position;
  framebufferOut->GreenPosition = modeInfo.green_position;
  framebufferOut->BluePosition = modeInfo.blue_position;
  framebufferOut->FontAddress = font;
}
