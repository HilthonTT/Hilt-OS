// Tests for the parts of the kernel which don't depend on the hardware. They run
// on the host.

#define _GNU_SOURCE // for open_memstream

#include <core/date.h>
#include <core/format.h>
#include <core/minmax.h>
#include <desktop/bmp.h>
#include <desktop/jpeg.h>
#include <drivers/ata.h>
#include <drivers/rtc.h>
#include <fs/filesystem.h>
#include <log.h>
#include <mm/heap.h>
#include <process/elf.h>
#include <shell/calculator.h>

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_Failures = 0;

#define CHECK(condition)                                                \
  do                                                                    \
  {                                                                     \
    if (!(condition))                                                   \
    {                                                                   \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);   \
      g_Failures++;                                                     \
    }                                                                   \
  } while (0)

// There are no disks on the host: the driver is tested in QEMU
bool ATA_FindPartition(const char label[ATA_LABEL_SIZE], ATA_Partition *partitionOut)
{
  (void)label, (void)partitionOut;
  return false;
}

bool ATA_Read(const ATA_Partition *partition, uint32_t lba, uint32_t count, void *dataOut)
{
  (void)partition, (void)lba, (void)count, (void)dataOut;
  return false;
}

bool ATA_Write(const ATA_Partition *partition, uint32_t lba, uint32_t count, const void *data)
{
  (void)partition, (void)lba, (void)count, (void)data;
  return false;
}

bool ATA_Flush(const ATA_Partition *partition)
{
  (void)partition;
  return false;
}

// The clock is only used by the kernel
DateTime RTC_GetDateTime(void)
{
  return (DateTime){.Year = 2000, .Month = 1, .Day = 1};
}

uint64_t PIT_GetMilliseconds(void)
{
  return 12345;
}

void SERIAL_PutChar(char c)
{
  (void)c;
}

typedef struct
{
  char Text[256];
  size_t Length;
} Output;

static void AppendChar(char c, void *context)
{
  Output *output = (Output *)context;
  output->Text[output->Length++] = c;
}

// Compares the result with the one of the standard library
static void __attribute__((format(printf, 1, 2))) CheckFormat(const char *fmt, ...)
{
  Output actual = {0};
  char expected[256];
  va_list args;

  va_start(args, fmt);
  vsnprintf(expected, sizeof(expected), fmt, args);
  va_end(args);

  va_start(args, fmt);
  FormatV(AppendChar, &actual, fmt, args);
  va_end(args);

  if (strcmp(actual.Text, expected) != 0)
  {
    fprintf(stderr, "format \"%s\": expected \"%s\", got \"%s\"\n", fmt, expected, actual.Text);
    g_Failures++;
  }
}

static void TestFormat(void)
{
  CheckFormat("plain text, 100%%");
  CheckFormat("%c%s%c", '[', "text", ']');
  CheckFormat("%d %s %c %d", 1, "after a number", 'x', 2);
  CheckFormat("%d %i %d %d", 0, -1, INT_MAX, INT_MIN);
  CheckFormat("%u %x %X %o", UINT_MAX, 0xBEEFu, 0xBEEFu, 0755u);
  CheckFormat("%hd %hu %hhd %hhu", (short)-5, (unsigned short)65535, (signed char)-5, (unsigned char)255);
  CheckFormat("%ld %lu", LONG_MIN, ULONG_MAX);
  CheckFormat("%lld %lld %llu %llo", LLONG_MIN, LLONG_MAX, ULLONG_MAX, ULLONG_MAX);
  CheckFormat("[%5d] [%-5d] [%05d] [%2d]", 42, 42, 42, 12345);
  CheckFormat("[%5d] [%-5d] [%05d]", -42, -42, -42);
  CheckFormat("[%8s] [%-8s] [%2s] [%3c]", "abc", "abc", "abc", 'x');
  CheckFormat("[%08x] [%-8x] [%040d]", 0xABCu, 0xABCu, 7);
}

