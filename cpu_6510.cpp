#include "cpu_6510.h"
#include "memory.h"

CPU6510::CPU6510(Memory* memory) : mem(memory) {
    reset();
}

void CPU6510::reset() {
    A = 0;
    X = 0;
    Y = 0;
    SP = 0xFD;
    P = 0x24;  // Interrupt disable and unused bit set
    
    // Read reset vector
    PC = read16(0xFFFC);
    
    port_data = 0x37;  // Default: all ROMs mapped in
    port_direction = 0x2F;
    
    nmi_line = false;
    irq_line = false;
    prev_nmi = false;
    
    total_cycles = 0;
    cycles_remaining = 0;
}

uint8_t CPU6510::read(uint16_t addr) {
    // Handle processor port
    if (addr == 0x0000) {
        return port_direction;
    } else if (addr == 0x0001) {
        return port_data;
    }
    return mem->read(addr, port_data);
}

void CPU6510::write(uint16_t addr, uint8_t value) {
    // Handle processor port
    if (addr == 0x0000) {
        port_direction = value;
    } else if (addr == 0x0001) {
        port_data = value;
    } else {
        mem->write(addr, value, port_data);
    }
}

uint16_t CPU6510::read16(uint16_t addr) {
    uint8_t lo = read(addr);
    uint8_t hi = read(addr + 1);
    return (hi << 8) | lo;
}

void CPU6510::push(uint8_t value) {
    write(0x0100 + SP, value);
    SP--;
}

uint8_t CPU6510::pop() {
    SP++;
    return read(0x0100 + SP);
}

void CPU6510::push16(uint16_t value) {
    push(value >> 8);
    push(value & 0xFF);
}

uint16_t CPU6510::pop16() {
    uint8_t lo = pop();
    uint8_t hi = pop();
    return (hi << 8) | lo;
}

void CPU6510::set_nz(uint8_t value) {
    Z = (value == 0);
    N = (value & 0x80) != 0;
}

void CPU6510::trigger_nmi() {
    nmi_line = true;
}

void CPU6510::trigger_irq() {
    irq_line = true;
}

void CPU6510::clear_irq() {
    irq_line = false;
}

// Addressing modes
uint16_t CPU6510::addr_immediate() {
    return PC++;
}

uint16_t CPU6510::addr_zeropage() {
    return read(PC++);
}

uint16_t CPU6510::addr_zeropage_x() {
    return (read(PC++) + X) & 0xFF;
}

uint16_t CPU6510::addr_zeropage_y() {
    return (read(PC++) + Y) & 0xFF;
}

uint16_t CPU6510::addr_absolute() {
    uint16_t addr = read16(PC);
    PC += 2;
    return addr;
}

uint16_t CPU6510::addr_absolute_x(bool& page_crossed) {
    uint16_t base = read16(PC);
    PC += 2;
    uint16_t addr = base + X;
    page_crossed = (base & 0xFF00) != (addr & 0xFF00);
    return addr;
}

uint16_t CPU6510::addr_absolute_y(bool& page_crossed) {
    uint16_t base = read16(PC);
    PC += 2;
    uint16_t addr = base + Y;
    page_crossed = (base & 0xFF00) != (addr & 0xFF00);
    return addr;
}

uint16_t CPU6510::addr_indirect_x() {
    uint8_t base = read(PC++);
    uint8_t ptr = (base + X) & 0xFF;
    uint8_t lo = read(ptr);
    uint8_t hi = read((ptr + 1) & 0xFF);
    return (hi << 8) | lo;
}

uint16_t CPU6510::addr_indirect_y(bool& page_crossed) {
    uint8_t ptr = read(PC++);
    uint8_t lo = read(ptr);
    uint8_t hi = read((ptr + 1) & 0xFF);
    uint16_t base = (hi << 8) | lo;
    uint16_t addr = base + Y;
    page_crossed = (base & 0xFF00) != (addr & 0xFF00);
    return addr;
}

uint16_t CPU6510::addr_relative() {
    int8_t offset = (int8_t)read(PC++);
    return PC + offset;
}

