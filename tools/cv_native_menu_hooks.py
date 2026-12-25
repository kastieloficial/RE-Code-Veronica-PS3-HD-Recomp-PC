"""Create a build-local lift with named wrappers (native menu, boot skip); leave generated sources intact."""
import argparse
import re
from pathlib import Path

# EU: 0002A468, 0002F3D0, 001BD060: the OPTION menu (native_pc_menu.cpp);
# 0020140C: the opening logos' end check, 0002B35C: the title sequence that
# plays the intro movie (boot_skip.cpp). JP: the same functions in the
# Japanese EBOOT, in the same order (projects/code_veronica/cv_version.h).
# The last two: the guest libc memset and memmove (cv_native_libc.cpp).
HOOKS_BY_REGION = {
    "eu": ("0002A468", "0002F3D0", "001BD060", "0020140C", "0002B35C", "000333A0", "001D9370", "001D8090", "0050E538", "001D952C", "00033FD0", "007B6C38", "007AE7B0", "001E58FC", "00210914", "001AFAE8", "001B0CB0", "001B2A48", "007846D0", "0078575C", "00538AEC", "00539B0C", "001CF5D4", "00287750", "001D32F0", "001CE930", "004BAAC0", "0001D5D0", "00286E74", "0027EF90", "000124F4", "00549F7C", "001D2028", "002858D0", "00204404", "00205728", "00015DDC", "006DAB0C", "001CE5E0", "003DDA78", "007C0498", "001D4C80", "001C8830", "007C2D28", "007C2F28", "006DB4BC", "006DB09C", "00016658", "0001638C", "00016838", "007C06F8", "00016E10", "000102AC", "00017EB4", "0026A08C", "00269D94", "00019A94", "001CE004", "001CE4F8", "001CE76C", "001CEBC4", "001CECA0", "001CED88", "001CF4C4", "001CF6EC", "001CF9C0", "001CFAE0", "001CFB9C", "001CFC0C", "001CE720", "001CE7E0", "001CE8AC", "001CE908", "001CEAB8", "001CEE64", "001CF684", "001CF6B8", "001CFA4C", "001CFC48", "001CDF00", "001CDF80", "001CE104", "001CE110", "001CE12C", "001CE864", "001CF264", "001CF550", "001CF760", "001CF7C8", "001CF800", "001CF918", "001CF998", "001CFCC8", "001CFD34", "002173CC", "002886F4", "00288670", "004C6778", "004C7680", "00167F20", "004C6CB4", "001D13B4", "0034C4B8", "002857C0", "0054A43C", "001D3E58", "001698C0", "004C710C", "0027F210", "00529A44"),
    "us": ("0002A038", "0002EF60", "001BB5E0", "001FF46C", "0002AEEC", "00032FA0", "001D7550", "001D6270", "0050C578", "001D770C", "00033BD0", "007B4C78", "007AC7F0", "001E395C", "0020E974", "001AE078", "001AF240", "001B0FD8", "00782710", "0078379C", "00536B2C", "00537B4C", "001CD7B4", "00285790", "001D14D0", "001CCB10", "004B8B00", "0001D5D0", "00284EB4", "0027CFD0", "000124F4", "00547FBC", "001D0208", "00283910", "00202464", "00203788", "00015DDC", "006D8B4C", "001CC7C0", "003DBAB8", "007BE4D8", "001D2E60", "001C6A10", "007C0D68", "007C0F68", "006D94FC", "006D90DC", "00016658", "0001638C", "00016838", "007BE738", "00016E10", "000102AC", "00017EB4", "002680BC", "00267DC4", "00019A94", "001CC1E4", "001CC6D8", "001CC94C", "001CCDA4", "001CCE80", "001CCF68", "001CD6A4", "001CD8CC", "001CDBA0", "001CDCC0", "001CDD7C", "001CDDEC", "001CC900", "001CC9C0", "001CCA8C", "001CCAE8", "001CCC98", "001CD044", "001CD864", "001CD898", "001CDC2C", "001CDE28", "001CC0E0", "001CC160", "001CC2E4", "001CC2F0", "001CC30C", "001CCA44", "001CD444", "001CD730", "001CD940", "001CD9A8", "001CD9E0", "001CDAF8", "001CDB78", "001CDEA8", "001CDF14", "002153FC", "00286734", "002866B0", "004C47B8", "004C56C0", "00166628", "004C4CF4", "001CF594", "0034A4F8", "00283800", "0054847C", "001D2038", "00167FC8", "004C514C", "0027D250", "00527A84"),
    "jp": ("0002A038", "0002EF38", "001BB688", "001FF7C0", "0002AEC4", "00032F80", "001D76D0", "001D63F0", "0050CE68", "001D788C", "00033B78", "007B5568", "007AD0E0", "001E3BBC", "0020F264", "001AE120", "001AF2E8", "001B1080", "00783000", "0078408C", "0053741C", "0053843C", "001CD934", "00286080", "001D1650", "001CCC90", "004B93F0", "0001D5D0", "002857A4", "0027D8C0", "000124F4", "005488AC", "001D0388", "00284200", "00202D54", "00204078", "00015DDC", "006D943C", "001CC940", "003DC3A8", "007BEDC8", "001D2FE0", "001C6B90", "007C1658", "007C1858", "006D9DEC", "006D99CC", "00016658", "0001638C", "00016838", "007BF028", "00016E10", "000102AC", "00017EB4", "002689AC", "002686B4", "00019A94", "001CC364", "001CC858", "001CCACC", "001CCF24", "001CD000", "001CD0E8", "001CD824", "001CDA4C", "001CDD20", "001CDE40", "001CDEFC", "001CDF6C", "001CCA80", "001CCB40", "001CCC0C", "001CCC68", "001CCE18", "001CD1C4", "001CD9E4", "001CDA18", "001CDDAC", "001CDFA8", "001CC260", "001CC2E0", "001CC464", "001CC470", "001CC48C", "001CCBC4", "001CD5C4", "001CD8B0", "001CDAC0", "001CDB28", "001CDB60", "001CDC78", "001CDCF8", "001CE028", "001CE094", "00215CEC", "00287024", "00286FA0", "004C50A8", "004C5FB0", "001665D8", "004C55E4", "001CF714", "0034ADE8", "002840F0", "00548D6C", "001D21B8", "00167F78", "004C5A3C", "0027DB40", "00528374"),
}
HOOKS = HOOKS_BY_REGION["eu"]


