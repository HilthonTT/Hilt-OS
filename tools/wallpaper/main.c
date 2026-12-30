// Renders the landscapes of rootfs/pictures: mountains, lakes and forests which are
// calculated from noise. The results are in the repository, so this is only needed to
// change them; see the Makefile.
//
//   wallpaper.out <scene> <width> <height> <samples> > image.ppm

#include <math.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define THREAD_COUNT 8

typedef struct
{
  float X, Y, Z; // also red, green and blue
} Vector;

typedef struct
{
  const char *Name;
  float Seed;
  float CameraHeight, Pitch, Zoom;
  Vector SunDirection, SunColor, SkyLight;
  Vector Zenith, Horizon, Haze;
  float HazeDensity, MistHeight, MistDensity;
  float SnowLine;
  float MountainHeight, MountainStart; // distance where they begin
  Vector CloudLight, CloudDark;
  float CloudAmount;
  bool HasMountains, HasStars, HasLake;
  int TreeLayers;
  Vector TreeNear, TreeFar;
  float TreeTop, TreeBottom; // of the farthest and nearest layers, from 0 (top) to 1
  float Exposure;
} Scene;

static const Scene g_Scenes[] = {
    {
        .Name = "dusk", .Seed = 11.3f, .CameraHeight = 0.26f, .Pitch = 0.11f, .Zoom = 1.9f,
        .SunDirection = {-0.80f, 0.20f, -0.42f}, .SunColor = {4.6f, 1.38f, 0.36f}, .SkyLight = {0.17f, 0.17f, 0.25f},
        .Zenith = {0.13f, 0.14f, 0.22f}, .Horizon = {0.62f, 0.34f, 0.29f}, .Haze = {0.33f, 0.21f, 0.24f},
        .HazeDensity = 0.032f, .MistHeight = 0.24f, .MistDensity = 0.11f, .SnowLine = 2.3f,
        .MountainHeight = 3.1f, .MountainStart = 4.6f,
        .CloudLight = {0.95f, 0.46f, 0.34f}, .CloudDark = {0.17f, 0.14f, 0.20f}, .CloudAmount = 0.86f,
        .HasMountains = true, .HasLake = true,
        .TreeLayers = 3, .TreeNear = {0.010f, 0.010f, 0.014f}, .TreeFar = {0.050f, 0.036f, 0.044f},
        .TreeTop = 0.86f, .TreeBottom = 1.12f, .Exposure = 0.80f,
    },
    {
        .Name = "night", .Seed = 47.9f, .CameraHeight = 0.26f, .Pitch = 0.20f, .Zoom = 1.7f,
        .SunDirection = {0.66f, 0.50f, -0.40f}, .SunColor = {0.20f, 0.19f, 0.22f}, .SkyLight = {0.022f, 0.021f, 0.030f},
        .Zenith = {0.008f, 0.009f, 0.018f}, .Horizon = {0.090f, 0.054f, 0.062f}, .Haze = {0.036f, 0.028f, 0.038f},
        .HazeDensity = 0.040f, .MistHeight = 0.2f, .MistDensity = 0.12f, .SnowLine = 1.35f,
        .MountainHeight = 2.8f, .MountainStart = 4.8f,
        .CloudLight = {0.10f, 0.08f, 0.10f}, .CloudDark = {0.03f, 0.03f, 0.05f}, .CloudAmount = 0.25f,
        .HasMountains = true, .HasStars = true, .HasLake = true,
        .TreeLayers = 3, .TreeNear = {0.0015f, 0.0015f, 0.002f}, .TreeFar = {0.009f, 0.008f, 0.012f},
        .TreeTop = 0.87f, .TreeBottom = 1.12f, .Exposure = 1.25f,
    },
    {
        .Name = "forest", .Seed = 5.1f, .Zoom = 1.6f, .Pitch = 0.2f,
        .SunDirection = {-0.35f, 0.32f, 0.88f}, .SunColor = {2.2f, 1.7f, 1.1f}, .SkyLight = {0.3f, 0.3f, 0.3f},
        .Zenith = {0.17f, 0.21f, 0.20f}, .Horizon = {0.74f, 0.58f, 0.38f}, .Haze = {0.36f, 0.38f, 0.31f},
        .CloudLight = {0.72f, 0.60f, 0.44f}, .CloudDark = {0.24f, 0.27f, 0.25f}, .CloudAmount = 0.75f,
        .TreeLayers = 9, .TreeNear = {0.006f, 0.011f, 0.009f}, .TreeFar = {0.23f, 0.26f, 0.21f},
        .TreeTop = 0.40f, .TreeBottom = 1.06f, .Exposure = 0.95f,
    },
};

