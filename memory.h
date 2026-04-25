#ifndef MEMORY_H
#define MEMORY_H

#include <Arduino.h>
#include <FS.h>

class VIC_II;
class CIA;

class Memory {
public:
    // 64K RAM
    uint8_t ram[0x10000];
    
    // ROMs
    uint8_t* basic_rom;   // 8K at $A000-$BFFF
    uint8_t* kernal_rom;  // 8K at $E000-$FFFF
    uint8_t* char_rom;    // 4K at $D000-$DFFF (when mapped)
    
    // Color RAM (1K, only lower 4 bits used)
    uint8_t color_ram[0x0400];
    
    // Chip references
    VIC_II* vic;
    CIA* cia1;
    CIA* cia2;
    
    Memory();
    ~Memory();
    
    void init();
    void load_roms();
    bool load_roms_from_sd(fs::FS &fs);  // Load ROMs from SD card
    
    uint8_t read(uint16_t addr, uint8_t port_data);
    void write(uint16_t addr, uint8_t value, uint8_t port_data);
    
private:
    bool is_basic_mapped(uint8_t port_data);
    bool is_kernal_mapped(uint8_t port_data);
    bool is_io_mapped(uint8_t port_data);
    bool is_char_mapped(uint8_t port_data);
};

#endif
