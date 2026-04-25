#include "vic_ii.h"
#include "memory.h"
#include "cpu_6510.h"

// C64 color palette in BGR565 format (some CYD displays use BGR instead of RGB)
const uint16_t VIC_II::palette[16] = {
    0x0000,  // 0: Black
    0xFFFF,  // 1: White  
    0x0011,  // 2: Red (was 0x8800, swapped R and B)
    0xFFE0,  // 3: Cyan (was 0x0CFF, swapped)
    0x1F17,  // 4: Purple (was 0xC22F, swapped)
    0x05C0,  // 5: Green (stays same, pure green)
    0xA000,  // 6: Blue (was 0x0014, swapped)
    0x07FF,  // 7: Yellow (was 0xFFE0, swapped)
    0x04E5,  // 8: Orange (was 0xC520, swapped)
    0x00C6,  // 9: Brown (was 0x6200, swapped)
    0x001F,  // 10: Light red (was 0xFC00, swapped)
    0x8C63,  // 11: Dark grey (was 0x3186, swapped)
    0x5B6D,  // 12: Medium grey (was 0x6B4D, swapped)
    0xF39F,  // 13: Light green (was 0x9FF9, swapped)
    0xF807,  // 14: Light blue (was 0x039F, swapped)
    0xEAAD   // 15: Light grey (was 0xAD75, swapped)
};

VIC_II::VIC_II(Memory* memory, CPU6510* processor) : mem(memory), cpu(processor) {
    framebuffer = new uint8_t[SCREEN_WIDTH * SCREEN_HEIGHT];
    reset();
}

VIC_II::~VIC_II() {
    delete[] framebuffer;
}

void VIC_II::init() {
    memset(framebuffer, 0, SCREEN_WIDTH * SCREEN_HEIGHT);
}

void VIC_II::reset() {
    memset(registers, 0, sizeof(registers));
    raster_line = 0;
    raster_compare = 0;
    
    // Default register values
    registers[0x11] = 0x1B;  // Control register 1
    registers[0x16] = 0x08;  // Control register 2
    registers[0x18] = 0x14;  // Memory pointers
    registers[0x19] = 0x00;  // Interrupt register
    registers[0x1A] = 0x00;  // Interrupt mask
    
    init();
}

uint8_t VIC_II::read_register(uint8_t reg) {
    reg &= 0x3F;  // Only 64 registers
    
    switch (reg) {
        case 0x11:  // Control register 1
            return (registers[0x11] & 0x7F) | ((raster_line & 0x100) >> 1);
        
        case 0x12:  // Raster counter
            return raster_line & 0xFF;
        
        case 0x19:  // Interrupt register
            return registers[0x19];
        
        case 0x1E:  // Sprite-sprite collision
        case 0x1F:  // Sprite-background collision
            {
                uint8_t val = registers[reg];
                registers[reg] = 0;  // Clear on read
                return val;
            }
        
        default:
            if (reg < 0x2F) {
                return registers[reg];
            }
            return 0xFF;  // Unused registers
    }
}

void VIC_II::write_register(uint8_t reg, uint8_t value) {
    reg &= 0x3F;
    
    switch (reg) {
        case 0x11:  // Control register 1
            registers[0x11] = value & 0x7F;
            raster_compare = (raster_compare & 0xFF) | ((value & 0x80) << 1);
            break;
        
        case 0x12:  // Raster compare
            raster_compare = (raster_compare & 0x100) | value;
            break;
        
        case 0x19:  // Interrupt register (write to clear)
            registers[0x19] &= ~(value & 0x0F);
            if (registers[0x19] == 0) {
                cpu->clear_irq();
            }
            break;
        
        case 0x1A:  // Interrupt mask
            registers[0x1A] = value & 0x0F;
            break;
        
        default:
            if (reg < 0x2F) {
                registers[reg] = value;
            }
            break;
    }
}

