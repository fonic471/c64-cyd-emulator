#include "memory.h"
#include "vic_ii.h"
#include "cia.h"
#include "roms.h"

Memory::Memory() {
    basic_rom = nullptr;
    kernal_rom = nullptr;
    char_rom = nullptr;
    vic = nullptr;
    cia1 = nullptr;
    cia2 = nullptr;
}

Memory::~Memory() {
    if (basic_rom) delete[] basic_rom;
    if (kernal_rom) delete[] kernal_rom;
    if (char_rom) delete[] char_rom;
}

void Memory::init() {
    // Clear RAM
    memset(ram, 0, sizeof(ram));
    memset(color_ram, 0, sizeof(color_ram));
    
    // Allocate ROM space
    basic_rom = new uint8_t[0x2000];   // 8K
    kernal_rom = new uint8_t[0x2000];  // 8K
    char_rom = new uint8_t[0x1000];    // 4K
    
    load_roms();
}

void Memory::load_roms() {
    // ROMs will be loaded from SD card
    // This is now just a placeholder - actual loading in load_roms_from_sd()
    Serial.println("Waiting for SD card ROM loading...");
}

bool Memory::load_roms_from_sd(fs::FS &fs) {
    Serial.println("\nLoading ROMs from SD card...");
    
    // Try with and without leading slash
    // Load BASIC ROM
    File file = fs.open("/basic.bin", FILE_READ);
    if (!file) {
        file = fs.open("basic.bin", FILE_READ);
    }
    if (!file) {
        Serial.println("ERROR: Cannot open basic.bin");
        return false;
    }
    if (file.size() != 0x2000) {
        Serial.printf("ERROR: basic.bin wrong size (%d bytes, expected 8192)\n", file.size());
        file.close();
        return false;
    }
    file.read(basic_rom, 0x2000);
    file.close();
    Serial.printf("  BASIC ROM loaded: 0x%02X 0x%02X 0x%02X 0x%02X...\n", 
                  basic_rom[0], basic_rom[1], basic_rom[2], basic_rom[3]);
    
    // Load KERNAL ROM
    file = fs.open("/kernal.bin", FILE_READ);
    if (!file) {
        file = fs.open("kernal.bin", FILE_READ);
    }
    if (!file) {
        Serial.println("ERROR: Cannot open kernal.bin");
        return false;
    }
    if (file.size() != 0x2000) {
        Serial.printf("ERROR: kernal.bin wrong size (%d bytes, expected 8192)\n", file.size());
        file.close();
        return false;
    }
    file.read(kernal_rom, 0x2000);
    file.close();
    Serial.printf("  KERNAL ROM loaded: 0x%02X 0x%02X 0x%02X 0x%02X...\n", 
                  kernal_rom[0], kernal_rom[1], kernal_rom[2], kernal_rom[3]);
    
    // Load Character ROM
    file = fs.open("/char.bin", FILE_READ);
    if (!file) {
        file = fs.open("char.bin", FILE_READ);
    }
    if (!file) {
        Serial.println("ERROR: Cannot open char.bin");
        return false;
    }
    if (file.size() != 0x1000) {
        Serial.printf("ERROR: char.bin wrong size (%d bytes, expected 4096)\n", file.size());
        file.close();
        return false;
    }
    file.read(char_rom, 0x1000);
    file.close();
    Serial.printf("  CHAR ROM loaded: 0x%02X 0x%02X 0x%02X 0x%02X...\n", 
                  char_rom[0], char_rom[1], char_rom[2], char_rom[3]);
    
    Serial.println("All ROMs loaded successfully from SD card!\n");
    return true;
}

bool Memory::is_basic_mapped(uint8_t port_data) {
    // BASIC ROM mapped when bits 0-1 = 11
    return (port_data & 0x03) == 0x03;
}

bool Memory::is_kernal_mapped(uint8_t port_data) {
    // KERNAL ROM mapped when bit 1 = 1
    return (port_data & 0x02) != 0;
}

