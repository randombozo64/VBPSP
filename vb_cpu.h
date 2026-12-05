#pragma once
#include <stdint.h>
#include <stddef.h>

struct VbBus {
    uint8_t vip[0x40000];
    uint8_t vsu[0x10000];
    uint8_t hw[0x10000];
    uint8_t wram[0x10000];
    uint8_t cart_ram[0x100000];
    const uint8_t *rom;
    uint32_t rom_size;
    uint16_t pad;
    uint8_t read8(uint32_t a) const;
    uint16_t read16(uint32_t a) const;
    uint32_t read32(uint32_t a) const;
    void write8(uint32_t a,uint8_t v);
    void write16(uint32_t a,uint16_t v);
    void write32(uint32_t a,uint32_t v);
};

struct V810 {
    uint32_t r[32];
    uint32_t pc;
    uint32_t psw;
    uint32_t eipc,eipsw,fepc,fepsw,ecr;
    VbBus *bus;
    bool halted;
    uint64_t cycles;
    void reset(VbBus *b);
    void step();
    void run(uint32_t instruction_budget);
private:
    bool flagZ() const { return (psw & 1)!=0; }
    bool flagS() const { return (psw & 2)!=0; }
    bool flagOV() const { return (psw & 4)!=0; }
    bool flagCY() const { return (psw & 8)!=0; }
    void flags(uint32_t v,bool ov,bool cy);
    uint32_t sysreg(unsigned n) const;
    void setSysreg(unsigned n,uint32_t v);
};
