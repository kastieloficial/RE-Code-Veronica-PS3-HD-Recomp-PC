#pragma once
// What each character was wearing, kept in a save of the port's own library (F7). It lives in the unused end of
// the .cvsav header, so the file keeps its size and version: older builds still read the file, and a save made before
// this has zeros there (nothing recorded: the outfits in use stay).
// Skins and models are recorded by a hash of their name, never by their place in a list: a skin that was deleted
// or renamed is simply not found, and that character goes back to their own body.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
struct ppu_context;
namespace cv_save_outfit {
constexpr size_t block_size=36,file_offset=64;   // file_offset: place in the 128-byte .cvsav header
using Block=std::array<uint8_t,block_size>;
enum Kind:uint8_t {OWN=0,CLAIRE_SKIN=1,CHRIS_SKIN=2,MODEL=3};   // MODEL: an entry of the character catalog
struct Outfit {
 uint8_t kind[3]={OWN,OWN,OWN};   // Claire, Chris, Steve
 uint32_t model[3]={0,0,0};       // MODEL: hash of the catalog archive's name
 uint64_t skin[2]={0,0};          // the Claire skin and the Chris skin in use (one of each at a time), 0: none
};
inline uint64_t hash(const std::string& s){uint64_t h=14695981039346656037ull;for(unsigned char c:s){h^=c;h*=1099511628211ull;}return h?h:1;}
inline void put(uint8_t* p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=uint8_t(v>>(i*8));}
inline uint64_t get(const uint8_t* p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;i++)v|=uint64_t(p[i])<<(i*8);return v;}
inline Block encode(const Outfit& o){
 Block b{};std::memcpy(b.data(),"RUP1",4);
 for(unsigned i=0;i<3;i++){b[4+i]=o.kind[i];put(b.data()+8+i*4,o.model[i],4);}
 for(unsigned i=0;i<2;i++)put(b.data()+20+i*8,o.skin[i],8);
 return b;
}
inline bool decode(const Block& b,Outfit& o){   // false: nothing recorded, or written by a newer format
 if(std::memcmp(b.data(),"RUP1",4))return false;
 for(unsigned i=0;i<3;i++){if(b[4+i]>MODEL)return false;o.kind[i]=b[4+i];o.model[i]=uint32_t(get(b.data()+8+i*4,4));}
 for(unsigned i=0;i<2;i++)o.skin[i]=get(b.data()+20+i*8,8);
 return true;
}
// Filled in by the character menu (cv_appearance_menu.cpp); a build without it leaves them empty and records nothing.
// All of them run on the game's own thread.
inline Block (*capture)()=nullptr;
inline void (*apply)(ppu_context*,const Block&)=nullptr;   // just before the save is loaded: the bodies come with the room
inline bool (*busy)()=nullptr;                             // a body is being loaded right now
}