uint16_t VIC_II::get_video_matrix_base() {
    // VIC bank 0 (default), video matrix typically at $0400
    uint16_t bank = 0x0000;
    uint16_t offset = (registers[0x18] >> 4) * 0x400;
    
    // Default screen RAM at $0400
    if (offset == 0x0000) {
        offset = 0x0400;
    }
    
    return bank + offset;
}

uint16_t VIC_II::get_char_data_base() {
    // VIC bank is always 0 for now (default C64 configuration)
    // Character ROM is at $1000-$1FFF in VIC space = $D000-$DFFF in CPU space
    uint16_t bank = 0x0000;  // Bank 0 (controlled by CIA2, default = 0)
    uint16_t offset = (registers[0x18] & 0x0E) * 0x400;  // FIX: Use 0x400, not 0x800!
    
    // Default char ROM location in VIC bank 0
    if (offset == 0x0000) {
        offset = 0x1000;  // Character ROM at $1000 in VIC space
    }
    
    return bank + offset;
}

uint16_t VIC_II::get_bitmap_base() {
    uint16_t bank = (~registers[0x00] & 0x03) * 0x4000;
    uint16_t offset = (registers[0x18] & 0x08) * 0x400;
    return bank + offset;
}

bool VIC_II::is_bitmap_mode() {
    return (registers[0x11] & 0x20) != 0;
}

bool VIC_II::is_multicolor_mode() {
    return (registers[0x16] & 0x10) != 0;
}

bool VIC_II::is_extended_color_mode() {
    return (registers[0x11] & 0x40) != 0;
}

uint8_t VIC_II::get_color(uint8_t index) {
    return index & 0x0F;
}

void VIC_II::step_raster() {
    raster_line++;
    
    // PAL timing: 312 lines total
    if (raster_line >= 312) {
        raster_line = 0;
    }
    
    // Render visible lines
    if (raster_line < SCREEN_HEIGHT) {
        render_line(raster_line);
    }
}

bool VIC_II::check_raster_irq() {
    if (raster_line == raster_compare) {
        // Trigger raster IRQ
        registers[0x19] |= 0x01;  // Set raster IRQ flag
        
        // Check if IRQ is enabled
        if (registers[0x1A] & 0x01) {
            registers[0x19] |= 0x80;  // Set IRQ flag
            cpu->trigger_irq();
            return true;
        }
    }
    return false;
}

void VIC_II::render_line(int line) {
    if (is_bitmap_mode()) {
        render_bitmap_line(line);
    } else {
        if (is_multicolor_mode()) {
            render_multicolor_text_line(line);
        } else {
            render_text_line(line);
        }
    }
    
    // Sprites rendered on top
    render_sprites(line);
}

void VIC_II::render_text_line(int line) {
    uint16_t video_matrix = get_video_matrix_base();
    uint16_t char_data = get_char_data_base();
    uint8_t border_color = registers[0x20] & 0x0F;
    uint8_t background_color = registers[0x21] & 0x0F;
    
    int char_line = line / 8;  // Which character row
    int pixel_line = line % 8;  // Which line within character
    
    // DEBUG for first line only
    static bool debug_printed = false;
    
    for (int x = 0; x < 40; x++) {
        // Get character and color from screen RAM
        uint8_t char_code = mem->ram[video_matrix + char_line * 40 + x];
        uint8_t color = mem->color_ram[char_line * 40 + x] & 0x0F;
        
        // Read character bitmap DIRECTLY from character ROM
        uint16_t rom_offset = (char_data == 0x1000) ? 0 : (char_data - 0x1000);
        uint16_t rom_addr = rom_offset + char_code * 8 + pixel_line;
        uint8_t char_byte = mem->char_rom[rom_addr];
        
        // DEBUG: Print first 3 characters of first line
        if (!debug_printed && line == 0 && x < 3) {
            Serial.printf("Char %d: code=0x%02X, ROM[0x%04X]=0x%02X, video_matrix=0x%04X, char_data=0x%04X\n", 
                         x, char_code, rom_addr, char_byte, video_matrix, char_data);
            if (x == 2) {
                debug_printed = true;
                // Also show what SHOULD be there
                Serial.println("Expected: Char 0 should be 'C'=0x03, ROM[0x18]=0x3C");
            }
        }
        
        // Render 8 pixels
        for (int px = 0; px < 8; px++) {
            bool pixel = (char_byte & (0x80 >> px)) != 0;
            int screen_x = x * 8 + px;
            framebuffer[line * SCREEN_WIDTH + screen_x] = pixel ? color : background_color;
        }
    }
}