static void CheckPath(const char *directory, const char *path, const char *expected)
{
  char resolved[FS_MAX_PATH];
  if (!FS_ResolvePath(directory, path, resolved) || strcmp(resolved, expected) != 0)
  {
    fprintf(stderr, "path \"%s\" in \"%s\": expected \"%s\"\n", path, directory, expected);
    g_Failures++;
  }
}

static void TestPaths(void)
{
  CheckPath("/", ".", "/");
  CheckPath("/", "..", "/");
  CheckPath("/", "a", "/a");
  CheckPath("/a", "b", "/a/b");
  CheckPath("/a", "/b", "/b");
  CheckPath("/a/b", "..", "/a");
  CheckPath("/a/b", "../../..", "/");
  CheckPath("/a/b", "../c/./d//e/", "/a/c/d/e");
  CheckPath("/a", "...", "/a/...");

  char resolved[FS_MAX_PATH];
  char path[2 * FS_MAX_PATH];

  memset(path, 'x', sizeof(path));
  path[FS_MAX_PATH - 2] = '\0'; // with the slash and the terminator, it just fits
  CHECK(FS_ResolvePath("/", path, resolved) && strlen(resolved) == FS_MAX_PATH - 1);
  CHECK(!FS_ResolvePath("/a", path, resolved));
  path[FS_MAX_PATH - 2] = 'x';
  path[FS_MAX_PATH - 1] = '\0';
  CHECK(!FS_ResolvePath("/", path, resolved));
}

#define HEAP_SIZE (64 * 1024)
#define SLOTS 64

static void TestHeap(void)
{
  uint8_t *memory = malloc(HEAP_SIZE);
  uint8_t *blocks[SLOTS] = {NULL};
  size_t sizes[SLOTS] = {0};

  HEAP_Initialize((uintptr_t)memory + 1, (uintptr_t)memory + HEAP_SIZE); // not aligned
  HeapStats initial = HEAP_GetStats();

  CHECK(kmalloc(0) == NULL);
  CHECK(kmalloc(HEAP_SIZE) == NULL);
  CHECK(kmalloc(SIZE_MAX) == NULL);
  kfree(NULL);

  // allocate and free at random; blocks must keep their contents
  srand(1);
  for (int i = 0; i < 100000; i++)
  {
    int slot = rand() % SLOTS;
    if (blocks[slot] != NULL)
    {
      for (size_t j = 0; j < sizes[slot]; j++)
      {
        if (blocks[slot][j] != slot)
        {
          CHECK(!"block was overwritten");
          return;
        }
      }
      kfree(blocks[slot]);
      blocks[slot] = NULL;
      continue;
    }

    sizes[slot] = 1 + rand() % 3000;
    blocks[slot] = kmalloc(sizes[slot]);
    if (blocks[slot] != NULL)
    {
      CHECK((uintptr_t)blocks[slot] % 16 == 0);
      CHECK(blocks[slot] >= memory && blocks[slot] + sizes[slot] <= memory + HEAP_SIZE);
      memset(blocks[slot], slot, sizes[slot]);
    }
  }

  for (int i = 0; i < SLOTS; i++)
  {
    kfree(blocks[i]);
  }

  // everything must have been merged back into a single block
  HeapStats final = HEAP_GetStats();
  CHECK(final.Total == initial.Total);
  CHECK(final.Used == initial.Used);
  free(memory);
}

static void CheckCalculation(const char *expression, long long expected)
{
  long long result;
  const char *error = CALCULATOR_Evaluate(expression, &result);
  if (error != NULL || result != expected)
  {
    fprintf(stderr, "calc \"%s\": expected %lld, got %lld %s\n", expression, expected, result, error ? error : "");
    g_Failures++;
  }
}