// ALU operations
void CPU6510::op_adc(uint16_t addr) {
    uint8_t value = read(addr);
    uint16_t result = A + value + (C ? 1 : 0);
    
    if (D) {
        // Decimal mode
        uint16_t al = (A & 0x0F) + (value & 0x0F) + (C ? 1 : 0);
        if (al > 9) al += 6;
        uint16_t ah = (A >> 4) + (value >> 4) + (al > 15 ? 1 : 0);
        
        Z = ((result & 0xFF) == 0);
        N = (ah & 0x08) != 0;
        V = ((~(A ^ value) & (A ^ (ah << 4))) & 0x80) != 0;
        
        if (ah > 9) ah += 6;
        C = (ah > 15);
        A = ((ah << 4) | (al & 0x0F)) & 0xFF;
    } else {
        // Binary mode
        V = ((~(A ^ value) & (A ^ result)) & 0x80) != 0;
        C = (result > 0xFF);
        A = result & 0xFF;
        set_nz(A);
    }
}

void CPU6510::op_sbc(uint16_t addr) {
    uint8_t value = read(addr);
    uint16_t result = A - value - (C ? 0 : 1);
    
    if (D) {
        // Decimal mode
        uint16_t al = (A & 0x0F) - (value & 0x0F) - (C ? 0 : 1);
        if ((int16_t)al < 0) al = ((al - 6) & 0x0F) - 0x10;
        uint16_t ah = (A >> 4) - (value >> 4) + ((int16_t)al < 0 ? -1 : 0);
        
        Z = ((result & 0xFF) == 0);
        N = (result & 0x80) != 0;
        V = (((A ^ value) & (A ^ result)) & 0x80) != 0;
        
        if ((int16_t)ah < 0) ah = ((ah - 6) & 0x0F) - 0x10;
        C = ((int16_t)result >= 0);
        A = ((ah << 4) | (al & 0x0F)) & 0xFF;
    } else {
        // Binary mode
        V = (((A ^ value) & (A ^ result)) & 0x80) != 0;
        C = ((int16_t)result >= 0);
        A = result & 0xFF;
        set_nz(A);
    }
}

void CPU6510::op_and(uint16_t addr) {
    A &= read(addr);
    set_nz(A);
}

void CPU6510::op_ora(uint16_t addr) {
    A |= read(addr);
    set_nz(A);
}

void CPU6510::op_eor(uint16_t addr) {
    A ^= read(addr);
    set_nz(A);
}

// Shift and rotate
void CPU6510::op_asl(uint16_t addr) {
    uint8_t value = read(addr);
    C = (value & 0x80) != 0;
    value <<= 1;
    write(addr, value);
    set_nz(value);
}

void CPU6510::op_asl_a() {
    C = (A & 0x80) != 0;
    A <<= 1;
    set_nz(A);
}

void CPU6510::op_lsr(uint16_t addr) {
    uint8_t value = read(addr);
    C = (value & 0x01) != 0;
    value >>= 1;
    write(addr, value);
    set_nz(value);
}

void CPU6510::op_lsr_a() {
    C = (A & 0x01) != 0;
    A >>= 1;
    set_nz(A);
}

void CPU6510::op_rol(uint16_t addr) {
    uint8_t value = read(addr);
    uint8_t old_carry = C ? 1 : 0;
    C = (value & 0x80) != 0;
    value = (value << 1) | old_carry;
    write(addr, value);
    set_nz(value);
}

void CPU6510::op_rol_a() {
    uint8_t old_carry = C ? 1 : 0;
    C = (A & 0x80) != 0;
    A = (A << 1) | old_carry;
    set_nz(A);
}

void CPU6510::op_ror(uint16_t addr) {
    uint8_t value = read(addr);
    uint8_t old_carry = C ? 0x80 : 0;
    C = (value & 0x01) != 0;
    value = (value >> 1) | old_carry;
    write(addr, value);
    set_nz(value);
}

void CPU6510::op_ror_a() {
    uint8_t old_carry = C ? 0x80 : 0;
    C = (A & 0x01) != 0;
    A = (A >> 1) | old_carry;
    set_nz(A);
}

