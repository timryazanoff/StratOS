#ifndef PCI_H
#define PCI_H

#include <types.h>

typedef struct {
    uint8_t bus;
    uint8_t device;
    uint8_t function;
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t class_code;
    uint8_t subclass;
    uint8_t prog_if;
    uint8_t header_type;
} pci_device_t;

#define PCI_MAX_DEVICES 64

void pci_init(void);
uint32_t pci_read_config(uint8_t bus, uint8_t device, uint8_t func, uint8_t reg);
void pci_write_config(uint8_t bus, uint8_t device, uint8_t func, uint8_t reg, uint32_t val);
const pci_device_t* pci_find_device(uint8_t class_code, uint8_t subclass);
int pci_get_device_count(void);
const pci_device_t* pci_get_device(int index);

#endif