static void TestCalculator(void)
{
  CheckCalculation("1", 1);
  CheckCalculation("1 + 2 * 3", 7);
  CheckCalculation("(1 + 2) * 3", 9);
  CheckCalculation("10 - 3 - 2", 5);
  CheckCalculation("100 / 7 % 4", 2);
  CheckCalculation("-(-3) * -2", -6);
  CheckCalculation("0xFF + 0x1", 256);
  CheckCalculation("9223372036854775807", LLONG_MAX);

  const char *const invalid[] = {
      "", "1 +", "1 2", "(1", "1)", "abc", "0x", "1 / 0", "1 % 0", "12a",
      "9223372036854775808", "9223372036854775807 + 1", "(-9223372036854775807 - 1) / -1",
      "9223372036854775807 * 2", "((((((((((((((((((((((((((((((((((((((((1"};
  for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
  {
    long long result;
    CHECK(CALCULATOR_Evaluate(invalid[i], &result) != NULL);
  }
}

static void TestCalendar(void)
{
  CHECK(DATE_GetDaysInMonth(2028, 2) == 29);
  CHECK(DATE_GetDaysInMonth(2100, 2) == 28);
  CHECK(DATE_GetDaysInMonth(2000, 2) == 29);
  CHECK(DATE_GetDaysInMonth(2026, 12) == 31);
  CHECK(DATE_GetDayOfWeek(2000, 1, 1) == 5);
  CHECK(DATE_GetDayOfWeek(2024, 2, 29) == 3);
  CHECK(DATE_GetDayOfWeek(2026, 12, 31) == 3);
}

static void TestEncodedTime(void)
{
  FAT_Timestamp time = FAT_EncodeTime(2026, 12, 31, 23, 59, 58);
  CHECK(time.Date == (46 << 9 | 12 << 5 | 31) && time.Time == (23 << 11 | 59 << 5 | 29));
  time = FAT_EncodeTime(1900, 0, 0, 99, 99, 99); // nothing invalid is written
  CHECK(time.Date == 0x0021 && time.Time == (23 << 11 | 59 << 5 | 29));
}

// ---- Writing to FAT file systems ----

#define MODEL_FILES 60
#define MODEL_MAX_SIZE 9000

typedef struct
{
  uint8_t *Data;
  uint32_t SectorCount;
} Image;

static bool ReadImage(void *context, uint32_t lba, uint32_t count, void *dataOut)
{
  const Image *image = (const Image *)context;
  if (lba + count > image->SectorCount)
  {
    return false;
  }
  memcpy(dataOut, image->Data + lba * FAT_SECTOR_SIZE, count * FAT_SECTOR_SIZE);
  return true;
}

static bool WriteImage(void *context, uint32_t lba, uint32_t count, const void *data)
{
  const Image *image = (const Image *)context;
  if (lba + count > image->SectorCount)
  {
    return false;
  }
  memcpy(image->Data + lba * FAT_SECTOR_SIZE, data, count * FAT_SECTOR_SIZE);
  return true;
}

static uint8_t GetModelByte(int seed, uint32_t position)
{
  return (uint8_t)(seed * 31 + position * 7 + position / 256);
}

static void CheckModelFile(FAT_Volume *volume, const char *path, int size, int seed)
{
  static uint8_t buffer[MODEL_MAX_SIZE + 1];
  FAT_File file;

  if (size < 0)
  {
    CHECK(!FAT_Open(volume, path, &file));
    return;
  }

  bool isOpen = FAT_Open(volume, path, &file);
  CHECK(isOpen);
  if (!isOpen)
  {
    return;
  }

  CHECK(FAT_Read(&file, sizeof(buffer), buffer) == (uint32_t)size);
  for (int i = 0; i < size; i++)
  {
    if (buffer[i] != GetModelByte(seed, i))
    {
      CHECK(!"wrong file contents");
      return;
    }
  }
}

static int g_TestYear = 2001;

static FAT_Timestamp GetTestTime(void)
{
  return FAT_EncodeTime(g_TestYear, 2, 3, 4, 5, 6);
}