// Compare operations
void CPU6510::op_cmp(uint16_t addr) {
    uint8_t value = read(addr);
    uint16_t result = A - value;
    C = (A >= value);
    set_nz(result & 0xFF);
}

void CPU6510::op_cpx(uint16_t addr) {
    uint8_t value = read(addr);
    uint16_t result = X - value;
    C = (X >= value);
    set_nz(result & 0xFF);
}

void CPU6510::op_cpy(uint16_t addr) {
    uint8_t value = read(addr);
    uint16_t result = Y - value;
    C = (Y >= value);
    set_nz(result & 0xFF);
}

// Load operations
void CPU6510::op_lda(uint16_t addr) {
    A = read(addr);
    set_nz(A);
}

void CPU6510::op_ldx(uint16_t addr) {
    X = read(addr);
    set_nz(X);
}

void CPU6510::op_ldy(uint16_t addr) {
    Y = read(addr);
    set_nz(Y);
}

// Store operations
void CPU6510::op_sta(uint16_t addr) {
    write(addr, A);
}

void CPU6510::op_stx(uint16_t addr) {
    write(addr, X);
}

void CPU6510::op_sty(uint16_t addr) {
    write(addr, Y);
}

// Increment/Decrement
void CPU6510::op_inc(uint16_t addr) {
    uint8_t value = read(addr) + 1;
    write(addr, value);
    set_nz(value);
}

void CPU6510::op_dec(uint16_t addr) {
    uint8_t value = read(addr) - 1;
    write(addr, value);
    set_nz(value);
}

// Branch operations
void CPU6510::op_bcc(uint16_t addr) {
    if (!C) {
        cycles_remaining++;
        if ((PC & 0xFF00) != (addr & 0xFF00)) cycles_remaining++;
        PC = addr;
    }
}

void CPU6510::op_bcs(uint16_t addr) {
    if (C) {
        cycles_remaining++;
        if ((PC & 0xFF00) != (addr & 0xFF00)) cycles_remaining++;
        PC = addr;
    }
}

void CPU6510::op_beq(uint16_t addr) {
    if (Z) {
        cycles_remaining++;
        if ((PC & 0xFF00) != (addr & 0xFF00)) cycles_remaining++;
        PC = addr;
    }
}

void CPU6510::op_bne(uint16_t addr) {
    if (!Z) {
        cycles_remaining++;
        if ((PC & 0xFF00) != (addr & 0xFF00)) cycles_remaining++;
        PC = addr;
    }
}

void CPU6510::op_bmi(uint16_t addr) {
    if (N) {
        cycles_remaining++;
        if ((PC & 0xFF00) != (addr & 0xFF00)) cycles_remaining++;
        PC = addr;
    }
}

void CPU6510::op_bpl(uint16_t addr) {
    if (!N) {
        cycles_remaining++;
        if ((PC & 0xFF00) != (addr & 0xFF00)) cycles_remaining++;
        PC = addr;
    }
}

void CPU6510::op_bvc(uint16_t addr) {
    if (!V) {
        cycles_remaining++;
        if ((PC & 0xFF00) != (addr & 0xFF00)) cycles_remaining++;
        PC = addr;
    }
}

void CPU6510::op_bvs(uint16_t addr) {
    if (V) {
        cycles_remaining++;
        if ((PC & 0xFF00) != (addr & 0xFF00)) cycles_remaining++;
        PC = addr;
    }
}

// Jump and subroutine
void CPU6510::op_jmp(uint16_t addr) {
    PC = addr;
}

void CPU6510::op_jsr(uint16_t addr) {
    push16(PC - 1);
    PC = addr;
}

void CPU6510::op_rts() {
    PC = pop16() + 1;
}

void CPU6510::op_rti() {
    P = pop();
    U = 1;
    PC = pop16();
}

void CPU6510::op_brk() {
    PC++;
    push16(PC);
    B = 1;
    push(P);
    I = 1;
    PC = read16(0xFFFE);
}