static const Scene *g_Scene;
static int g_Width, g_Height, g_Samples;
static uint8_t *g_Image;

// ---- Math ----

static Vector Add(Vector a, Vector b)
{
  return (Vector){a.X + b.X, a.Y + b.Y, a.Z + b.Z};
}

static Vector Multiply(Vector a, Vector b)
{
  return (Vector){a.X * b.X, a.Y * b.Y, a.Z * b.Z};
}

static Vector Scale(Vector a, float factor)
{
  return (Vector){a.X * factor, a.Y * factor, a.Z * factor};
}

static float Dot(Vector a, Vector b)
{
  return a.X * b.X + a.Y * b.Y + a.Z * b.Z;
}

static Vector Normalize(Vector a)
{
  return Scale(a, 1 / sqrtf(Dot(a, a)));
}

static float Clamp(float value)
{
  return fminf(fmaxf(value, 0), 1);
}

static float SmoothStep(float from, float to, float value)
{
  float position = Clamp((value - from) / (to - from));
  return position * position * (3 - 2 * position);
}

static Vector Mix(Vector from, Vector to, float position)
{
  return Add(Scale(from, 1 - position), Scale(to, position));
}

// ---- Noise ----

static float Hash(int x, int y)
{
  uint32_t value = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
  value = (value ^ (value >> 13)) * 1274126177u;
  value ^= value >> 16;
  return (value & 0xFFFFFF) / (float)0x1000000;
}

// Smooth noise from 0 to 1, and its slope
static float Noise(float x, float y, float *slopeX, float *slopeY)
{
  float cellX = floorf(x), cellY = floorf(y);
  float fx = x - cellX, fy = y - cellY;
  float ux = fx * fx * fx * (fx * (fx * 6 - 15) + 10);
  float uy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
  int ix = cellX, iy = cellY;
  float a = Hash(ix, iy), b = Hash(ix + 1, iy), c = Hash(ix, iy + 1), d = Hash(ix + 1, iy + 1);
  if (slopeX != NULL)
  {
    *slopeX = 30 * fx * fx * (fx * (fx - 2) + 1) * (b - a + (a - b - c + d) * uy);
    *slopeY = 30 * fy * fy * (fy * (fy - 2) + 1) * (c - a + (a - b - c + d) * ux);
  }
  return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
}

static float Fractal(float x, float y, int octaves)
{
  float result = 0, weight = 0.5f;
  for (int i = 0; i < octaves; i++)
  {
    result += weight * Noise(x, y, NULL, NULL);
    weight *= 0.5f;
    float turned = 1.6f * x + 1.2f * y;
    y = -1.2f * x + 1.6f * y + 7.3f;
    x = turned + 3.1f;
  }
  return result;
}

// ---- Mountains ----

