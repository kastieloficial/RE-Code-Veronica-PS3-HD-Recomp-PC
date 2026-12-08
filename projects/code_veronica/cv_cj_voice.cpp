// CJ bonus voice. While the CJ appearance is on screen, the player's pain voice
// (game sound 0x402/0x403 in the player's own voice bank) is replaced by the
// CJ WAVs built into the exe (assets/cj/voz): one for burning, one for a zombie grabbing and biting, one for any other
// enemy attack.
// Only the two call sites below are touched; every other sound, and every other
// appearance, plays the game's original audio.
#include "ppu_recomp.h"
#include "cv_appearance_catalog.h"
#include "cv_appearance_runtime.h"
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include <cstdint>

namespace {
// Return addresses into the play-sound-by-id function, per region: the burn
// damage routine (two branches: Claire/others and Chris/Steve) and the enemy
// attack damage routine, plus the calls into that routine from the two zombie
// types' attack code (grab and bite; seen one frame further up the stack).
#if defined(CV_REGION_JP)
constexpr uint32_t kFire[]={0x0017FCACu,0x0017FCB8u};constexpr uint32_t kEnemy=0x001B8FD8u;constexpr uint32_t kZombie[]={0x000927D4u,0x00092BC0u,0x001203C8u,0x001207D8u};
#elif defined(CV_REGION_US)
constexpr uint32_t kFire[]={0x0017FCE4u,0x0017FCF0u};constexpr uint32_t kEnemy=0x001B8F30u;constexpr uint32_t kZombie[]={0x0009283Cu,0x00092C28u,0x00120430u,0x00120840u};
#else
constexpr uint32_t kFire[]={0x0018167Cu,0x00181688u};constexpr uint32_t kEnemy=0x001BA9B0u;constexpr uint32_t kZombie[]={0x00092C3Cu,0x00093028u,0x00120830u,0x00120C40u};
#endif

void play(const wchar_t* name){PlaySoundW(name,GetModuleHandleW(nullptr),SND_RESOURCE|SND_ASYNC|SND_NODEFAULT);}
}

// True when the CJ voice was played instead; the caller then skips the game's sound.
bool cv_cj_voice(const ppu_context* ctx){
 if(cv_appearance::applied()!=cv_appearance::cj_choice)return false;
 const uint32_t id=uint32_t(ctx->gpr[3]);
 if(id!=0x402u&&id!=0x403u)return false;
 const uint32_t from=uint32_t(ctx->lr);
 if(from==kFire[0]||from==kFire[1]){play(L"CJ_VOZ_FOGO");return true;}
 if(from!=kEnemy)return false;
 // The enemy-damage routine saved its own return address in its caller's frame
 // (back chain + 0x10): zombie bites get the long line, other enemies the grunt.
 const uint32_t chain=uint32_t(vm_read64(uint32_t(ctx->gpr[1])));
 const uint32_t attacker=chain?uint32_t(vm_read64(chain+0x10)):0;
 bool grab=false;for(const uint32_t z:kZombie)grab|=attacker==z;
 play(grab?L"CJ_VOZ_AGARRAO":L"CJ_VOZ_DANO");
 return true;
}