def battle_reads(source,region):
    title,script={"eu":(0x2D3A4,0x12A900),"jp":(0x2CF14,0x12A498),"us":(0x2CF34,0x12A500)}[region]
    functions=list(re.finditer(r"^void (?:func_|cv_original_)([0-9A-F]+)\(ppu_context\* ctx\) \{",source,re.M))
    changed=0
    for i,m in reversed(list(enumerate(functions))):
        address=int(m[1],16)
        if not (title<=address<title+20 or address==script):continue
        end=functions[i+1].start() if i+1<len(functions) else len(source);body=source[m.start():end]
        if title<=address<title+20:
            old="ctx->gpr[5] = vm_read32(ctx->gpr[5] + 0x4);"
            if body.count(old)!=2:raise SystemExit(f"Battle title read sites changed in {region}: {address:08X}")
            body=body.replace(old,"ctx->gpr[5] = cv_battle_read32(ctx->gpr[5] + 0x4,0x1u);");changed+=2
            if True:
                # The title prompt accepts the same confirm buttons as its menu.
                old="ctx->gpr[3] = (uint64_t)ppc_rlwinm((uint32_t)ctx->gpr[3], 0, 28, 28);"
                if body.count(old)!=1:raise SystemExit(f"Title Start test changed in {region}: {address:08X}")
                body=body.replace(old,"ctx->gpr[3] = cv_title_input(uint32_t(ctx->gpr[3]));")
        elif address==script:
            old="ctx->gpr[3] = vm_read32((ctx->gpr[3] + ctx->gpr[6]));"
            if body.count(old)!=1:raise SystemExit(f"Battle character read site changed in {region}")
            body=body.replace(old,"ctx->gpr[3] = cv_battle_read32((ctx->gpr[3] + ctx->gpr[6]),0x7Cu);");changed+=1
        source=source[:m.start()]+body+source[end:]
    if "cv_title_input(" in source:source='extern "C" unsigned cv_title_input(unsigned);\n'+source
    return source,changed