// Where it is already steep, there are fewer small details, as if water had smoothed it
static float GetTerrain(float x, float z, int octaves)
{
  float px = x * 0.42f + g_Scene->Seed, pz = z * 0.42f + g_Scene->Seed * 1.7f;
  float height = 0, weight = 1, sumX = 0, sumZ = 0;
  for (int i = 0; i < octaves; i++)
  {
    float slopeX, slopeZ;
    float noise = Noise(px, pz, &slopeX, &slopeZ);
    float ridge = 1 - fabsf(2 * noise - 1); // sharp crests
    sumX += slopeX * 0.75f;
    sumZ += slopeZ * 0.75f;
    height += weight * (i < 5 ? 0.45f * noise + 0.55f * ridge * ridge : noise) / (1 + sumX * sumX + sumZ * sumZ);
    weight *= 0.49f;
    float turned = 1.6f * px + 1.2f * pz;
    pz = -1.2f * px + 1.6f * pz;
    px = turned;
  }

  // a valley in front, higher at the sides
  float distance = SmoothStep(g_Scene->MountainStart, g_Scene->MountainStart + 7, z + 0.35f * fabsf(x));
  return height * g_Scene->MountainHeight * distance - 0.12f + 0.10f * distance;
}

static Vector GetNormal(float x, float z, float distance)
{
  float step = 0.0012f * distance;
  return Normalize((Vector){GetTerrain(x - step, z, 11) - GetTerrain(x + step, z, 11), 2 * step,
                            GetTerrain(x, z - step, 11) - GetTerrain(x, z + step, 11)});
}

static float GetShadow(Vector position)
{
  float light = 1;
  for (float distance = 0.03f; distance < 8 && light > 0; distance *= 1.22f)
  {
    Vector point = Add(position, Scale(Normalize(g_Scene->SunDirection), distance));
    light = fminf(light, 14 * (point.Y - GetTerrain(point.X, point.Z, 7)) / distance);
  }
  return Clamp(light);
}

static Vector GetSky(Vector direction)
{
  const Scene *scene = g_Scene;
  float height = fmaxf(direction.Y, 0);
  Vector sun = Normalize(scene->SunDirection);
  Vector color = Mix(scene->Horizon, scene->Zenith, 1 - expf(-height * 4.2f));

  float towardsSun = fmaxf(Dot(direction, sun), 0);
  color = Add(color, Scale(scene->SunColor, 0.05f * powf(towardsSun, 6) + 0.10f * powf(towardsSun, 60)));

  if (scene->HasStars)
  {
    // the Milky Way: a band of small stars and dust
    float band = direction.X * 0.75f + direction.Y * 0.62f - 0.30f;
    float dust = Fractal(direction.X * 9 + 3, direction.Y * 9, 6);
    float glow = expf(-band * band * 26) * SmoothStep(0.25f, 0.75f, dust);
    color = Add(color, Scale((Vector){0.115f, 0.090f, 0.120f}, glow * SmoothStep(0.05f, 0.4f, height)));

    for (int size = 0; size < 2; size++)
    {
      float scale = (size == 0) ? 330 : 120;
      float x = direction.X / direction.Z * scale, y = direction.Y / direction.Z * scale;
      int cellX = floorf(x), cellY = floorf(y);
      float random = Hash(cellX + 991 * size, cellY + 77);
      if (random > ((size == 0) ? 0.972f - 0.05f * glow : 0.991f))
      {
        float dx = x - cellX - 0.3f - 0.4f * Hash(cellX, cellY + 5), dy = y - cellY - 0.3f - 0.4f * Hash(cellX + 9, cellY);
        float strength = 0.15f + 1.3f * powf(Hash(cellX + 3, cellY + 8), 3);
        color = Add(color, Scale((Vector){1, 0.93f, 0.88f}, strength * expf(-(dx * dx + dy * dy) * (size == 0 ? 18 : 40)) *
                                                                SmoothStep(0.05f, 0.35f, height)));
      }
    }
  }

  // clouds on a plane above the camera
  if (direction.Y > 0.01f)
  {
    float x = direction.X / (direction.Y + 0.16f) * 1.15f, z = direction.Z / (direction.Y + 0.16f) * 2.1f;
    float warp = Fractal(x * 0.8f + scene->Seed, z * 0.8f, 4);
    float density = Fractal(x + 1.4f * warp + scene->Seed, z + 0.7f * warp, 8);
    float lit = Fractal(x + 1.4f * warp + scene->Seed + 0.10f * sun.X, z + 0.7f * warp + 0.1f, 8);
    float cover = SmoothStep(0.72f - 0.42f * scene->CloudAmount, 0.92f - 0.28f * scene->CloudAmount, density);
    Vector cloud = Mix(scene->CloudDark, scene->CloudLight, Clamp(0.45f + 5.0f * (density - lit) + 0.5f * (1 - cover)));
    color = Mix(color, cloud, cover * 0.88f * SmoothStep(0.01f, 0.14f, direction.Y));
  }
  return color;
}