static bool FindRootEntry(FAT_Volume *volume, const char *name, FAT_DirectoryEntry *entryOut)
{
  FAT_File root;
  char entryName[FAT_NAME_SIZE];
  CHECK(FAT_Open(volume, "/", &root));
  while (FAT_ReadEntry(&root, entryOut))
  {
    FAT_GetEntryName(entryOut, entryName);
    if (strcmp(entryName, name) == 0)
    {
      return true;
    }
  }
  return false;
}

static void TestTimestamps(FAT_Volume *volume)
{
  FAT_DirectoryEntry entry;

  CHECK(FAT_WriteFile(volume, "/time", "1", 1) == FAT_OK); // without a clock
  CHECK(FindRootEntry(volume, "time", &entry) && entry.ModifiedDate == 0x0021 && entry.ModifiedTime == 0);
  CHECK(FAT_Remove(volume, "/time") == FAT_OK);

  FAT_SetClock(volume, GetTestTime);
  CHECK(FAT_WriteFile(volume, "/time", "1", 1) == FAT_OK);
  FAT_Timestamp created = GetTestTime();
  g_TestYear = 2002;
  FAT_Timestamp modified = GetTestTime();
  CHECK(FAT_WriteFile(volume, "/time", "2", 1) == FAT_OK);
  CHECK(FindRootEntry(volume, "time", &entry));
  CHECK(entry.CreatedDate == created.Date && entry.CreatedTime == created.Time);
  CHECK(entry.ModifiedDate == modified.Date && entry.ModifiedTime == modified.Time);

  // moving isn't modifying
  g_TestYear = 2003;
  CHECK(FAT_Rename(volume, "/time", "/time2") == FAT_OK);
  CHECK(FindRootEntry(volume, "time2", &entry) && entry.ModifiedDate == modified.Date);
  CHECK(FAT_Remove(volume, "/time2") == FAT_OK);
}

static void TestFreeSpace(FAT_Volume *volume)
{
  static uint8_t data[MODEL_MAX_SIZE];
  uint32_t before, after;
  uint32_t clusterSize = volume->SectorsPerCluster * FAT_SECTOR_SIZE;

  CHECK(FAT_CountFreeClusters(volume, &before) && before > 0 && before < volume->ClusterCount);
  CHECK(FAT_WriteFile(volume, "/space", data, sizeof(data)) == FAT_OK);
  CHECK(FAT_CountFreeClusters(volume, &after) && before - after == (sizeof(data) + clusterSize - 1) / clusterSize);
  CHECK(FAT_Remove(volume, "/space") == FAT_OK);
  CHECK(FAT_CountFreeClusters(volume, &after) && before == after);
}

