#include <Arduino.h>
#include <TFT_eSPI.h>
#include <SD.h>
#include <SPI.h>
#include "cpu_6510.h"
#include "memory.h"
#include "vic_ii.h"
#include "cia.h"

TFT_eSPI tft = TFT_eSPI();

#define SD_CS 5
#define SD_MOSI 23
#define SD_MISO 19
#define SD_SCK 18
#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240

Memory* memory;
CPU6510* cpu;
VIC_II* vic;
CIA* cia1;
CIA* cia2;

const uint32_t CPU_CLOCK = 985248;
const uint32_t CYCLES_PER_FRAME = CPU_CLOCK / 50;
const uint32_t CYCLES_PER_LINE = CYCLES_PER_FRAME / 312;

uint16_t* display_buffer = nullptr;
unsigned long last_frame_time = 0;
unsigned long frames = 0;
float fps = 0;

// Forward declaration
void render_to_display();

void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("\n=== C64 FINAL TEST ===\n");
    
    pinMode(21, OUTPUT);
    digitalWrite(21, HIGH);
    
    tft.init();
    tft.setRotation(2);
    tft.fillScreen(TFT_BLACK);
    
    // Initialize SD
    SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    if (!SD.begin(SD_CS)) {
        Serial.println("SD FAILED!");
        while(1);
    }
    
    display_buffer = (uint16_t*)malloc(SCREEN_WIDTH * 8 * 2);  // 8 lines at once
    if (!display_buffer) {
        Serial.println("Failed to allocate display buffer!");
        while(1);
    }
    
    memory = new Memory();
    memory->init();
    
    if (!memory->load_roms_from_sd(SD)) {
        Serial.println("ROM LOADING FAILED!");
        while(1);
    }
    
    cpu = new CPU6510(memory);
    vic = new VIC_II(memory, cpu);
    vic->init();
    cia1 = new CIA();
    cia2 = new CIA();
    
    memory->vic = vic;
    memory->cia1 = cia1;
    memory->cia2 = cia2;
    
    cpu->reset();
    vic->reset();
    
    // Set colors BEFORE rendering
    vic->registers[0x20] = 0x0E;  // Border
    vic->registers[0x21] = 0x06;  // Background
    
    // Write test text
    const uint8_t text[] = {0x03, 0x0F, 0x0D, 0x0D, 0x0F, 0x04, 0x0F, 0x12, 0x05}; // "COMMODORE"
    for (int i = 0; i < 9; i++) {
        memory->ram[0x0400 + i] = text[i];
        memory->color_ram[i] = 14;
    }
    
    // Render
    vic->render_frame();
    
    // Check framebuffer at LINE 20 (where characters actually are!)
    Serial.println("Framebuffer at line 20 (first character line):");
    Serial.print("  ");
    for (int x = 0; x < 72; x++) {  // 9 characters * 8 pixels
        Serial.printf("%X", vic->framebuffer[20 * 320 + x]);
    }
    Serial.println();
    Serial.println("\nExpected pattern for 'C' (first char):");
    Serial.println("  66EEEE66 (6=blue background, E=light blue foreground)");
    
    // Render to screen
    render_to_display();
    
    Serial.println("\n=== Starting C64 emulation ===\n");
    last_frame_time = millis();
}

void render_to_display() {
    uint8_t border_color = vic->registers[0x20] & 0x0F;
    
    tft.startWrite();
    tft.setAddrWindow(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    
    // Top border - push in batches of 8 lines
    for (int batch = 0; batch < 20; batch += 8) {
        int lines = min(8, 20 - batch);
        for (int y = 0; y < lines; y++) {
            for (int x = 0; x < SCREEN_WIDTH; x++) {
                display_buffer[y * SCREEN_WIDTH + x] = VIC_II::palette[border_color];
            }
        }
        tft.pushColors(display_buffer, SCREEN_WIDTH * lines);
    }
    
    // Character area - 8 lines at a time
    for (int batch = 0; batch < 200; batch += 8) {
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 320; x++) {
                uint8_t color_index = vic->framebuffer[(batch + y) * 320 + x];
                display_buffer[y * 320 + x] = VIC_II::palette[color_index];
            }
        }
        tft.pushColors(display_buffer, SCREEN_WIDTH * 8);
    }
    
    // Bottom border - push in batches
    for (int batch = 0; batch < 20; batch += 8) {
        int lines = min(8, 20 - batch);
        for (int y = 0; y < lines; y++) {
            for (int x = 0; x < SCREEN_WIDTH; x++) {
                display_buffer[y * SCREEN_WIDTH + x] = VIC_II::palette[border_color];
            }
        }
        tft.pushColors(display_buffer, SCREEN_WIDTH * lines);
    }
    
    tft.endWrite();
}

void loop() {
    static uint32_t cycles_this_frame = 0;
    static uint32_t line_cycles = 0;
    static bool frame_rendered = false;
    static unsigned long cpu_time = 0;
    static unsigned long render_time = 0;
    static unsigned long display_time = 0;
    
    unsigned long t1 = micros();
    uint8_t cycles = cpu->step();
    cpu_time += micros() - t1;
    
    cycles_this_frame += cycles;
    line_cycles += cycles;
    
    cia1->step(cycles);
    cia2->step(cycles);
    
    if (line_cycles >= CYCLES_PER_LINE) {
        line_cycles -= CYCLES_PER_LINE;
        vic->step_raster();
        vic->check_raster_irq();
    }
    
    if (cycles_this_frame >= CYCLES_PER_FRAME) {
        cycles_this_frame -= CYCLES_PER_FRAME;
        
        if (!frame_rendered) {
            unsigned long t2 = micros();
            vic->render_frame();
            render_time += micros() - t2;
            
            // Frame skipping - only push to display every 2nd frame
            static int frame_skip = 0;
            if (frame_skip++ % 2 == 0) {
                unsigned long t3 = micros();
                render_to_display();
                display_time += micros() - t3;
            }
            
            frames++;
            if (millis() - last_frame_time >= 1000) {
                fps = frames * 1000.0 / (millis() - last_frame_time);
                Serial.printf("FPS: %.1f | PC: 0x%04X\n", fps, cpu->PC);
                Serial.printf("  CPU: %lu ms, Render: %lu ms, Display: %lu ms\n", 
                             cpu_time/1000, render_time/1000, display_time/1000);
                frames = 0;
                cpu_time = render_time = display_time = 0;
                last_frame_time = millis();
            }
            
            frame_rendered = true;
        }
    } else {
        frame_rendered = false;
    }
    
    if (cycles_this_frame % 1000 == 0) {
        yield();
    }
}
