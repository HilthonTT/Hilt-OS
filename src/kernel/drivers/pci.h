#pragma once

#include <stdbool.h>
#include <stdint.h>

// The bus where most devices of the computer are connected

typedef struct
{
  uint8_t Bus, Device, Function;
  uint16_t VendorId, DeviceId;
  uint8_t Class, Subclass;
} PCI_Device;

// Finds the devices
void PCI_Initialize(void);

// NULL if there are less devices
const PCI_Device *PCI_GetDevice(int index);

// What it is, for example "IDE controller"
const char *PCI_GetTypeName(const PCI_Device *device);

// NULL if we don't know it
const char *PCI_GetVendorName(const PCI_Device *device);