def modern_controls(source,region):
    player,input_fn,reg={"eu":("00174C28","0016F3C8","9"),"us":("00173290","0016DAD0","9"),"jp":("00173258","0016DA80","8")}[region]
    changed=False
    for key,address in (("player",player),("input",input_fn)):
        head=f"void func_{address}(ppu_context* ctx) {{"
        if head not in source:continue
        start=source.index(head);end=source.find("\nvoid ",start+1)
        if end<0:end=len(source)
        body=source[start:end]
        needle=("if (/* cond: bcctrl */ 1) { ps3_indirect_call(ctx); DRAIN_TRAMPOLINE(ctx); }" if key=="player" else f"        ctx->gpr[{reg}] = ~(ctx->gpr[{reg}] | ctx->gpr[{reg}]);")
        if key=="input" and body.count(needle)!=1:raise RuntimeError("Native modern input site changed")
        if needle not in body:raise RuntimeError("Native modern turn site changed")
        body=body.replace(needle,needle+"\n        cv_modern_turn();" if key=="player" else "        ctx->gpr[3] = cv_controls_input(uint32_t(ctx->gpr[3]));\n"+needle,1)
        if key=="input":
            body=body.replace(needle,f"        ctx->gpr[{reg}] = cv_controls_previous(uint32_t(ctx->gpr[{reg}]));\n"+needle,1)
        source=source[:start]+body+source[end:];changed=True
    if changed:source='extern "C" void cv_modern_turn();\nextern "C" unsigned cv_controls_input(unsigned);\nextern "C" unsigned cv_controls_previous(unsigned);\n'+source
    return source

def enemy_hold(source):
    # The one loop that runs every actor's own code each frame: "Frozen enemies" (cv_cheats.h) skips that call for one enemy.
    call="if (/* cond: bcctrl */ 1) { ps3_indirect_call(ctx); DRAIN_TRAMPOLINE(ctx); }"
    load="        ctx->gpr[3] = ctx->gpr[30] | 0x0;\n        ctx->gpr[4] = vm_read32((ctx->gpr[28] + ctx->gpr[4]));\n        ctx->gpr[4] = vm_read32(ctx->gpr[4] + 0x0);\n        ctx->ctr = (uint32_t)ctx->gpr[4];\n        "
    count=0
    for m in reversed(list(re.finditer(r"\| 0x2288;\n",source))):
        start=source.rfind("\nvoid ",0,m.start());end=source.find("\nvoid ",m.start())
        if end<0:end=len(source)
        body=source[start:end]
        if "cv_enemy_hold(" in body or body.count(call)!=1 or body.count(load+call)!=1 or "(0x578)" not in body:continue
        player=re.search(r"ctx->gpr\[3\] = \(int64_t\)\(int32_t\)\(\(uint32_t\)(0x[0-9A-F]+) << 16\);.*?ctx->gpr\[5\] = vm_read32\(ctx->gpr\[3\] \+ (-?0x[0-9A-F]+)\);",body,re.S)
        if not player:raise SystemExit("Actor loop: player pointer not found")
        address=(int(player[1],16)<<16)+int(player[2],16)
        body=body.replace(load+call,load+f"if (!cv_enemy_hold(uint32_t(ctx->gpr[30]), 0x{address:08X}u)) {{ ps3_indirect_call(ctx); DRAIN_TRAMPOLINE(ctx); }}")
        source=source[:start]+body+source[end:];count+=1
    if count:source='extern "C" int cv_enemy_hold(unsigned,unsigned);\n'+source
    return source,count

