#include "cia.h"

CIA::CIA() {
    reset();
}

void CIA::reset() {
    memset(registers, 0, sizeof(registers));
    timer_a = 0xFFFF;
    timer_b = 0xFFFF;
    timer_a_latch = 0xFFFF;
    timer_b_latch = 0xFFFF;
    timer_a_running = false;
    timer_b_running = false;
}

uint8_t CIA::read_register(uint8_t reg) {
    reg &= 0x0F;
    
    switch (reg) {
        case 0x00:  // Data Port A
        case 0x01:  // Data Port B
            return registers[reg];
        
        case 0x04:  // Timer A Low
            return timer_a & 0xFF;
        
        case 0x05:  // Timer A High
            return timer_a >> 8;
        
        case 0x06:  // Timer B Low
            return timer_b & 0xFF;
        
        case 0x07:  // Timer B High
            return timer_b >> 8;
        
        case 0x0D:  // Interrupt Control Register
            {
                uint8_t val = registers[0x0D];
                registers[0x0D] = 0;  // Clear on read
                return val;
            }
        
        default:
            return registers[reg];
    }
}

void CIA::write_register(uint8_t reg, uint8_t value) {
    reg &= 0x0F;
    
    switch (reg) {
        case 0x00:  // Data Port A
        case 0x01:  // Data Port B
        case 0x02:  // Data Direction A
        case 0x03:  // Data Direction B
            registers[reg] = value;
            break;
        
        case 0x04:  // Timer A Low Latch
            timer_a_latch = (timer_a_latch & 0xFF00) | value;
            break;
        
        case 0x05:  // Timer A High Latch
            timer_a_latch = (timer_a_latch & 0x00FF) | (value << 8);
            if (!timer_a_running) {
                timer_a = timer_a_latch;
            }
            break;
        
        case 0x06:  // Timer B Low Latch
            timer_b_latch = (timer_b_latch & 0xFF00) | value;
            break;
        
        case 0x07:  // Timer B High Latch
            timer_b_latch = (timer_b_latch & 0x00FF) | (value << 8);
            if (!timer_b_running) {
                timer_b = timer_b_latch;
            }
            break;
        
        case 0x0E:  // Control Register A
            registers[0x0E] = value;
            timer_a_running = (value & 0x01) != 0;
            if (value & 0x10) {  // Force load
                timer_a = timer_a_latch;
            }
            break;
        
        case 0x0F:  // Control Register B
            registers[0x0F] = value;
            timer_b_running = (value & 0x01) != 0;
            if (value & 0x10) {  // Force load
                timer_b = timer_b_latch;
            }
            break;
        
        case 0x0D:  // Interrupt Control Register
            if (value & 0x80) {
                registers[0x0D] |= (value & 0x1F);  // Set bits
            } else {
                registers[0x0D] &= ~(value & 0x1F);  // Clear bits
            }
            break;
        
        default:
            registers[reg] = value;
            break;
    }
}

void CIA::step(int cycles) {
    // Update timers
    if (timer_a_running) {
        if (timer_a > cycles) {
            timer_a -= cycles;
        } else {
            timer_a = timer_a_latch;
            // Trigger interrupt if enabled
            if (registers[0x0D] & 0x01) {
                registers[0x0D] |= 0x81;  // Set timer A interrupt
            }
        }
    }
    
    if (timer_b_running) {
        if (timer_b > cycles) {
            timer_b -= cycles;
        } else {
            timer_b = timer_b_latch;
            // Trigger interrupt if enabled
            if (registers[0x0D] & 0x02) {
                registers[0x0D] |= 0x82;  // Set timer B interrupt
            }
        }
    }
}