// Modifies an image at random, while keeping track of what should be in it.
// run_tests.py checks the result with fsck.fat.
static void TestFatWrites(const char *imagePath)
{
  Image image;
  FAT_Volume volume;
  FAT_File file;
  static uint8_t data[MODEL_MAX_SIZE];
  int sizes[MODEL_FILES], seeds[MODEL_FILES] = {0};

  FILE *imageFile = fopen(imagePath, "r+b");
  fseek(imageFile, 0, SEEK_END);
  image.SectorCount = ftell(imageFile) / FAT_SECTOR_SIZE;
  image.Data = malloc(image.SectorCount * FAT_SECTOR_SIZE);
  rewind(imageFile);
  CHECK(fread(image.Data, FAT_SECTOR_SIZE, image.SectorCount, imageFile) == image.SectorCount);

  CHECK(FAT_Mount(&volume, ReadImage, &image));
  CHECK(FAT_WriteFile(&volume, "/x", "x", 1) == FAT_ERROR_READ_ONLY);
  CHECK(FAT_EnableWrites(&volume, WriteImage) == FAT_OK);

  // errors
  CHECK(FAT_CreateDirectory(&volume, "/dir") == FAT_OK);
  CHECK(FAT_CreateDirectory(&volume, "/dir") == FAT_ERROR_EXISTS);
  CHECK(FAT_CreateDirectory(&volume, "/dir/sub") == FAT_OK);
  CHECK(FAT_Remove(&volume, "/dir") == FAT_ERROR_NOT_EMPTY);
  CHECK(FAT_Remove(&volume, "/nothing") == FAT_ERROR_NOT_FOUND);
  CHECK(FAT_Remove(&volume, "/") == FAT_ERROR_INVALID_NAME);
  CHECK(FAT_Remove(&volume, "/dir/..") == FAT_ERROR_INVALID_NAME);
  CHECK(FAT_WriteFile(&volume, "/dir", "x", 1) == FAT_ERROR_IS_DIRECTORY);
  CHECK(FAT_WriteFile(&volume, "/nothing/x", "x", 1) == FAT_ERROR_NOT_FOUND);
  CHECK(FAT_WriteFile(&volume, "/much too long", "x", 1) == FAT_ERROR_INVALID_NAME);
  CHECK(FAT_WriteFile(&volume, "/a*b", "x", 1) == FAT_ERROR_INVALID_NAME);

  TestTimestamps(&volume);
  TestFreeSpace(&volume);

  // a file with a long name, which was created by mtools
  CHECK(FAT_Rename(&volume, "/LONGFI~1.TEX", "/short.txt") == FAT_OK);
  CHECK(!FAT_Open(&volume, "/LONGFI~1.TEX", &file));
  CHECK(FAT_Remove(&volume, "/short.txt") == FAT_OK);

  // renaming and moving
  CHECK(FAT_WriteFile(&volume, "/one", "one", 3) == FAT_OK);
  CHECK(FAT_WriteFile(&volume, "/dir/two", "two", 3) == FAT_OK);
  CHECK(FAT_Rename(&volume, "/one", "/dir/two") == FAT_ERROR_EXISTS);
  CHECK(FAT_Rename(&volume, "/one", "/dir") == FAT_ERROR_EXISTS);
  CHECK(FAT_Rename(&volume, "/one", "/ONE") == FAT_OK);
  CHECK(FAT_Rename(&volume, "/one", "/nothing/one") == FAT_ERROR_NOT_FOUND);
  CHECK(FAT_Rename(&volume, "/nothing", "/other") == FAT_ERROR_NOT_FOUND);
  CHECK(FAT_Rename(&volume, "/one", "/much too long") == FAT_ERROR_INVALID_NAME);
  CHECK(FAT_Rename(&volume, "/", "/other") == FAT_ERROR_INVALID_NAME);
  CHECK(FAT_Rename(&volume, "/dir", "/dir/dir") == FAT_ERROR_INSIDE_ITSELF);
  CHECK(FAT_Rename(&volume, "/dir", "/dir/sub/dir") == FAT_ERROR_INSIDE_ITSELF);
  CHECK(FAT_Rename(&volume, "/one", "/dir/sub/three") == FAT_OK);
  CHECK(!FAT_Open(&volume, "/one", &file));
  CHECK(FAT_Rename(&volume, "/dir/sub", "/moved") == FAT_OK); // its parent is the root now
  CHECK(FAT_Open(&volume, "/moved/../moved/three", &file) && file.Size == 3);
  CHECK(!FAT_Open(&volume, "/dir/sub", &file));
  CHECK(FAT_Rename(&volume, "/moved", "/dir/sub") == FAT_OK);
  CHECK(FAT_Open(&volume, "/dir/sub/../two", &file) && file.Size == 3);
  CHECK(FAT_Remove(&volume, "/dir/sub/three") == FAT_OK);
  CHECK(FAT_Remove(&volume, "/dir/two") == FAT_OK);

  // the disk is full: the file must keep its contents
  uint32_t tooBig = image.SectorCount * FAT_SECTOR_SIZE;
  uint8_t *bigData = calloc(1, tooBig);
  CHECK(FAT_WriteFile(&volume, "/kept.txt", "kept", 4) == FAT_OK);
  CHECK(FAT_WriteFile(&volume, "/kept.txt", bigData, tooBig) == FAT_ERROR_NO_SPACE);
  char kept[5] = {0};
  CHECK(FAT_Open(&volume, "/kept.txt", &file) && FAT_Read(&file, 5, kept) == 4 && strcmp(kept, "kept") == 0);
  free(bigData);

  for (int i = 0; i < MODEL_FILES; i++)
  {
    sizes[i] = -1; // doesn't exist
  }

  srand(2);
  for (int step = 0; step < 4000; step++)
  {
    int i = rand() % MODEL_FILES;
    char path[32];
    snprintf(path, sizeof(path), "/dir/sub/file%d.bin", i);

    int other = rand() % MODEL_FILES;
    if (rand() % 4 == 0 && other != i)
    {
      char otherPath[32];
      snprintf(otherPath, sizeof(otherPath), "/dir/sub/file%d.bin", other);
      FAT_Status expected = (sizes[i] < 0) ? FAT_ERROR_NOT_FOUND : (sizes[other] >= 0) ? FAT_ERROR_EXISTS : FAT_OK;
      CHECK((FAT_Rename(&volume, path, "/moving.bin") == FAT_OK) == (sizes[i] >= 0));
      CHECK(FAT_Rename(&volume, "/moving.bin", otherPath) == expected);
      if (expected == FAT_ERROR_EXISTS)
      {
        CHECK(FAT_Rename(&volume, "/moving.bin", path) == FAT_OK);
      }
      else if (expected == FAT_OK)
      {
        sizes[other] = sizes[i];
        seeds[other] = seeds[i];
        sizes[i] = -1;
      }
    }
    else if (rand() % 3 == 0)
    {
      FAT_Status expected = (sizes[i] < 0) ? FAT_ERROR_NOT_FOUND : FAT_OK;
      CHECK(FAT_Remove(&volume, path) == expected);
      sizes[i] = -1;
    }
    else
    {
      sizes[i] = (rand() % 8 == 0) ? 0 : rand() % MODEL_MAX_SIZE;
      seeds[i] = step;
      for (int j = 0; j < sizes[i]; j++)
      {
        data[j] = GetModelByte(seeds[i], j);
      }
      CHECK(FAT_WriteFile(&volume, path, data, sizes[i]) == FAT_OK);
    }

    if (step % 100 == 99)
    {
      for (int j = 0; j < MODEL_FILES; j++)
      {
        snprintf(path, sizeof(path), "/dir/sub/file%d.bin", j);
        CheckModelFile(&volume, path, sizes[j], seeds[j]);
      }
    }
  }

  rewind(imageFile);
  CHECK(fwrite(image.Data, FAT_SECTOR_SIZE, image.SectorCount, imageFile) == image.SectorCount);
  fclose(imageFile);
  free(image.Data);
}

