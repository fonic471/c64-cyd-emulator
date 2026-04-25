#ifndef CPU_6510_H
#define CPU_6510_H

#include <Arduino.h>

class Memory;

class CPU6510 {
public:
    // Registers
    uint8_t A;      // Accumulator
    uint8_t X;      // X register
    uint8_t Y;      // Y register
    uint8_t SP;     // Stack pointer
    uint16_t PC;    // Program counter
    
    // Status flags (P register)
    union {
        struct {
            uint8_t C : 1;  // Carry
            uint8_t Z : 1;  // Zero
            uint8_t I : 1;  // Interrupt disable
            uint8_t D : 1;  // Decimal mode
            uint8_t B : 1;  // Break
            uint8_t U : 1;  // Unused (always 1)
            uint8_t V : 1;  // Overflow
            uint8_t N : 1;  // Negative
        };
        uint8_t P;
    };
    
    // I/O port (6510-specific)
    uint8_t port_data;
    uint8_t port_direction;
    
    // Interrupt lines
    bool nmi_line;
    bool irq_line;
    bool prev_nmi;
    
    // Cycle counting
    uint32_t total_cycles;
    uint8_t cycles_remaining;
    
    Memory* mem;
    
    CPU6510(Memory* memory);
    void reset();
    void execute_instruction();
    uint8_t step();  // Returns cycles used
    
    // Interrupt handling
    void trigger_nmi();
    void trigger_irq();
    void clear_irq();
    
private:
    // Addressing modes
    uint16_t addr_immediate();
    uint16_t addr_zeropage();
    uint16_t addr_zeropage_x();
    uint16_t addr_zeropage_y();
    uint16_t addr_absolute();
    uint16_t addr_absolute_x(bool& page_crossed);
    uint16_t addr_absolute_y(bool& page_crossed);
    uint16_t addr_indirect_x();
    uint16_t addr_indirect_y(bool& page_crossed);
    uint16_t addr_relative();
    
    // Memory access
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t value);
    uint16_t read16(uint16_t addr);
    
    // Stack operations
    void push(uint8_t value);
    uint8_t pop();
    void push16(uint16_t value);
    uint16_t pop16();
    
    // Flag operations
    void set_nz(uint8_t value);
    void set_flag(uint8_t flag, bool value);
    
    // Instruction implementations
    void op_adc(uint16_t addr);
    void op_and(uint16_t addr);
    void op_asl(uint16_t addr);
    void op_asl_a();
    void op_bcc(uint16_t addr);
    void op_bcs(uint16_t addr);
    void op_beq(uint16_t addr);
    void op_bit(uint16_t addr);
    void op_bmi(uint16_t addr);
    void op_bne(uint16_t addr);
    void op_bpl(uint16_t addr);
    void op_brk();
    void op_bvc(uint16_t addr);
    void op_bvs(uint16_t addr);
    void op_cmp(uint16_t addr);
    void op_cpx(uint16_t addr);
    void op_cpy(uint16_t addr);
    void op_dec(uint16_t addr);
    void op_eor(uint16_t addr);
    void op_inc(uint16_t addr);
    void op_jmp(uint16_t addr);
    void op_jsr(uint16_t addr);
    void op_lda(uint16_t addr);
    void op_ldx(uint16_t addr);
    void op_ldy(uint16_t addr);
    void op_lsr(uint16_t addr);
    void op_lsr_a();
    void op_ora(uint16_t addr);
    void op_rol(uint16_t addr);
    void op_rol_a();
    void op_ror(uint16_t addr);
    void op_ror_a();
    void op_rti();
    void op_rts();
    void op_sbc(uint16_t addr);
    void op_sta(uint16_t addr);
    void op_stx(uint16_t addr);
    void op_sty(uint16_t addr);
    
    // Undocumented opcodes (for compatibility)
    void op_slo(uint16_t addr);
    void op_rla(uint16_t addr);
    void op_sre(uint16_t addr);
    void op_rra(uint16_t addr);
    void op_sax(uint16_t addr);
    void op_lax(uint16_t addr);
    void op_dcp(uint16_t addr);
    void op_isc(uint16_t addr);
};

#endif