void CPU6510::op_bit(uint16_t addr) {
    uint8_t value = read(addr);
    Z = ((A & value) == 0);
    V = (value & 0x40) != 0;
    N = (value & 0x80) != 0;
}

// Undocumented opcodes for compatibility
void CPU6510::op_slo(uint16_t addr) {
    uint8_t value = read(addr);
    C = (value & 0x80) != 0;
    value <<= 1;
    write(addr, value);
    A |= value;
    set_nz(A);
}

void CPU6510::op_rla(uint16_t addr) {
    uint8_t value = read(addr);
    uint8_t old_carry = C ? 1 : 0;
    C = (value & 0x80) != 0;
    value = (value << 1) | old_carry;
    write(addr, value);
    A &= value;
    set_nz(A);
}

void CPU6510::op_sre(uint16_t addr) {
    uint8_t value = read(addr);
    C = (value & 0x01) != 0;
    value >>= 1;
    write(addr, value);
    A ^= value;
    set_nz(A);
}

void CPU6510::op_rra(uint16_t addr) {
    uint8_t value = read(addr);
    uint8_t old_carry = C ? 0x80 : 0;
    C = (value & 0x01) != 0;
    value = (value >> 1) | old_carry;
    write(addr, value);
    op_adc(addr);
}

void CPU6510::op_sax(uint16_t addr) {
    write(addr, A & X);
}

void CPU6510::op_lax(uint16_t addr) {
    A = X = read(addr);
    set_nz(A);
}

void CPU6510::op_dcp(uint16_t addr) {
    uint8_t value = read(addr) - 1;
    write(addr, value);
    uint16_t result = A - value;
    C = (A >= value);
    set_nz(result & 0xFF);
}

void CPU6510::op_isc(uint16_t addr) {
    uint8_t value = read(addr) + 1;
    write(addr, value);
    op_sbc(addr);
}

uint8_t CPU6510::step() {
    // Handle interrupts
    if (nmi_line && !prev_nmi) {
        push16(PC);
        B = 0;
        push(P);
        I = 1;
        PC = read16(0xFFFA);
        cycles_remaining = 7;
    }
    prev_nmi = nmi_line;
    
    if (irq_line && !I) {
        push16(PC);
        B = 0;
        push(P);
        I = 1;
        PC = read16(0xFFFE);
        cycles_remaining = 7;
    }
    
    if (cycles_remaining > 0) {
        uint8_t cycles = cycles_remaining;
        cycles_remaining = 0;
        total_cycles += cycles;
        return cycles;
    }
    
    execute_instruction();
    
    uint8_t cycles = cycles_remaining;
    cycles_remaining = 0;
    total_cycles += cycles;
    return cycles;
}