// ---- Executable files ----

#define ELF_BEGIN 0x40000000u
#define ELF_END 0x403E0000u

static void CheckSegments(const ELF_Program *program, uint32_t fileSize)
{
  CHECK(program->SegmentCount > 0 && program->SegmentCount <= ELF_MAX_SEGMENTS);
  for (uint32_t i = 0; i < program->SegmentCount; i++)
  {
    const ELF_Segment *segment = &program->Segments[i];
    CHECK((uint64_t)segment->FileOffset + segment->FileSize <= fileSize);
    CHECK(segment->FileSize <= segment->MemorySize);
    CHECK(segment->Address >= ELF_BEGIN && segment->Address % 4096 == 0);
    CHECK((uint64_t)segment->Address + segment->MemorySize <= program->End && program->End <= ELF_END);
  }
}

// Changes random bytes of a program: whatever happens, the parser can only accept
// segments which are safe to load
static void TestPrograms(const char *path)
{
  static uint8_t original[65536], modified[65536];
  ELF_Program program;

  FILE *file = fopen(path, "rb");
  CHECK(file != NULL);
  uint32_t size = fread(original, 1, sizeof(original), file);
  fclose(file);

  CHECK(ELF_Parse(original, size, ELF_BEGIN, ELF_END, &program));
  CheckSegments(&program, size);
  CHECK(program.Entry >= ELF_BEGIN && program.Entry < program.End);
  CHECK(!program.Segments[0].Writable);

  srand(1);
  int accepted = 0;
  for (int i = 0; i < 300000; i++)
  {
    memcpy(modified, original, 256); // the headers
    for (int changes = 1 + rand() % 4; changes > 0; changes--)
    {
      modified[rand() % 148] = (rand() % 2) ? rand() : 0xFF;
    }
    uint32_t newSize = (rand() % 4 == 0) ? (uint32_t)rand() % 256 : size;

    // a buffer of the exact size, so the sanitizer finds reads after its end
    uint8_t *data = malloc(newSize + 1);
    memcpy(data + 1, (newSize < 256) ? modified : original, newSize);
    memcpy(data + 1, modified, (newSize < 256) ? newSize : 256);
    if (ELF_Parse(data + 1, newSize, ELF_BEGIN, ELF_END, &program))
    {
      CheckSegments(&program, newSize);
      accepted++;
    }
    free(data);
  }
  CHECK(accepted > 0); // otherwise this tests nothing
}