static Vector ShadeMountain(Vector position, float distance)
{
  const Scene *scene = g_Scene;
  Vector normal = GetNormal(position.X, position.Z, distance);
  Vector sun = Normalize(scene->SunDirection);

  // layers of rock, and snow where it isn't too steep
  float detail = Fractal(position.X * 9, position.Z * 9 + position.Y * 14, 5);
  float layers = Noise(position.Y * 16 + 2 * detail, position.X * 0.7f, NULL, NULL);
  Vector rock = Mix((Vector){0.20f, 0.165f, 0.15f}, (Vector){0.42f, 0.35f, 0.31f}, 0.6f * detail + 0.4f * layers);
  Vector grass = {0.075f, 0.075f, 0.05f};
  Vector color = Mix(rock, grass, SmoothStep(0.62f, 0.85f, normal.Y) * SmoothStep(0.9f, 0.3f, position.Y));
  float snow = SmoothStep(scene->SnowLine - 0.5f, scene->SnowLine + 0.4f, position.Y + 0.7f * (detail - 0.5f)) *
               SmoothStep(0.38f, 0.62f, normal.Y + 0.15f * (detail - 0.5f));
  color = Mix(color, (Vector){0.86f, 0.85f, 0.88f}, snow);

  float direct = fmaxf(Dot(normal, sun), 0);
  if (direct > 0)
  {
    direct *= GetShadow(position);
  }
  float occlusion = 0.45f + 0.55f * SmoothStep(-0.1f, 1.4f, position.Y);
  Vector light = Add(Scale(scene->SunColor, direct), Scale(scene->SkyLight, (0.55f + 0.45f * normal.Y) * occlusion));
  light = Add(light, Scale(scene->Horizon, 0.10f * Clamp(0.5f - 0.5f * normal.Z)));
  return Multiply(color, light);
}

// What can be seen in a direction: sky, or mountains behind some haze
static Vector Trace(Vector origin, Vector direction, bool isReflection)
{
  const Scene *scene = g_Scene;
  Vector color = GetSky(direction);
  if (!scene->HasMountains)
  {
    return color;
  }

  const float farthest = 38;
  float distance = 1.5f;
  int maxSteps = isReflection ? 260 : 420;
  for (int i = 0; i < maxSteps && distance < farthest; i++)
  {
    Vector point = Add(origin, Scale(direction, distance));
    float above = point.Y - GetTerrain(point.X, point.Z, isReflection ? 7 : 9);
    if (above < 0.0006f * distance)
    {
      break;
    }
    distance += fmaxf(0.30f * above, 0.0012f * distance);
    if (point.Y > scene->MountainHeight * 1.5f)
    {
      distance = farthest;
    }
  }

  Vector towards = Add(origin, Scale(direction, fminf(distance, farthest)));
  Vector haze = Mix(scene->Haze, scene->Horizon, 0.5f * Clamp(Dot(direction, Normalize(scene->SunDirection))));
  if (distance < farthest)
  {
    color = ShadeMountain(towards, distance);
    float amount = 1 - expf(-distance * scene->HazeDensity * expf(-0.5f * fmaxf(towards.Y, 0)));
    color = Mix(color, haze, amount);
  }

  // mist in the valley, with an irregular top
  float curl = Fractal(towards.X * 0.55f + 9, towards.Z * 0.25f + towards.Y * 1.5f, 6);
  float mist = expf(-fmaxf(towards.Y - scene->MistHeight * (3.2f * curl - 0.6f), 0) * 5.5f);
  mist *= 1 - expf(-fminf(distance, 22) * scene->MistDensity);
  return Mix(color, haze, mist * 0.92f);
}

