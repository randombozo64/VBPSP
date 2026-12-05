#include "vb_cpu.h"
#include <string.h>

static inline int32_t sx(uint32_t v,unsigned bits) {
    const uint32_t m=1u<<(bits-1);
    return (int32_t)((v^m)-m);
}
uint8_t VbBus::read8(uint32_t a) const {
    a &= 0x07ffffffu;
    switch(a>>24) {
    case 0x0: return vip[a&0x3ffff];
    case 0x1: return vsu[a&0xffff];
    case 0x2: {
        uint32_t o=a&0xffff;
        if(o==0x10) return (uint8_t)pad;
        if(o==0x11) return (uint8_t)(pad>>8);
        return hw[o];
    }
    case 0x5: return wram[a&0xffff];
    case 0x6: return cart_ram[a&0xfffff];
    case 0x7: {
        if(!rom || !rom_size) return 0xff;
        return rom[(a&0xffffff) & (rom_size-1)];
    }
    default: return 0xff;
    }
}
uint16_t VbBus::read16(uint32_t a) const { return (uint16_t)(read8(a)|(read8(a+1)<<8)); }
uint32_t VbBus::read32(uint32_t a) const { return (uint32_t)read16(a)|((uint32_t)read16(a+2)<<16); }
void VbBus::write8(uint32_t a,uint8_t v) {
    a &= 0x07ffffffu;
    switch(a>>24) {
    case 0x0: vip[a&0x3ffff]=v; break;
    case 0x1: vsu[a&0xffff]=v; break;
    case 0x2: hw[a&0xffff]=v; break;
    case 0x5: wram[a&0xffff]=v; break;
    case 0x6: cart_ram[a&0xfffff]=v; break;
    default: break;
    }
}
void VbBus::write16(uint32_t a,uint16_t v) { write8(a,(uint8_t)v); write8(a+1,(uint8_t)(v>>8)); }
void VbBus::write32(uint32_t a,uint32_t v) { write16(a,(uint16_t)v); write16(a+2,(uint16_t)(v>>16)); }

