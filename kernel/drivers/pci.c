#include <drivers/pci.h>
#include <graphics/gfx_text.h>
#include <arch/x86/io.h>

#define PCI_CONFIG_ADDRESS 0xCF8
#define PCI_CONFIG_DATA    0xCFC

static pci_device_t pci_devices[PCI_MAX_DEVICES];
static int pci_device_count = 0;

/* Low-level Config Read/Write */
uint32_t pci_read_config(uint8_t bus, uint8_t device, uint8_t func, uint8_t reg) {
    uint32_t address = (uint32_t)0x80000000 | 
                       ((uint32_t)bus << 16) | 
                       ((uint32_t)device << 11) | 
                       ((uint32_t)func << 8) | 
                       (reg & 0xFC); /* Dword aligned */
    outl(PCI_CONFIG_ADDRESS, address);
    return inl(PCI_CONFIG_DATA);
}

void pci_write_config(uint8_t bus, uint8_t device, uint8_t func, uint8_t reg, uint32_t val) {
    uint32_t address = (uint32_t)0x80000000 | 
                       ((uint32_t)bus << 16) | 
                       ((uint32_t)device << 11) | 
                       ((uint32_t)func << 8) | 
                       (reg & 0xFC);
    outl(PCI_CONFIG_ADDRESS, address);
    outl(PCI_CONFIG_DATA, val);
}

/* Boot Console Hex Printers */
static void print_hex16(uint16_t val) {
    char buf[5];
    for (int i = 3; i >= 0; i--) {
        uint8_t nibble = val & 0xF;
        buf[i] = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
        val >>= 4;
    }
    buf[4] = 0;
    gfx_write_string(buf);
}

/* Hardware Discovery Logic */
static void pci_check_function(uint8_t bus, uint8_t device, uint8_t func) {
    if (pci_device_count >= PCI_MAX_DEVICES) return;

    uint32_t reg0 = pci_read_config(bus, device, func, 0x00);
    uint16_t vendor_id = reg0 & 0xFFFF;
    
    if (vendor_id == 0xFFFF) return; /* Empty slot */

    uint16_t device_id = (reg0 >> 16) & 0xFFFF;
    
    uint32_t reg8 = pci_read_config(bus, device, func, 0x08);
    uint8_t class_code = (reg8 >> 24) & 0xFF;
    uint8_t subclass = (reg8 >> 16) & 0xFF;
    uint8_t prog_if = (reg8 >> 8) & 0xFF;
    
    uint32_t regC = pci_read_config(bus, device, func, 0x0C);
    uint8_t header_type = (regC >> 16) & 0xFF;

    pci_devices[pci_device_count].bus = bus;
    pci_devices[pci_device_count].device = device;
    pci_devices[pci_device_count].function = func;
    pci_devices[pci_device_count].vendor_id = vendor_id;
    pci_devices[pci_device_count].device_id = device_id;
    pci_devices[pci_device_count].class_code = class_code;
    pci_devices[pci_device_count].subclass = subclass;
    pci_devices[pci_device_count].prog_if = prog_if;
    pci_devices[pci_device_count].header_type = header_type;
    
    pci_device_count++;
}

static void pci_check_device(uint8_t bus, uint8_t device) {
    uint32_t reg0 = pci_read_config(bus, device, 0, 0x00);
    uint16_t vendor_id = reg0 & 0xFFFF;
    
    if (vendor_id == 0xFFFF) return;
    
    pci_check_function(bus, device, 0);
    
    uint32_t regC = pci_read_config(bus, device, 0, 0x0C);
    uint8_t header_type = (regC >> 16) & 0xFF;
    
    /* If multi-function device, check remaining functions */
    if ((header_type & 0x80) != 0) {
        for (uint8_t func = 1; func < 8; func++) {
            pci_check_function(bus, device, func);
        }
    }
}

void pci_init(void) {
    pci_device_count = 0;
    
    /* Scan Bus 0 (Host bridge, ISA, IDE, VGA, Audio usually live here) */
    for (uint16_t device = 0; device < 32; device++) {
        pci_check_device(0, (uint8_t)device);
    }
    
    gfx_write_string("PCI: Enumerated hardware:\n");
    for (int i = 0; i < pci_device_count; i++) {
        gfx_write_string("  [");
        print_hex16(pci_devices[i].vendor_id);
        gfx_write_string(":");
        print_hex16(pci_devices[i].device_id);
        gfx_write_string("] Class ");
        print_hex16((pci_devices[i].class_code << 8) | pci_devices[i].subclass);
        gfx_write_string("\n");
    }
}

/* API for future drivers to find their specific hardware */
const pci_device_t* pci_find_device(uint8_t class_code, uint8_t subclass) {
    for (int i = 0; i < pci_device_count; i++) {
        if (pci_devices[i].class_code == class_code && pci_devices[i].subclass == subclass) {
            return &pci_devices[i];
        }
    }
    return 0;
}

int pci_get_device_count(void) { return pci_device_count; }

const pci_device_t* pci_get_device(int index) {
    if (index < 0 || index >= pci_device_count) return 0;
    return &pci_devices[index];
}