// ---- Trees ----

// How much of a conifer covers a point. x goes from -1 to 1, y from 0 (top) to 1.
static bool IsInTree(float x, float y, float seed)
{
  if (y < 0 || y > 1.2f)
  {
    return false;
  }
  float side = (x < 0) ? 40 : 0;
  float branches = 13 + 9 * Hash(seed, 3);
  float level = y * branches + 0.35f * Noise(y * 30, seed + side, NULL, NULL) + ((x < 0) ? 0.4f : 0);
  float length = 0.35f + 0.65f * (level - floorf(level)); // branches hang
  length *= 0.62f + 0.55f * Hash((int)floorf(level) + side, seed);
  float ragged = 0.16f * (Noise(x * 34, y * 70 + seed * 9, NULL, NULL) - 0.5f);
  float width = powf(y, 0.82f) * 0.98f * length + ragged * y;
  return fabsf(x) < fmaxf(width, 0.018f);
}

static Vector AddTrees(Vector color, float x, float y)
{
  const Scene *scene = g_Scene;
  int count = scene->TreeLayers;

  for (int layer = 0; layer < count; layer++)
  {
    float nearness = (count == 1) ? 1 : layer / (float)(count - 1);
    float size = scene->HasMountains ? 0.055f + 0.21f * nearness * nearness : 0.024f + 0.30f * powf(nearness, 1.9f);
    float base = scene->TreeTop + (scene->TreeBottom - scene->TreeTop) * powf(nearness, 1.15f);

    // hills: with mountains, the trees leave the middle of the picture free
    float hill = Fractal(x * (1.5f - 0.5f * nearness) + layer * 5.3f + scene->Seed, 1.5f, 4) - 0.47f;
    float side = scene->HasMountains ? 0.21f * powf(fabsf(x - 0.80f) / 0.8f, 1.6f) * (0.45f + nearness) : 0;
    float ground = base - hill * (scene->HasMountains ? 0.05f : 0.34f * (1 - 0.6f * nearness)) - side;

    Vector tree = Mix(scene->TreeFar, scene->TreeNear, powf(nearness, scene->HasMountains ? 0.8f : 0.62f));
    bool isCovered = y > ground;
    float spacing = size * 0.125f;
    int cell = floorf(x / spacing);
    for (int i = cell - 4; i <= cell + 4 && !isCovered; i++)
    {
      int seed = i * 7 + layer * 1000;
      float height = size * (0.50f + 0.62f * powf(Hash(seed, 1), 1.3f));
      float center = (i + 0.15f + 0.7f * Hash(seed, 2)) * spacing;
      isCovered = IsInTree((x - center) / (height * (0.17f + 0.05f * Hash(seed, 4))), (y - ground + height) / height, seed % 997);
    }
    if (isCovered)
    {
      // mist between the layers
      float depth = Clamp((y - ground + size * 0.7f) / (size * 1.5f + 0.05f));
      float curl = Fractal(x * 3 + layer * 9, y * 7 + layer, 5);
      float mist = scene->HasMountains ? 0.10f * (1 - nearness) : (1 - nearness) * 0.95f * Clamp(depth * (0.5f + curl));
      Vector fog = scene->HasMountains ? scene->Haze : Mix(scene->Haze, scene->Horizon, 0.5f - 0.5f * nearness);
      color = Mix(tree, fog, Clamp(mist));
    }
  }
  return color;
}

// ---- The image ----