bool Memory::is_io_mapped(uint8_t port_data) {
    // I/O mapped when bit 2 = 1 and bit 0 = 1
    return (port_data & 0x07) >= 0x05;
}

bool Memory::is_char_mapped(uint8_t port_data) {
    // Character ROM mapped when bit 2 = 0 and bits 0-1 != 00
    return ((port_data & 0x04) == 0) && ((port_data & 0x03) != 0);
}

uint8_t Memory::read(uint16_t addr, uint8_t port_data) {
    // Handle memory mapping based on address and port configuration
    
    if (addr < 0xA000) {
        // $0000-$9FFF: Always RAM
        return ram[addr];
    }
    else if (addr < 0xC000) {
        // $A000-$BFFF: BASIC ROM or RAM
        if (is_basic_mapped(port_data)) {
            return basic_rom[addr - 0xA000];
        }
        return ram[addr];
    }
    else if (addr < 0xD000) {
        // $C000-$CFFF: Always RAM
        return ram[addr];
    }
    else if (addr < 0xE000) {
        // $D000-$DFFF: I/O, Character ROM, or RAM
        if (is_io_mapped(port_data)) {
            // I/O area
            if (addr < 0xD400) {
                // $D000-$D3FF: VIC-II registers (mirrored)
                if (vic) {
                    return vic->read_register(addr & 0x3F);
                }
                return 0xFF;
            }
            else if (addr < 0xD800) {
                // $D400-$D7FF: SID registers (mirrored)
                // For now, return 0xFF (SID not implemented yet)
                return 0xFF;
            }
            else if (addr < 0xDC00) {
                // $D800-$DBFF: Color RAM
                return color_ram[addr - 0xD800] | 0xF0;  // Upper 4 bits always 1
            }
            else if (addr < 0xDD00) {
                // $DC00-$DCFF: CIA1 registers
                if (cia1) {
                    return cia1->read_register(addr & 0x0F);
                }
                return 0xFF;
            }
            else if (addr < 0xDE00) {
                // $DD00-$DDFF: CIA2 registers
                if (cia2) {
                    return cia2->read_register(addr & 0x0F);
                }
                return 0xFF;
            }
            else {
                // $DE00-$DFFF: I/O expansion area
                return 0xFF;
            }
        }
        else if (is_char_mapped(port_data)) {
            // Character ROM
            return char_rom[addr - 0xD000];
        }
        else {
            // RAM
            return ram[addr];
        }
    }
    else {
        // $E000-$FFFF: KERNAL ROM or RAM
        if (is_kernal_mapped(port_data)) {
            return kernal_rom[addr - 0xE000];
        }
        return ram[addr];
    }
}

void Memory::write(uint16_t addr, uint8_t value, uint8_t port_data) {
    // Writes always go to RAM, except for I/O area
    
    if (addr >= 0xD000 && addr < 0xE000 && is_io_mapped(port_data)) {
        // I/O area
        if (addr < 0xD400) {
            // $D000-$D3FF: VIC-II registers
            if (vic) {
                vic->write_register(addr & 0x3F, value);
            }
        }
        else if (addr < 0xD800) {
            // $D400-$D7FF: SID registers
            // SID not implemented yet
        }
        else if (addr < 0xDC00) {
            // $D800-$DBFF: Color RAM
            color_ram[addr - 0xD800] = value & 0x0F;  // Only lower 4 bits
        }
        else if (addr < 0xDD00) {
            // $DC00-$DCFF: CIA1 registers
            if (cia1) {
                cia1->write_register(addr & 0x0F, value);
            }
        }
        else if (addr < 0xDE00) {
            // $DD00-$DDFF: CIA2 registers
            if (cia2) {
                cia2->write_register(addr & 0x0F, value);
            }
        }
        // else: I/O expansion area (ignored)
    }
    else {
        // Write to RAM
        ram[addr] = value;
    }
}