void V810::reset(VbBus *b) {
    memset(r,0,sizeof(r)); bus=b; pc=0xfffffff0u; psw=0x8000;
    eipc=eipsw=fepc=fepsw=0; ecr=0x0000fff0; halted=false; cycles=0;
}
void V810::flags(uint32_t v,bool ov,bool cy) {
    psw=(psw&~0x0fu)|(v==0?1u:0u)|((v>>31)?2u:0u)|(ov?4u:0u)|(cy?8u:0u);
}
uint32_t V810::sysreg(unsigned n) const {
    switch(n) { case 0:return eipc; case 1:return eipsw; case 2:return fepc; case 3:return fepsw; case 4:return ecr; case 5:return psw; default:return 0; }
}
void V810::setSysreg(unsigned n,uint32_t v) {
    switch(n) { case 0:eipc=v;break; case 1:eipsw=v;break; case 2:fepc=v;break; case 3:fepsw=v;break; case 4:ecr=v;break; case 5:psw=v;break; }
}
void V810::step() {
    if(halted || !bus) return;
    uint32_t at=pc, ins=bus->read16(pc); pc+=2; ++cycles;
    unsigned op=ins>>10, r1=ins&31, r2=(ins>>5)&31;
    uint32_t a=r[r1], b=r[r2], v=0; bool ov=false,cy=false;
    if(op>=0x28) { ins |= (uint32_t)bus->read16(pc)<<16; pc+=2; }
    switch(op) {
    case 0x00: r[r2]=a; break;
    case 0x01: { uint64_t q=(uint64_t)a+b; v=(uint32_t)q; ov=((~(a^b)&(a^v))>>31)!=0; cy=q>>32; r[r2]=v; flags(v,ov,cy); break; }
    case 0x02: v=a-b; ov=(((a^b)&(a^v))>>31)!=0; cy=a<b; r[r2]=v; flags(v,ov,cy); break;
    case 0x03: v=a-b; ov=(((a^b)&(a^v))>>31)!=0; cy=a<b; flags(v,ov,cy); break;
    case 0x04: v=a<< (b&31); cy=(b&31)?((a>>(32-(b&31)))&1):false; r[r2]=v; flags(v,false,cy); break;
    case 0x05: v=a>>(b&31); cy=(b&31)?((a>>((b&31)-1))&1):false; r[r2]=v; flags(v,false,cy); break;
    case 0x06: pc=a&~1u; break;
    case 0x07: v=(uint32_t)((int32_t)a>>(b&31)); r[r2]=v; flags(v,false,false); break;
    case 0x08: { int64_t q=(int64_t)(int32_t)a*(int64_t)(int32_t)b; v=(uint32_t)q; r[r2]=v; flags(v,false,false); break; }
    case 0x0a: { uint64_t q=(uint64_t)a*b; v=(uint32_t)q; r[r2]=v; flags(v,false,false); break; }
    case 0x0c: r[r2]=a|b; flags(r[r2],false,false); break;
    case 0x0d: r[r2]=a&b; flags(r[r2],false,false); break;
    case 0x0e: r[r2]=a^b; flags(r[r2],false,false); break;
    case 0x0f: r[r2]=~a; flags(r[r2],false,false); break;
    case 0x10: r[r2]=a; break;
    case 0x11: { uint32_t im=(uint32_t)sx(ins&31,5); v=a+im; ov=((~(a^im)&(a^v))>>31)!=0; r[r2]=v; flags(v,ov,false); break; }
    case 0x12: { unsigned c=(ins>>5)&15; bool f=false; switch(c) {
        case 0:f=false;break; case 1:f=flagOV();break; case 2:f=flagCY();break; case 3:f=flagCY()||flagZ();break;
        case 4:f=flagS();break; case 5:f=flagZ();break; case 6:f=flagS()!=flagOV();break; case 7:f=(flagS()!=flagOV())||flagZ();break;
        case 8:f=true;break; case 9:f=!flagOV();break; case 10:f=!flagCY();break; case 11:f=!flagCY()&&!flagZ();break;
        case 12:f=!flagS();break; case 13:f=!flagZ();break; case 14:f=flagS()==flagOV();break; case 15:f=(flagS()==flagOV())&&!flagZ();break; }
        r[r2]=f?1:0; break; }
    case 0x13: v=a-(uint32_t)sx(ins&31,5); flags(v,(((a^((uint32_t)sx(ins&31,5)))&(a^v))>>31)!=0,a<(uint32_t)sx(ins&31,5)); break;
    case 0x14: v=a<<(ins&31); r[r2]=v; flags(v,false,(ins&31)?((a>>(32-(ins&31)))&1):false); break;
    case 0x15: v=a>>(ins&31); r[r2]=v; flags(v,false,(ins&31)?((a>>((ins&31)-1))&1):false); break;
    case 0x17: v=(uint32_t)((int32_t)a>>(ins&31)); r[r2]=v; flags(v,false,false); break;
    case 0x18: { unsigned n=ins&31; eipc=pc; eipsw=psw; ecr=(ecr&0xffff0000)|((n&0x1f)<<4); pc=0xffffffA0u+(n&0x10); break; }
    case 0x19: pc=eipc; psw=eipsw; break;
    case 0x1a: halted=true; break;
    case 0x1c: setSysreg((ins>>5)&31,a); break;
    case 0x1d: r[r2]=sysreg((ins>>5)&31); break;
    case 0x20: case 0x21: case 0x22: case 0x23: {
        unsigned c=op&15; int32_t d=sx(ins&0x3ff,10); bool f=false;
        switch(c) { case 0:f=!flagOV();break; case 1:f=flagZ();break; case 2:f=!flagS();break; case 3:f=flagS()!=flagOV();break;
        case 4:f=flagOV();break; case 5:f=!flagZ();break; case 6:f=flagS();break; case 7:f=flagS()==flagOV();break;
        case 8:f=!flagCY();break; case 9:f=flagCY()||flagZ();break; case 10:f=true;break; case 11:f=(flagS()!=flagOV())||flagZ();break;
        case 12:f=flagCY();break; case 13:f=!flagCY()&&!flagZ();break; case 14:f=false;break; case 15:f=(flagS()==flagOV())&&!flagZ();break; }
        if(f) { pc=(uint32_t)(pc+(d<<1)); }
        break; }
    case 0x28: { int32_t im=sx(ins>>16,16); r[r2]=a+(uint32_t)im; break; }
    case 0x29: { int32_t im=sx(ins>>16,16); v=a+(uint32_t)im; ov=((~(a^(uint32_t)im)&(a^v))>>31)!=0; r[r2]=v; flags(v,ov,false); break; }
    case 0x2a: pc=(uint32_t)(at+sx(ins>>16,26))&~1u; break;
    case 0x2b: r[31]=pc; pc=(uint32_t)(at+sx(ins>>16,26))&~1u; break;
    case 0x2c: r[r2]=a|(uint32_t)(ins>>16); flags(r[r2],false,false); break;
    case 0x2d: r[r2]=a&(uint32_t)(ins>>16); flags(r[r2],false,false); break;
    case 0x2e: r[r2]=a^(uint32_t)(ins>>16); flags(r[r2],false,false); break;
    case 0x2f: r[r2]=a+((ins>>16)<<16); break;
    case 0x30: { uint32_t ad=a+(uint32_t)sx(ins>>16,16); r[r2]=(uint32_t)sx(bus->read8(ad),8); break; }
    case 0x31: { uint32_t ad=a+(uint32_t)sx(ins>>16,16); r[r2]=(uint32_t)sx(bus->read16(ad),16); break; }
    case 0x33: { uint32_t ad=a+(uint32_t)sx(ins>>16,16); r[r2]=bus->read32(ad); break; }
    case 0x34: { uint32_t ad=a+(uint32_t)sx(ins>>16,16); bus->write8(ad,(uint8_t)b); break; }
    case 0x35: { uint32_t ad=a+(uint32_t)sx(ins>>16,16); bus->write16(ad,(uint16_t)b); break; }
    case 0x37: { uint32_t ad=a+(uint32_t)sx(ins>>16,16); bus->write32(ad,b); break; }
    case 0x38: { uint32_t ad=a+(uint32_t)sx(ins>>16,16); r[r2]=bus->read8(ad); break; }
    case 0x39: { uint32_t ad=a+(uint32_t)sx(ins>>16,16); r[r2]=bus->read16(ad); break; }
    case 0x3b: { uint32_t ad=a+(uint32_t)sx(ins>>16,16); r[r2]=bus->read32(ad); break; }
    case 0x3c: { uint32_t ad=a+(uint32_t)sx(ins>>16,16); bus->write8(ad,(uint8_t)b); break; }
    case 0x3d: { uint32_t ad=a+(uint32_t)sx(ins>>16,16); bus->write16(ad,(uint16_t)b); break; }
    case 0x3f: { uint32_t ad=a+(uint32_t)sx(ins>>16,16); bus->write32(ad,b); break; }
    default: // Unknown/FPU/bit-string instruction: stop rather than corrupt execution.
        halted=true; break;
    }
    r[0]=0;
}
void V810::run(uint32_t budget) { while(budget-- && !halted) step(); }