static long GetAverage(const uint32_t *pixels, int count)
{
  long long sum = 0;
  for (int i = 0; i < count; i++)
  {
    sum += (pixels[i] >> 16) + (pixels[i] >> 8 & 0xFF) + (pixels[i] & 0xFF);
  }
  return sum / count;
}

static void TestImages(const char *path)
{
  static uint8_t original[1 << 20];
  int width, height;
  FILE *file = fopen(path, "rb");
  CHECK(file != NULL);
  size_t size = fread(original, 1, sizeof(original), file);
  fclose(file);

  // the small version must look like the big one
  CHECK(JPEG_GetSize(original, size, &width, &height) && width == 1280 && height == 800);
  uint32_t *pixels = malloc(width * height * sizeof(uint32_t));
  CHECK(JPEG_Decode(original, size, false, pixels));
  long average = GetAverage(pixels, width * height);
  CHECK(JPEG_Decode(original, size, true, pixels));
  long difference = average - GetAverage(pixels, JPEG_Reduce(width) * JPEG_Reduce(height));
  CHECK(average > 0 && labs(difference) <= 3);
  free(pixels);

  // broken files: the sanitizer finds the wrong accesses
  srand(1);
  int accepted = 0;
  for (int i = 0; i < 150; i++)
  {
    size_t newSize = (rand() % 4 == 0) ? (size_t)rand() % size + 1 : size;
    uint8_t *data = malloc(newSize);
    memcpy(data, original, newSize);
    for (int changes = rand() % 12; changes >= 0; changes--)
    {
      size_t position = rand() % ((rand() % 3) ? 700 : size);
      data[position < newSize ? position : 0] = rand();
    }
    if (JPEG_GetSize(data, newSize, &width, &height) && width * height <= 4000000)
    {
      bool isReduced = rand() % 5 != 0;
      int count = isReduced ? JPEG_Reduce(width) * JPEG_Reduce(height) : width * height;
      pixels = malloc(count * sizeof(uint32_t));
      accepted += JPEG_Decode(data, newSize, isReduced, pixels);
      free(pixels);
    }
    free(data);
  }
  CHECK(accepted > 0);
}

