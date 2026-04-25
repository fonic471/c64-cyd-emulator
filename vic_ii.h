#ifndef VIC_II_H
#define VIC_II_H

#include <Arduino.h>

class Memory;
class CPU6510;

class VIC_II {
public:
    // VIC-II registers
    uint8_t registers[64];
    
    // Screen dimensions
    static const int SCREEN_WIDTH = 320;
    static const int SCREEN_HEIGHT = 200;
    static const int BORDER_WIDTH = 24;
    static const int BORDER_HEIGHT = 50;
    
    // Raster
    uint16_t raster_line;
    uint16_t raster_compare;
    
    // Frame buffer (320x200, 16 colors)
    uint8_t* framebuffer;
    
    // Memory references
    Memory* mem;
    CPU6510* cpu;
    
    // Color palette (C64 colors in RGB565)
    static const uint16_t palette[16];
    
    VIC_II(Memory* memory, CPU6510* processor);
    ~VIC_II();
    
    void init();
    void reset();
    
    // Register access
    uint8_t read_register(uint8_t reg);
    void write_register(uint8_t reg, uint8_t value);
    
    // Rendering
    void render_line(int line);
    void render_frame();
    
    // Timing
    void step_raster();
    bool check_raster_irq();
    
private:
    // Video matrix base
    uint16_t get_video_matrix_base();
    uint16_t get_char_data_base();
    uint16_t get_bitmap_base();
    
    // Rendering modes
    void render_text_line(int line);
    void render_bitmap_line(int line);
    void render_multicolor_text_line(int line);
    void render_sprites(int line);
    
    // Helper functions
    uint8_t get_color(uint8_t index);
    bool is_bitmap_mode();
    bool is_multicolor_mode();
    bool is_extended_color_mode();
};

#endif