def play_time(source,region):
    timer={"eu":"001D027C","us":"001CE45C","jp":"001CE5DC"}[region]
    pair=("        ctx->lr = 0x00028A88; func_001D027C(ctx); DRAIN_TRAMPOLINE(ctx);\n"
          "        ctx->lr = 0x00028A8C; func_001D027C(ctx); DRAIN_TRAMPOLINE(ctx);")
    pair=pair.replace("001D027C",timer)
    count=source.count(pair)
    if count:
        source=source.replace(pair,"        cv_play_time_update(ctx);")
        source='struct ppu_context;\nvoid cv_play_time_update(ppu_context*);\n'+source
    return source,count



def door_skip(source,region):
    site,callee={"eu":("001AFCCC","0003BC10"),"us":("001AE25C","0003B810"),"jp":("001AE304","0003B7B8")}[region]
    label="loc_"+site+":\n"
    if label not in source:return source,0
    if source.count(label)!=1:raise RuntimeError("Ambiguous door patch site")
    start=source.index(label)+len(label);end=source.index("\n",start)
    line=source[start:end]
    native=f"ctx->lr = 0x{int(site,16)+4:08X}; func_{callee}(ctx); DRAIN_TRAMPOLINE(ctx);"
    if 'ps3_patch_flag("cv_door_skip")' in line:
        if native not in line or 'ctx->gpr[3] = (int64_t)(int32_t)(0);' not in line:raise RuntimeError("Door patch semantics changed")
        return source,1
    if line.strip()!=native:raise RuntimeError("Unrecognized native door site; refusing to patch")
    replacement='        { static volatile unsigned char* door_flag = nullptr; if (!door_flag) door_flag = ps3_patch_flag("cv_door_skip"); if (*door_flag) { ctx->gpr[3] = (int64_t)(int32_t)(0); } else { '+native+' } } /* verified local door skip */'
    source=source[:start]+replacement+source[end:]
    if 'extern "C" volatile unsigned char* ps3_patch_flag(' not in source:
        source='extern "C" volatile unsigned char* ps3_patch_flag(const char*);\n'+source
    return source,1

