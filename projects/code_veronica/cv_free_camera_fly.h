// The flight of the free camera; included inside the frame pacing namespace (cv_fps_experimental.cpp).
// One routine of the game (EU 00034478) makes every view out of its camera: eye, offset, distance and angles.
// While flying it is given the player's instead, for the length of the call; the game's own values are put
// back right after, so leaving gives back exactly the game's camera.
struct FreeCamera {
    bool have=false,centred=false,hide=false;
    uint32_t scene[scene_words]{},room=0,mask[16]{};
    float eye[3]{},from[3]{},yaw=0,pitch=0,lens=0;
    POINT rest{};
    std::chrono::steady_clock::time_point last{};
};
static FreeCamera free_camera;
static float free_camera_lens=0.75f;   // the lens of the game's camera at the start
constexpr float free_camera_slow=0.2f;   // of the speed, with Shift or L2 held
constexpr float free_camera_speed=90.0f;   // game units a second: a room from end to end in a second or two
bool free_camera_place() {   // in a room, with the game's own camera: not in a door, a load, a menu or a cutscene
    const uint32_t system=vm_read32(CV_SCENE_SYSTEM);
    if(!system)return false;
    const uint32_t tasks=vm_read32(system+0x64)&~vm_read32(system+0x68);
    return (tasks&0x80)&&!(tasks&0x1803F)&&!(vm_read32(system+0x74)&0x10000007u)&&!(vm_read32(system+0x78)&0x10000000u);
}
void free_camera_leave() {
    if(!free_camera.have)return;
    uint32_t now[scene_words];
    if(scene_read(now)&&now[4]==free_camera.room&&now[0]==free_camera.scene[0])
        for(unsigned i=0;i<16;i++)vm_write32(free_camera.room+0x118+4*i,free_camera.mask[i]);
    free_camera.have=free_camera.centred=false;
    cv_free_camera::flying=false;
    rsx_d3d12_mouse_look(0);rsx_d3d12_camera_cut();
}
void free_camera_move() {
    FreeCamera& c=free_camera;
    const auto now=std::chrono::steady_clock::now();
    const float dt=std::min(0.1f,std::chrono::duration<float>(now-c.last).count());c.last=now;
    float ahead=0,side=0,up=0,turn=0,tilt=0,zoom=0;
    const HWND window=static_cast<HWND>(rsx_d3d12_window());
    static const bool laboratory=std::getenv("CV_FREECAM_TEST")!=nullptr;
    const bool focus=!laboratory&&window&&GetForegroundWindow()==window&&!g_pad_block;
    bool hide=false,slow=false;
    constexpr uint32_t shoulders=0xF0u&~(1u<<PB_L2);   // L2 alone is the slow flight; the others start a shortcut
    const int notches=rsx_d3d12_take_wheel();
    rsx_d3d12_mouse_look(focus);
    if(focus) {
        const auto key=[](int vk){return (GetAsyncKeyState(vk)&0x8000)?1.0f:0.0f;};
        ahead=std::max(key('W'),key(VK_UP))-std::max(key('S'),key(VK_DOWN));
        side=std::max(key('D'),key(VK_RIGHT))-std::max(key('A'),key(VK_LEFT));
        hide=GetAsyncKeyState('H')&0x8000;slow=GetAsyncKeyState(VK_SHIFT)&0x8000;
        RECT r;GetClientRect(window,&r);POINT middle{r.right/2,r.bottom/2},p;ClientToScreen(window,&middle);
        if(GetCursorPos(&p)) {
            if(c.centred){turn+=(p.x-c.rest.x)*0.0022f;tilt-=(p.y-c.rest.y)*0.0022f;}
            if(!c.centred||p.x!=c.rest.x||p.y!=c.rest.y){SetCursorPos(middle.x,middle.y);if(!GetCursorPos(&c.rest))c.rest=middle;}   // where it could really go
            c.centred=true;
        }
        zoom+=notches/120.0f*0.06f;
        if(ahead||side||zoom||std::fabs(turn)>0.003f||std::fabs(tilt)>0.003f)cv_free_camera::device=0;
        PadPhys pad{};
        if(pad_phys_poll(0,&pad)) {
            const auto axis=[](int v){const float f=(v-128)/127.0f;return std::fabs(f)<0.2f?0.0f:(f-(f>0?0.2f:-0.2f))/0.8f;};
            const auto button=[&](int b){return (pad.buttons&(1u<<b))?1.0f:0.0f;};
            side+=axis(pad.lx);ahead-=axis(pad.ly);
            turn+=axis(pad.rx)*2.4f*dt;tilt-=axis(pad.ry)*1.8f*dt;
            hide|=(pad.buttons&(1u<<PB_NORTH))&&!(pad.buttons&shoulders);slow|=(pad.buttons&(1u<<PB_L2))!=0;
            const float pull=(pad.buttons&shoulders)?0.0f:button(PB_UP)-button(PB_DOWN);   // with a shoulder held it is a shortcut
            zoom+=pull*1.2f*dt;
            if(pull||axis(pad.lx)||axis(pad.ly)||axis(pad.rx)||axis(pad.ry))cv_free_camera::device=pad.kind;
        }
    }else c.centred=false;
    if(hide&&!c.hide){cv_free_camera::hidden=!cv_free_camera::hidden;cv_free_camera::moved=GetTickCount64();}
    c.hide=hide;
    if(laboratory) if(const char* look=std::getenv("CV_FREECAM_LOOK")) {   // the box of tips in each language, one a second
        static const auto from=now;
        cv_free_camera::device=std::atoi(look);cv_free_camera::language=int(std::chrono::duration<float>(now-from).count())%13;cv_free_camera::moved=GetTickCount64();
    }
    if(const char* path=laboratory?std::getenv("CV_FREECAM_TEST"):nullptr) {   // the laboratory: "ahead side up turn tilt zoom", once
        if(FILE* f=std::fopen(path,"rb")) {
            float v[6]{};const int n=std::fscanf(f,"%f %f %f %f %f %f",v,v+1,v+2,v+3,v+4,v+5);std::fclose(f);std::remove(path);
            if(n==6&&v[5]>=100) {   // around the character: angle, height, distance, where to look at; the lens in v[5]-100
                const uint32_t actor=vm_read32(CV_SCENE_ACTOR);float at[3];for(unsigned i=0;i<3;i++)at[i]=read_float(actor+0x10+4*i);
                c.eye[0]=at[0]+std::sin(v[0])*v[2];c.eye[1]=at[1]+v[1];c.eye[2]=at[2]+std::cos(v[0])*v[2];
                c.yaw=std::atan2(at[0]-c.eye[0],at[2]-c.eye[2]);c.pitch=std::atan2(at[1]+v[3]-c.eye[1],v[2]);
                c.lens=free_camera_lens*(v[5]-100);cv_free_camera::moved=GetTickCount64();
            }else if(n==6){const float k=1.0f/(free_camera_speed*std::max(dt,1e-4f));ahead+=v[0]*k;side+=v[1]*k;up+=v[2]*k;turn+=v[3];tilt+=v[4];zoom+=v[5];}
        }
    }
    if(ahead||side||zoom||std::fabs(turn)>0.003f||std::fabs(tilt)>0.003f)cv_free_camera::moved=GetTickCount64();
    c.yaw-=turn;c.pitch=std::clamp(c.pitch+tilt,-1.55f,1.55f);
    c.lens=std::clamp(c.lens*std::exp(-zoom),free_camera_lens*0.12f,free_camera_lens*2.2f);
    const float step=free_camera_speed*(slow?free_camera_slow:1.0f)*dt,cp=std::cos(c.pitch),sp=std::sin(c.pitch),cy=std::cos(c.yaw),sy=std::sin(c.yaw);
    c.eye[0]+=(sy*cp*ahead-cy*side)*step;
    c.eye[1]+=(sp*ahead+up)*step;
    c.eye[2]+=(cy*cp*ahead+sy*side)*step;
}
// Ready to fly in this picture: taken from where the game is looking when it starts.
bool free_camera_ready() {
    if(!cv_free_camera::on.load(std::memory_order_relaxed)&&!free_camera.have)return false;
    uint32_t scene[scene_words];
    if(!cv_free_camera::on||!free_camera_place()||!scene_read(scene)){free_camera_leave();return false;}
    FreeCamera& c=free_camera;
    if(c.have&&(scene[0]!=c.scene[0]||scene[4]!=c.room||scene[5]!=c.scene[5]))free_camera_leave();
    if(!c.have) {
        const uint32_t manager=vm_read32(CV_SCENE_CAMERA_MANAGER),hd=manager?vm_read32(manager+0x44):0;
        if(!hd)return false;
        float d[3];
        for(unsigned i=0;i<3;i++)d[i]=read_float(CV_SCENE_CAMERA+0x18+4*i);
        const float n=std::sqrt(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
        if(!(n>1e-4f)||!std::isfinite(n))return false;
        // The eye of the picture, not the one noted at +0x24: with a distance that one has its depth the wrong way.
        const float back=read_float(CV_SCENE_CAMERA+0x6C)/n;
        for(unsigned i=0;i<3;i++)c.eye[i]=read_float(CV_SCENE_CAMERA+0xC+4*i)+read_float(CV_SCENE_CAMERA+0x48+4*i)-d[i]*back;
        c.yaw=std::atan2(d[0],d[2]);c.pitch=std::asin(std::clamp(d[1]/n,-1.0f,1.0f));
        c.lens=read_float(hd+0x170);if(!(c.lens>0.01f))c.lens=0.75f;
        free_camera_lens=c.lens;
        std::memcpy(c.scene,scene,sizeof scene);c.room=scene[4];
        for(unsigned i=0;i<16;i++)c.mask[i]=vm_read32(c.room+0x118+4*i);
        std::memcpy(c.from,c.eye,sizeof c.eye);
        c.last=std::chrono::steady_clock::now();c.centred=false;c.have=true;rsx_d3d12_take_wheel();cv_free_camera::moved=GetTickCount64();
        rsx_d3d12_camera_cut();
    }
    cv_free_camera::flying=true;
    rsx_d3d12_camera_hold(0);
    free_camera_move();
    // Each game camera shows only its own pieces of the room and may stand behind a wall it leaves out:
    // its own pieces while close to where it stood, all of them from anywhere else.
    float away=0;for(unsigned i=0;i<3;i++)away+=(c.eye[i]-c.from[i])*(c.eye[i]-c.from[i]);
    if(away<12.0f*12.0f) {
        for(unsigned i=0;i<16;i++)if(vm_read32(c.room+0x118+4*i)==0xFFFFFFFFu)vm_write32(c.room+0x118+4*i,c.mask[i]);
    }else for(unsigned i=0;i<16;i++) {
        const uint32_t word=vm_read32(c.room+0x118+4*i);
        if(word!=0xFFFFFFFFu){c.mask[i]=word;vm_write32(c.room+0x118+4*i,0xFFFFFFFFu);}
    }
    return true;
}
void free_camera_view(ppu_context* ctx) {
    if(!free_camera_ready()){CV_SCENE_FN_CAMERA_ORIGINAL(ctx);drain_scene(ctx);return;}
    const FreeCamera& c=free_camera;
    uint32_t saved[10];
    for(unsigned i=0;i<10;i++)saved[i]=vm_read32(CV_SCENE_CAMERA+scene_fields[i]);   // eye, its offset, distance, angles
    for(unsigned i=0;i<7;i++)write_float(CV_SCENE_CAMERA+scene_fields[i],i<3?c.eye[i]:0.0f);
    const auto angle=[](float a){return uint32_t(int32_t(std::lround(a*(32768.0/3.14159265358979))))&0xFFFFu;};
    vm_write32(CV_SCENE_CAMERA+0x54,angle(-c.pitch));vm_write32(CV_SCENE_CAMERA+0x58,angle(3.14159265f-c.yaw));vm_write32(CV_SCENE_CAMERA+0x5C,0);
    CV_SCENE_FN_CAMERA_ORIGINAL(ctx);drain_scene(ctx);
    for(unsigned i=0;i<10;i++)vm_write32(CV_SCENE_CAMERA+scene_fields[i],saved[i]);
}
// The HD view of the same picture: it takes the eye with one picture of delay and picks the lens.
bool free_camera_hd(ppu_context* ctx) {
    if(!cv_free_camera::flying.load(std::memory_order_relaxed)||!free_camera.have)return false;
    const uint32_t manager=vm_read32(CV_SCENE_CAMERA_MANAGER),hd=manager?vm_read32(manager+0x44):0,system=vm_read32(CV_SCENE_SYSTEM);
    if(!hd||!system||hd!=uint32_t(ctx->gpr[3]))return false;
    for(unsigned i=0;i<3;i++){write_float(hd+0x140+4*i,read_float(CV_SCENE_CAMERA+0x24+4*i));write_float(hd+0x160+4*i,read_float(CV_SCENE_CAMERA+0x18+4*i));}
    vm_write32(hd+0x14C,0);vm_write32(hd+0x16C,0);
    for(unsigned i=0;i<4;i++)vm_write32(hd+0x150+4*i,0);
    write_float(hd+0x170,free_camera.lens);
    // +0x6C bit 0x800 (and +0x68 0x80 with +0x74 1) would reset the lens, and without +0x74 bit 0 it is worked out
    // again. Only for this call.
    const uint32_t x6c=vm_read32(system+0x6C),x74=vm_read32(system+0x74),x68=vm_read32(system+0x68);
    vm_write32(system+0x6C,x6c&~0x800u);vm_write32(system+0x74,x74|1u);vm_write32(system+0x68,x68&~0x80u);
    CV_SCENE_FN_0022C108(ctx);drain_scene(ctx);
    vm_write32(system+0x6C,x6c);vm_write32(system+0x74,x74);vm_write32(system+0x68,x68);
    return true;
}
void free_camera_hd_update(ppu_context* ctx) {
    if(free_camera_hd(ctx))return;
    if(enabled()&&cv_options::enabled("CV_SMOOTH_ANIMATION"))inspection_hd_update(ctx);
    else CV_SCENE_FN_0022C108(ctx);
}
}
// Every caller, the game's and the port's, comes through here.
void CV_SCENE_FN_00034478(ppu_context* ctx) {
    if(cv_free_camera::on.load(std::memory_order_relaxed)||free_camera.have)free_camera_view(ctx);
    else CV_SCENE_FN_CAMERA_ORIGINAL(ctx);
}
namespace {