void CPU6510::execute_instruction() {
    uint8_t opcode = read(PC++);
    bool page_crossed = false;
    
    cycles_remaining = 0;
    
    // Opcode decode and execute
    switch (opcode) {
        // ADC
        case 0x69: op_adc(addr_immediate()); cycles_remaining = 2; break;
        case 0x65: op_adc(addr_zeropage()); cycles_remaining = 3; break;
        case 0x75: op_adc(addr_zeropage_x()); cycles_remaining = 4; break;
        case 0x6D: op_adc(addr_absolute()); cycles_remaining = 4; break;
        case 0x7D: op_adc(addr_absolute_x(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0x79: op_adc(addr_absolute_y(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0x61: op_adc(addr_indirect_x()); cycles_remaining = 6; break;
        case 0x71: op_adc(addr_indirect_y(page_crossed)); cycles_remaining = 5 + (page_crossed ? 1 : 0); break;
        
        // AND
        case 0x29: op_and(addr_immediate()); cycles_remaining = 2; break;
        case 0x25: op_and(addr_zeropage()); cycles_remaining = 3; break;
        case 0x35: op_and(addr_zeropage_x()); cycles_remaining = 4; break;
        case 0x2D: op_and(addr_absolute()); cycles_remaining = 4; break;
        case 0x3D: op_and(addr_absolute_x(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0x39: op_and(addr_absolute_y(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0x21: op_and(addr_indirect_x()); cycles_remaining = 6; break;
        case 0x31: op_and(addr_indirect_y(page_crossed)); cycles_remaining = 5 + (page_crossed ? 1 : 0); break;
        
        // ASL
        case 0x0A: op_asl_a(); cycles_remaining = 2; break;
        case 0x06: op_asl(addr_zeropage()); cycles_remaining = 5; break;
        case 0x16: op_asl(addr_zeropage_x()); cycles_remaining = 6; break;
        case 0x0E: op_asl(addr_absolute()); cycles_remaining = 6; break;
        case 0x1E: op_asl(addr_absolute_x(page_crossed)); cycles_remaining = 7; break;
        
        // Branch instructions
        case 0x90: op_bcc(addr_relative()); cycles_remaining = 2; break;
        case 0xB0: op_bcs(addr_relative()); cycles_remaining = 2; break;
        case 0xF0: op_beq(addr_relative()); cycles_remaining = 2; break;
        case 0x30: op_bmi(addr_relative()); cycles_remaining = 2; break;
        case 0xD0: op_bne(addr_relative()); cycles_remaining = 2; break;
        case 0x10: op_bpl(addr_relative()); cycles_remaining = 2; break;
        case 0x50: op_bvc(addr_relative()); cycles_remaining = 2; break;
        case 0x70: op_bvs(addr_relative()); cycles_remaining = 2; break;
        
        // BIT
        case 0x24: op_bit(addr_zeropage()); cycles_remaining = 3; break;
        case 0x2C: op_bit(addr_absolute()); cycles_remaining = 4; break;
        
        // BRK
        case 0x00: op_brk(); cycles_remaining = 7; break;
        
        // CMP
        case 0xC9: op_cmp(addr_immediate()); cycles_remaining = 2; break;
        case 0xC5: op_cmp(addr_zeropage()); cycles_remaining = 3; break;
        case 0xD5: op_cmp(addr_zeropage_x()); cycles_remaining = 4; break;
        case 0xCD: op_cmp(addr_absolute()); cycles_remaining = 4; break;
        case 0xDD: op_cmp(addr_absolute_x(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0xD9: op_cmp(addr_absolute_y(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0xC1: op_cmp(addr_indirect_x()); cycles_remaining = 6; break;
        case 0xD1: op_cmp(addr_indirect_y(page_crossed)); cycles_remaining = 5 + (page_crossed ? 1 : 0); break;
        
        // CPX
        case 0xE0: op_cpx(addr_immediate()); cycles_remaining = 2; break;
        case 0xE4: op_cpx(addr_zeropage()); cycles_remaining = 3; break;
        case 0xEC: op_cpx(addr_absolute()); cycles_remaining = 4; break;
        
        // CPY
        case 0xC0: op_cpy(addr_immediate()); cycles_remaining = 2; break;
        case 0xC4: op_cpy(addr_zeropage()); cycles_remaining = 3; break;
        case 0xCC: op_cpy(addr_absolute()); cycles_remaining = 4; break;
        
        // DEC
        case 0xC6: op_dec(addr_zeropage()); cycles_remaining = 5; break;
        case 0xD6: op_dec(addr_zeropage_x()); cycles_remaining = 6; break;
        case 0xCE: op_dec(addr_absolute()); cycles_remaining = 6; break;
        case 0xDE: op_dec(addr_absolute_x(page_crossed)); cycles_remaining = 7; break;
        
        // DEX, DEY
        case 0xCA: X--; set_nz(X); cycles_remaining = 2; break;
        case 0x88: Y--; set_nz(Y); cycles_remaining = 2; break;
        
        // EOR
        case 0x49: op_eor(addr_immediate()); cycles_remaining = 2; break;
        case 0x45: op_eor(addr_zeropage()); cycles_remaining = 3; break;
        case 0x55: op_eor(addr_zeropage_x()); cycles_remaining = 4; break;
        case 0x4D: op_eor(addr_absolute()); cycles_remaining = 4; break;
        case 0x5D: op_eor(addr_absolute_x(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0x59: op_eor(addr_absolute_y(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0x41: op_eor(addr_indirect_x()); cycles_remaining = 6; break;
        case 0x51: op_eor(addr_indirect_y(page_crossed)); cycles_remaining = 5 + (page_crossed ? 1 : 0); break;
        
        // INC
        case 0xE6: op_inc(addr_zeropage()); cycles_remaining = 5; break;
        case 0xF6: op_inc(addr_zeropage_x()); cycles_remaining = 6; break;
        case 0xEE: op_inc(addr_absolute()); cycles_remaining = 6; break;
        case 0xFE: op_inc(addr_absolute_x(page_crossed)); cycles_remaining = 7; break;
        
        // INX, INY
        case 0xE8: X++; set_nz(X); cycles_remaining = 2; break;
        case 0xC8: Y++; set_nz(Y); cycles_remaining = 2; break;
        
        // JMP
        case 0x4C: op_jmp(addr_absolute()); cycles_remaining = 3; break;
        case 0x6C: { // JMP indirect
            uint16_t ptr = read16(PC);
            // 6502 bug: doesn't cross page boundary
            uint16_t addr;
            if ((ptr & 0xFF) == 0xFF) {
                addr = (read(ptr & 0xFF00) << 8) | read(ptr);
            } else {
                addr = read16(ptr);
            }
            op_jmp(addr);
            cycles_remaining = 5;
            break;
        }
        
        // JSR
        case 0x20: op_jsr(addr_absolute()); cycles_remaining = 6; break;
        
        // LDA
        case 0xA9: op_lda(addr_immediate()); cycles_remaining = 2; break;
        case 0xA5: op_lda(addr_zeropage()); cycles_remaining = 3; break;
        case 0xB5: op_lda(addr_zeropage_x()); cycles_remaining = 4; break;
        case 0xAD: op_lda(addr_absolute()); cycles_remaining = 4; break;
        case 0xBD: op_lda(addr_absolute_x(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0xB9: op_lda(addr_absolute_y(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0xA1: op_lda(addr_indirect_x()); cycles_remaining = 6; break;
        case 0xB1: op_lda(addr_indirect_y(page_crossed)); cycles_remaining = 5 + (page_crossed ? 1 : 0); break;
        
        // LDX
        case 0xA2: op_ldx(addr_immediate()); cycles_remaining = 2; break;
        case 0xA6: op_ldx(addr_zeropage()); cycles_remaining = 3; break;
        case 0xB6: op_ldx(addr_zeropage_y()); cycles_remaining = 4; break;
        case 0xAE: op_ldx(addr_absolute()); cycles_remaining = 4; break;
        case 0xBE: op_ldx(addr_absolute_y(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        
        // LDY
        case 0xA0: op_ldy(addr_immediate()); cycles_remaining = 2; break;
        case 0xA4: op_ldy(addr_zeropage()); cycles_remaining = 3; break;
        case 0xB4: op_ldy(addr_zeropage_x()); cycles_remaining = 4; break;
        case 0xAC: op_ldy(addr_absolute()); cycles_remaining = 4; break;
        case 0xBC: op_ldy(addr_absolute_x(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        
        // LSR
        case 0x4A: op_lsr_a(); cycles_remaining = 2; break;
        case 0x46: op_lsr(addr_zeropage()); cycles_remaining = 5; break;
        case 0x56: op_lsr(addr_zeropage_x()); cycles_remaining = 6; break;
        case 0x4E: op_lsr(addr_absolute()); cycles_remaining = 6; break;
        case 0x5E: op_lsr(addr_absolute_x(page_crossed)); cycles_remaining = 7; break;
        
        // NOP
        case 0xEA: cycles_remaining = 2; break;
        
        // ORA
        case 0x09: op_ora(addr_immediate()); cycles_remaining = 2; break;
        case 0x05: op_ora(addr_zeropage()); cycles_remaining = 3; break;
        case 0x15: op_ora(addr_zeropage_x()); cycles_remaining = 4; break;
        case 0x0D: op_ora(addr_absolute()); cycles_remaining = 4; break;
        case 0x1D: op_ora(addr_absolute_x(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0x19: op_ora(addr_absolute_y(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0x01: op_ora(addr_indirect_x()); cycles_remaining = 6; break;
        case 0x11: op_ora(addr_indirect_y(page_crossed)); cycles_remaining = 5 + (page_crossed ? 1 : 0); break;
        
        // Register transfers
        case 0xAA: X = A; set_nz(X); cycles_remaining = 2; break; // TAX
        case 0x8A: A = X; set_nz(A); cycles_remaining = 2; break; // TXA
        case 0xA8: Y = A; set_nz(Y); cycles_remaining = 2; break; // TAY
        case 0x98: A = Y; set_nz(A); cycles_remaining = 2; break; // TYA
        
        // Stack operations
        case 0x9A: SP = X; cycles_remaining = 2; break; // TXS
        case 0xBA: X = SP; set_nz(X); cycles_remaining = 2; break; // TSX
        case 0x48: push(A); cycles_remaining = 3; break; // PHA
        case 0x68: A = pop(); set_nz(A); cycles_remaining = 4; break; // PLA
        case 0x08: B = 1; U = 1; push(P); cycles_remaining = 3; break; // PHP
        case 0x28: P = pop(); U = 1; cycles_remaining = 4; break; // PLP
        
        // ROL
        case 0x2A: op_rol_a(); cycles_remaining = 2; break;
        case 0x26: op_rol(addr_zeropage()); cycles_remaining = 5; break;
        case 0x36: op_rol(addr_zeropage_x()); cycles_remaining = 6; break;
        case 0x2E: op_rol(addr_absolute()); cycles_remaining = 6; break;
        case 0x3E: op_rol(addr_absolute_x(page_crossed)); cycles_remaining = 7; break;
        
        // ROR
        case 0x6A: op_ror_a(); cycles_remaining = 2; break;
        case 0x66: op_ror(addr_zeropage()); cycles_remaining = 5; break;
        case 0x76: op_ror(addr_zeropage_x()); cycles_remaining = 6; break;
        case 0x6E: op_ror(addr_absolute()); cycles_remaining = 6; break;
        case 0x7E: op_ror(addr_absolute_x(page_crossed)); cycles_remaining = 7; break;
        
        // RTI, RTS
        case 0x40: op_rti(); cycles_remaining = 6; break;
        case 0x60: op_rts(); cycles_remaining = 6; break;
        
        // SBC
        case 0xE9: case 0xEB: op_sbc(addr_immediate()); cycles_remaining = 2; break;
        case 0xE5: op_sbc(addr_zeropage()); cycles_remaining = 3; break;
        case 0xF5: op_sbc(addr_zeropage_x()); cycles_remaining = 4; break;
        case 0xED: op_sbc(addr_absolute()); cycles_remaining = 4; break;
        case 0xFD: op_sbc(addr_absolute_x(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0xF9: op_sbc(addr_absolute_y(page_crossed)); cycles_remaining = 4 + (page_crossed ? 1 : 0); break;
        case 0xE1: op_sbc(addr_indirect_x()); cycles_remaining = 6; break;
        case 0xF1: op_sbc(addr_indirect_y(page_crossed)); cycles_remaining = 5 + (page_crossed ? 1 : 0); break;
        
        // Flag operations
        case 0x18: C = 0; cycles_remaining = 2; break; // CLC
        case 0xD8: D = 0; cycles_remaining = 2; break; // CLD
        case 0x58: I = 0; cycles_remaining = 2; break; // CLI
        case 0xB8: V = 0; cycles_remaining = 2; break; // CLV
        case 0x38: C = 1; cycles_remaining = 2; break; // SEC
        case 0xF8: D = 1; cycles_remaining = 2; break; // SED
        case 0x78: I = 1; cycles_remaining = 2; break; // SEI
        
        // STA
        case 0x85: op_sta(addr_zeropage()); cycles_remaining = 3; break;
        case 0x95: op_sta(addr_zeropage_x()); cycles_remaining = 4; break;
        case 0x8D: op_sta(addr_absolute()); cycles_remaining = 4; break;
        case 0x9D: op_sta(addr_absolute_x(page_crossed)); cycles_remaining = 5; break;
        case 0x99: op_sta(addr_absolute_y(page_crossed)); cycles_remaining = 5; break;
        case 0x81: op_sta(addr_indirect_x()); cycles_remaining = 6; break;
        case 0x91: op_sta(addr_indirect_y(page_crossed)); cycles_remaining = 6; break;
        
        // STX
        case 0x86: op_stx(addr_zeropage()); cycles_remaining = 3; break;
        case 0x96: op_stx(addr_zeropage_y()); cycles_remaining = 4; break;
        case 0x8E: op_stx(addr_absolute()); cycles_remaining = 4; break;
        
        // STY
        case 0x84: op_sty(addr_zeropage()); cycles_remaining = 3; break;
        case 0x94: op_sty(addr_zeropage_x()); cycles_remaining = 4; break;
        case 0x8C: op_sty(addr_absolute()); cycles_remaining = 4; break;
        
        // Undocumented opcodes for maximum compatibility
        case 0x07: op_slo(addr_zeropage()); cycles_remaining = 5; break;
        case 0x17: op_slo(addr_zeropage_x()); cycles_remaining = 6; break;
        case 0x0F: op_slo(addr_absolute()); cycles_remaining = 6; break;
        case 0x1F: op_slo(addr_absolute_x(page_crossed)); cycles_remaining = 7; break;
        case 0x1B: op_slo(addr_absolute_y(page_crossed)); cycles_remaining = 7; break;
        case 0x03: op_slo(addr_indirect_x()); cycles_remaining = 8; break;
        case 0x13: op_slo(addr_indirect_y(page_crossed)); cycles_remaining = 8; break;
        
        case 0x27: op_rla(addr_zeropage()); cycles_remaining = 5; break;
        case 0x37: op_rla(addr_zeropage_x()); cycles_remaining = 6; break;
        case 0x2F: op_rla(addr_absolute()); cycles_remaining = 6; break;
        case 0x3F: op_rla(addr_absolute_x(page_crossed)); cycles_remaining = 7; break;
        case 0x3B: op_rla(addr_absolute_y(page_crossed)); cycles_remaining = 7; break;
        case 0x23: op_rla(addr_indirect_x()); cycles_remaining = 8; break;
        case 0x33: op_rla(addr_indirect_y(page_crossed)); cycles_remaining = 8; break;
        
        // DCP, ISC, and others for compatibility
        case 0xC7: op_dcp(addr_zeropage()); cycles_remaining = 5; break;
        case 0xD7: op_dcp(addr_zeropage_x()); cycles_remaining = 6; break;
        case 0xCF: op_dcp(addr_absolute()); cycles_remaining = 6; break;
        case 0xDF: op_dcp(addr_absolute_x(page_crossed)); cycles_remaining = 7; break;
        case 0xDB: op_dcp(addr_absolute_y(page_crossed)); cycles_remaining = 7; break;
        case 0xC3: op_dcp(addr_indirect_x()); cycles_remaining = 8; break;
        case 0xD3: op_dcp(addr_indirect_y(page_crossed)); cycles_remaining = 8; break;
        
        // NOPs for compatibility
        case 0x1A: case 0x3A: case 0x5A: case 0x7A: case 0xDA: case 0xFA:
        case 0x80: case 0x82: case 0x89: case 0xC2: case 0xE2:
        case 0x04: case 0x44: case 0x64:
        case 0x0C: case 0x14: case 0x34: case 0x54: case 0x74: case 0xD4: case 0xF4:
        case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0xDC: case 0xFC:
            cycles_remaining = 2;
            break;
        
        default:
            // Unknown opcode - treat as 2-cycle NOP
            Serial.printf("Unknown opcode: 0x%02X at 0x%04X\n", opcode, PC - 1);
            cycles_remaining = 2;
            break;
    }
}
