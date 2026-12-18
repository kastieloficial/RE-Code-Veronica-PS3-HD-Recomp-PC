// cv_message_replay.h: glyphs drawn by the message routine in a logic tick are
// redrawn on the rebuilt 60 FPS frame with the same values; nothing else is.
#define CV_REGION_JP 1
#include <cstdint>
#include <cassert>
#include <cstdio>
#include <vector>
struct ppu_context {uint64_t gpr[32]{};double fpr[32]{};};
static std::vector<unsigned char> memory(0x1000000);
uint32_t vm_read32(uint64_t a) {assert(a+4<=memory.size());return uint32_t(memory[a])<<24|uint32_t(memory[a+1])<<16|uint32_t(memory[a+2])<<8|memory[a+3];}
void vm_write32(uint64_t a,uint32_t v) {assert(a+4<=memory.size());for(int i=0;i<4;i++)memory[a+i]=uint8_t(v>>(24-i*8));}
#include "../cv_message_replay.h"
struct Drawn {uint32_t x,y,code,style,scale;double depth;};
static std::vector<Drawn> drawn;
static unsigned message_runs=0;
void CV_SCENE_FN_GLYPH_ORIGINAL(ppu_context* c) {
    const uint32_t at=uint32_t(c->gpr[3]);
    drawn.push_back({vm_read32(at),vm_read32(at+4),uint32_t(c->gpr[4]),uint32_t(c->gpr[5]),vm_read32(CV_SCENE_GLYPH_SCALE),c->fpr[1]});
}
// The message routine: advances its own state, then draws two glyphs.
static uint32_t message_state=0;
static void run_message(ppu_context* c) {
    ++message_runs;++message_state;
    vm_write32(CV_SCENE_GLYPH_SCALE,0x3F800000u+message_state);
    for(uint32_t i=0;i<2;i++) {
        const uint32_t at=0x800000;
        vm_write32(at,100+i);vm_write32(at+4,400);
        c->gpr[3]=at;c->gpr[4]=0x20+i+message_state;c->gpr[5]=i;c->fpr[1]=-0.5;
        CV_SCENE_FN_GLYPH(c);
    }
}
void CV_SCENE_FN_MESSAGE_ORIGINAL(ppu_context* c) {run_message(c);}
void CV_SCENE_FN_MESSAGE_ALT_ORIGINAL(ppu_context* c) {run_message(c);}
int main() {
    assert(cv_message_replay::enabled());
    ppu_context ctx{};ctx.gpr[1]=0x900000;
    auto drain=[](ppu_context*){};
    // A glyph drawn outside the message routine (timer digits) is not recorded.
    vm_write32(0x800000,1);vm_write32(0x800004,2);ctx.gpr[3]=0x800000;
    CV_SCENE_FN_GLYPH(&ctx);assert(cv_message_replay::glyphs.empty());
    // Logic tick with an open message: recorded.
    cv_message_replay::begin_tick();CV_SCENE_FN_MESSAGE(&ctx);cv_message_replay::end_tick();
    assert(cv_message_replay::glyphs.size()==2&&message_runs==1);
    // Rebuilt frame: same glyphs and scale, message state not advanced.
    drawn.clear();vm_write32(CV_SCENE_GLYPH_SCALE,0x12345678u);
    const uint64_t sp=ctx.gpr[1];
    cv_message_replay::replay(&ctx,drain);
    assert(message_runs==1&&message_state==1);
    assert(drawn.size()==2);
    assert(drawn[0].x==100&&drawn[1].x==101&&drawn[0].y==400);
    assert(drawn[0].code==0x21&&drawn[1].code==0x22&&drawn[1].style==1&&drawn[0].depth==-0.5);
    assert(drawn[0].scale==0x3F800001u);
    assert(vm_read32(CV_SCENE_GLYPH_SCALE)==0x12345678u&&ctx.gpr[1]==sp);
    // Next tick through the other entry: replaced, not appended.
    cv_message_replay::begin_tick();CV_SCENE_FN_MESSAGE_ALT(&ctx);cv_message_replay::end_tick();
    assert(cv_message_replay::glyphs.size()==2&&cv_message_replay::glyphs[0].code==0x22);
    // Message closed: a tick without the routine clears the text.
    cv_message_replay::begin_tick();cv_message_replay::end_tick();
    assert(cv_message_replay::glyphs.empty());
    drawn.clear();cv_message_replay::replay(&ctx,drain);assert(drawn.empty());
    std::puts("PASS: message glyphs redrawn on rebuilt frames without advancing the message");
    return 0;
}
