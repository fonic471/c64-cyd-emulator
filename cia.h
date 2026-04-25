#ifndef CIA_H
#define CIA_H

#include <Arduino.h>

class CIA {
public:
    uint8_t registers[16];
    
    // Timers
    uint16_t timer_a;
    uint16_t timer_b;
    uint16_t timer_a_latch;
    uint16_t timer_b_latch;
    
    CIA();
    void reset();
    
    uint8_t read_register(uint8_t reg);
    void write_register(uint8_t reg, uint8_t value);
    
    void step(int cycles);
    
private:
    bool timer_a_running;
    bool timer_b_running;
};

#endif