void VIC_II::render_multicolor_text_line(int line) {
    // Similar to text mode but with 4-color pixels
    uint16_t video_matrix = get_video_matrix_base();
    uint16_t char_data = get_char_data_base();
    uint8_t bg0 = get_color(registers[0x21]);
    uint8_t bg1 = get_color(registers[0x22]);
    uint8_t bg2 = get_color(registers[0x23]);
    
    int char_line = line / 8;
    int pixel_line = line % 8;
    
    for (int x = 0; x < 40; x++) {
        uint8_t char_code = mem->ram[video_matrix + char_line * 40 + x];
        uint8_t color = get_color(mem->color_ram[char_line * 40 + x]);
        
        // Read character bitmap DIRECTLY from character ROM
        uint16_t rom_offset = (char_data == 0x1000) ? 0 : (char_data - 0x1000);
        uint8_t char_byte = mem->char_rom[rom_offset + char_code * 8 + pixel_line];
        
        // Check if multicolor mode for this char
        bool mc = (color & 0x08) != 0;
        
        if (mc) {
            // Multicolor mode: 4 pixels, 2 bits each
            for (int px = 0; px < 4; px++) {
                uint8_t bits = (char_byte >> (6 - px * 2)) & 0x03;
                uint8_t pixel_color;
                
                switch (bits) {
                    case 0: pixel_color = bg0; break;
                    case 1: pixel_color = bg1; break;
                    case 2: pixel_color = bg2; break;
                    case 3: pixel_color = color & 0x07; break;
                }
                
                int screen_x = x * 8 + px * 2;
                framebuffer[line * SCREEN_WIDTH + screen_x] = pixel_color;
                framebuffer[line * SCREEN_WIDTH + screen_x + 1] = pixel_color;
            }
        } else {
            // Standard mode
            for (int px = 0; px < 8; px++) {
                bool pixel = (char_byte & (0x80 >> px)) != 0;
                int screen_x = x * 8 + px;
                framebuffer[line * SCREEN_WIDTH + screen_x] = pixel ? color : bg0;
            }
        }
    }
}

void VIC_II::render_bitmap_line(int line) {
    // Bitmap mode rendering (simplified)
    uint16_t bitmap_base = get_bitmap_base();
    uint16_t video_matrix = get_video_matrix_base();
    
    for (int x = 0; x < 40; x++) {
        int byte_offset = line * 40 + x;
        uint8_t bitmap_byte = mem->ram[bitmap_base + byte_offset];
        uint8_t color_data = mem->ram[video_matrix + (line / 8) * 40 + x];
        uint8_t fg_color = get_color(color_data >> 4);
        uint8_t bg_color = get_color(color_data & 0x0F);
        
        for (int px = 0; px < 8; px++) {
            bool pixel = (bitmap_byte & (0x80 >> px)) != 0;
            int screen_x = x * 8 + px;
            framebuffer[line * SCREEN_WIDTH + screen_x] = pixel ? fg_color : bg_color;
        }
    }
}

void VIC_II::render_sprites(int line) {
    // Simplified sprite rendering
    for (int sprite = 0; sprite < 8; sprite++) {
        // Check if sprite enabled
        if (!(registers[0x15] & (1 << sprite))) {
            continue;
        }
        
        // Get sprite position
        int sprite_y = registers[1 + sprite * 2];
        
        // Check if sprite is on this line
        if (line < sprite_y || line >= sprite_y + 21) {
            continue;
        }
        
        // Sprite rendering would go here
        // Skipped for brevity in demo mode
    }
}

void VIC_II::render_frame() {
    for (int line = 0; line < SCREEN_HEIGHT; line++) {
        render_line(line);
    }
}