static void TestBmp(void)
{
  enum { WIDTH = 13, HEIGHT = 7 }; // the lines need padding
  uint32_t pixels[WIDTH * HEIGHT], decoded[WIDTH * HEIGHT];
  uint8_t original[1024];
  int width, height;
  size_t size = BMP_GetFileSize(WIDTH, HEIGHT);

  for (int i = 0; i < WIDTH * HEIGHT; i++)
  {
    pixels[i] = (uint32_t)i * 0x10305 & 0xFFFFFF;
  }
  CHECK(size == 54 + 40 * HEIGHT);
  BMP_Encode(pixels, WIDTH, HEIGHT, original);
  CHECK(BMP_GetSize(original, size, &width, &height) && width == WIDTH && height == HEIGHT);
  CHECK(!BMP_GetSize(original, size - 1, &width, &height));
  BMP_Decode(original, 1, decoded);
  CHECK(memcmp(pixels, decoded, sizeof(pixels)) == 0);
  BMP_Decode(original, 4, decoded);
  CHECK(BMP_Reduce(WIDTH, 4) == 4 && decoded[1] == pixels[4] && decoded[4] == pixels[4 * WIDTH]);

  // broken files: the sanitizer finds the wrong accesses
  srand(1);
  int accepted = 0;
  for (int i = 0; i < 20000; i++)
  {
    size_t newSize = (rand() % 4 == 0) ? (size_t)rand() % size + 1 : size;
    uint8_t *data = malloc(newSize);
    memcpy(data, original, newSize);
    for (int changes = rand() % 4; changes > 0; changes--)
    {
      data[rand() % min(newSize, (size_t)54)] = (rand() % 2) ? rand() : rand() % 33;
    }
    if (BMP_GetSize(data, newSize, &width, &height))
    {
      int step = 1 + rand() % 8;
      uint32_t *output = malloc(BMP_Reduce(width, step) * BMP_Reduce(height, step) * sizeof(uint32_t));
      BMP_Decode(data, step, output);
      free(output);
      accepted++;
    }
    free(data);
  }
  CHECK(accepted > 0);
}

static char *PrintLog(void)
{
  char *text;
  size_t size;
  FILE *output = stdout;
  stdout = open_memstream(&text, &size);
  LOG_Print();
  fclose(stdout);
  stdout = output;
  return text;
}

static void WriteLog(const char *text)
{
  for (; *text; text++)
  {
    LOG_PutChar(*text);
  }
}

static void TestLog(void)
{
  WriteLog("one\ntw");
  WriteLog("o\n");
  char *text = PrintLog();
  CHECK(strcmp(text, "[   12.345] one\n[   12.345] two\n") == 0);
  free(text);

  // when it is full, only the last messages stay, and all of them are complete
  char line[32];
  for (int i = 0; i < 5000; i++)
  {
    snprintf(line, sizeof(line), "message %d\n", i);
    WriteLog(line);
  }
  text = PrintLog();
  size_t length = strlen(text);
  CHECK(length > 16000 && length <= 16 * 1024);

  int number = 0, count = 0, read;
  for (const char *position = text; *position; position += read, count++)
  {
    read = 0;
    int previous = number;
    if (sscanf(position, "[   12.345] message %d%n", &number, &read) != 1 || position[read++] != '\n')
    {
      CHECK(!"incomplete line");
      break;
    }
    CHECK(count == 0 || number == previous + 1);
  }
  CHECK(number == 4999);
  free(text);
}

int main(int argc, char **argv)
{
  if (argc > 2 && strcmp(argv[1], "elf") == 0)
  {
    TestPrograms(argv[2]);
  }
  else if (argc > 2 && strcmp(argv[1], "jpeg") == 0)
  {
    TestImages(argv[2]);
  }
  else if (argc > 1)
  {
    TestFatWrites(argv[1]);
  }
  else
  {
    TestFormat();
    TestPaths();
    TestHeap();
    TestCalculator();
    TestCalendar();
    TestEncodedTime();
    TestBmp();
    TestLog();
  }

  return (g_Failures == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