def main(finalize=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--discover", type=Path)
    parser.add_argument("--input", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--region", choices=sorted(HOOKS_BY_REGION), default="eu")
    args = parser.parse_args()
    global HOOKS
    HOOKS = HOOKS_BY_REGION[args.region]
    if args.discover:
        owners = {}
        battle_count=0
        timer_count=0
        door_count=0
        for path in sorted(args.discover.glob("ppu_recomp_*.cpp")):
            text = path.read_text(encoding="utf-8", errors="surrogateescape")
            _,verified=battle_reads(text,args.region)
            battle_count+=verified
            _,door_sites=door_skip(text,args.region)
            door_count+=door_sites
            _,timer_sites=play_time(text,args.region)
            timer_count+=timer_sites
            for address in HOOKS:
                definition = f"void func_{address}(ppu_context* ctx) {{"
                count = text.count(definition)
                if count:
                    if count != 1 or address in owners:
                        raise SystemExit(f"Ambiguous native-menu hook {address}")
                    owners[address] = path.resolve().as_posix()
        if len(owners) != len(HOOKS):
            raise SystemExit(f"Native-menu hooks missing from lift: {set(HOOKS)-owners.keys()}")
        if battle_count!=5:raise SystemExit(f"Expected five verified Battle read sites in {args.region}; found {battle_count}")
        if door_count!=1:raise SystemExit(f"Expected one verified door site in {args.region}; found {door_count}")
        if timer_count!=1:raise SystemExit(f"Expected one verified play-time pair; found {timer_count}")
        print(";".join(path.resolve().as_posix() for path in sorted(args.discover.glob("ppu_recomp_*.cpp"))))
        return
    if not args.input or not args.output:
        parser.error("Pass --discover or both --input and --output")
    source = args.input.read_text(encoding="utf-8", errors="surrogateescape")
    # Global PPU store fast-path: guard the 4 MiB s_coh_bitmap lookup with the
    # monotonic [s_coh_min_ea, s_coh_max_ea] bounding box so PPU stack stores
    # and all stores outside the SPU-reserved interval never touch the bitmap.
    _coh_old_decl = "extern int s_coh_armed;\nextern unsigned char s_coh_bitmap[];"
    _coh_new_decl = "extern int s_coh_armed;\nextern uint32_t s_coh_min_ea;\nextern uint32_t s_coh_max_ea;\nextern unsigned char s_coh_bitmap[];"
    _coh_old_chk  = "    if (__builtin_expect(s_coh_armed != 0, 0)) {"
    _coh_new_chk  = "    if (__builtin_expect(a >= s_coh_min_ea && a <= s_coh_max_ea, 0)) {"
    if _coh_old_decl in source and _coh_old_chk in source:
        source = source.replace(_coh_old_decl, _coh_new_decl, 1).replace(_coh_old_chk, _coh_new_chk, 1)
    for address in HOOKS:
        original = f"void func_{address}(ppu_context* ctx) {{"
        replacement = f"void cv_original_{address}(ppu_context* ctx) {{"
        if original not in source:
            continue
        if source.count(original) != 1:
            raise SystemExit(f"Expected exactly one definition for {address}; regenerate/check the lift")
        if address == HOOKS[8]:  # frame pacing, on the PPU thread in every FPS mode
            replacement += "\n    cv_cheats_frame();"
        source = source.replace(original, replacement)
    source,battle_count=battle_reads(source,args.region)
    first = re.search(r"^void (?:func_|cv_original_)[0-9A-F]+\(ppu_context\* ctx\) \{", source, re.M)
    if not first:
        raise SystemExit("No guest function found for cheat store wrappers")
    source = source[:first.start()] + '#include "cv_cheats_lift.h"\n' + source[first.start():]
    if battle_count:source=source.replace('#include "cv_cheats_lift.h"','#include "cv_cheats_lift.h"\n#include "cv_unlock_lift.h"')
    source,_=door_skip(source,args.region)
    _zloc = {
        "eu": ("loc_00539EB0", "loc_00539F80", "loc_00539CE0"),
        "us": ("loc_00537EF0", "loc_00537FC0", "loc_00537D20"),
        "jp": ("loc_005387E0", "loc_005388B0", "loc_00538610"),
    }.get(args.region)
    if _zloc and (_zloc[0] + ":\n") in source and "cv_native_spu_inflate(" not in source:
        hook_code = (
            f"{_zloc[0]}:\n"
            "        if (cv_native_spu_inflate(ctx)) {\n"
            f"            if (vm_read32(ctx->gpr[31] + 0xB8) == 1u) goto {_zloc[1]};\n"
            "            uint32_t _prod = vm_read32(ctx->gpr[30] + 0x14) - vm_read32(ctx->gpr[1] + 0x70);\n"
            "            vm_write32(ctx->gpr[1] + 0x74, _prod);\n"
            f"            if (_prod >= (uint32_t)ctx->gpr[25]) goto {_zloc[1]};\n"
            f"            goto {_zloc[2]};\n"
            "        }\n"
        )
        source = source.replace(_zloc[0] + ":\n", hook_code, 1)
        source = 'struct ppu_context;\nextern "C" int cv_native_spu_inflate(ppu_context*);\n' + source
    source,_=play_time(source,args.region)
    source,_=enemy_hold(source)
    source=modern_controls(source,args.region)
    enqueue="void func_00015AFC(ppu_context* ctx) {"
    if enqueue in source:
        if source.count(enqueue)!=1:raise RuntimeError("Ambiguous UI enqueue hook")
        source=source.replace(enqueue,"void cv_ui_original_enqueue(ppu_context* ctx) {")
    if finalize:source=finalize(source,args.region)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    if not args.output.exists() or args.output.read_text(encoding="utf-8", errors="surrogateescape") != source:
        args.output.write_text(source, encoding="utf-8", errors="surrogateescape", newline="\n")

if __name__ == "__main__":
    main()