static Vector GetColor(float x, float y) // y from 0 to 1, x with the same scale
{
  const Scene *scene = g_Scene;
  Vector origin = {0, scene->CameraHeight, 0};
  float aspect = g_Width / (float)g_Height;
  Vector direction = Normalize((Vector){x - aspect / 2, 0.5f - y + scene->Pitch, scene->Zoom / 1.3f});
  Vector color;

  if (scene->HasLake && direction.Y < -0.002f)
  {
    // the reflection, with small waves which are stronger when they are closer
    float distance = -origin.Y / direction.Y;
    Vector water = Add(origin, Scale(direction, distance));
    if (distance >= 38 || GetTerrain(water.X, water.Z, 6) > 0)
    {
      color = Trace(origin, direction, false);
    }
    else
    {
      float wave = Fractal(water.X * 22, water.Z * 7, 4) - 0.47f;
      float calm = Fractal(water.X * 0.9f, water.Z * 0.35f, 3);
      Vector reflected = direction;
      reflected.Y = fabsf(-direction.Y + wave * 0.045f * SmoothStep(0.3f, 0.65f, calm)) + 0.002f;
      reflected.X += wave * 0.012f;
      float fresnel = 0.38f + 0.55f * powf(1 - fabsf(direction.Y), 7);
      color = Scale(Trace(water, Normalize(reflected), true), fresnel);
      color = Add(color, Scale(scene->Haze, 0.03f));
      // the mist also covers the farthest part of the water
      color = Mix(color, scene->Haze, 0.85f * (1 - expf(-distance * scene->MistDensity)));
    }
  }
  else
  {
    color = Trace(origin, direction, false);
  }
  return AddTrees(color, x, y);
}

static uint8_t ToByte(float value)
{
  // the curve of film: bright colors don't become plain white
  value *= 0.9f;
  value = value * (2.51f * value + 0.03f) / (value * (2.43f * value + 0.59f) + 0.14f);
  return 255 * powf(Clamp(value), 1 / 2.2f) + 0.5f;
}

static void *RenderLines(void *argument)
{
  for (int y = (int)(intptr_t)argument; y < g_Height; y += THREAD_COUNT)
  {
    for (int x = 0; x < g_Width; x++)
    {
      Vector color = {0, 0, 0};
      for (int i = 0; i < g_Samples * g_Samples; i++)
      {
        float sampleX = (x + (i % g_Samples + 0.5f) / g_Samples) / g_Height;
        float sampleY = (y + (i / g_Samples + 0.5f) / g_Samples) / g_Height;
        Vector sample = GetColor(sampleX, sampleY);
        // very bright points would have hard edges
        sample = Scale(sample, 1 / (1 + 0.15f * (sample.X + sample.Y + sample.Z)));
        color = Add(color, sample);
      }
      color = Scale(color, 1.0f / (g_Samples * g_Samples));
      color = Scale(color, g_Scene->Exposure / (1 - 0.15f * (color.X + color.Y + color.Z)));

      uint8_t *pixel = &g_Image[3 * (y * g_Width + x)];
      pixel[0] = ToByte(color.X);
      pixel[1] = ToByte(color.Y);
      pixel[2] = ToByte(color.Z);
    }
  }
  return NULL;
}

int main(int argc, char **argv)
{
  for (size_t i = 0; argc == 5 && i < sizeof(g_Scenes) / sizeof(g_Scenes[0]); i++)
  {
    if (strcmp(argv[1], g_Scenes[i].Name) == 0)
    {
      g_Scene = &g_Scenes[i];
    }
  }
  if (g_Scene == NULL)
  {
    fprintf(stderr, "usage: wallpaper.out dusk|night|forest <width> <height> <samples>\n");
    return EXIT_FAILURE;
  }

  g_Width = atoi(argv[2]);
  g_Height = atoi(argv[3]);
  g_Samples = atoi(argv[4]);
  g_Image = malloc(3 * g_Width * g_Height);

  pthread_t threads[THREAD_COUNT];
  for (int i = 0; i < THREAD_COUNT; i++)
  {
    pthread_create(&threads[i], NULL, RenderLines, (void *)(intptr_t)i);
  }
  for (int i = 0; i < THREAD_COUNT; i++)
  {
    pthread_join(threads[i], NULL);
  }

  printf("P6\n%d %d\n255\n", g_Width, g_Height);
  fwrite(g_Image, 3, g_Width * g_Height, stdout);
  return ferror(stdout) ? EXIT_FAILURE : EXIT_SUCCESS;
}
