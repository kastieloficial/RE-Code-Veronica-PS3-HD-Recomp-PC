"""Appearance hooks layered on the shared native-menu/Battle transformation.
Finalize in memory so unchanged generated units retain their timestamp.
"""
import importlib.util
from pathlib import Path
base=Path(__file__).with_name('cv_native_menu_hooks.py')
spec=importlib.util.spec_from_file_location('cv_native_menu_hooks',base)
module=importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
def appearance(text,region):
    hooks={'jp':('0003ECC0','0004A3F8','0050CE68'), 'us':('0003ED18','0004A450','0050C578'), 'eu':('0003F118','0004A850','0050E538')}[region]
    for address in (*hooks[:2],{'jp':'001DBCA0','us':'001DBB20','eu':'001DD940'}[region]):
        old=f'void func_{address}(ppu_context* ctx) {{'
        if old in text:
            if text.count(old)!=1:raise SystemExit(f'Ambiguous appearance hook {address}')
            text=text.replace(old,f'void cv_original_{address}(ppu_context* ctx) {{')
    # SE request log (cv_se_log.cpp): the generic SE wrappers and request functions.
    se={'jp':('00195928','001985BC','00195A64','00195D18','00194CCC','00197FC8','001952D4','001DB3B0','001DB828','00195308'),
        'us':('00195968','001985FC','00195AA4','00195D58','00194D0C','00198008','00195314','001DB230','001DB6A8','00195348'),
        'eu':('00197308','00199F9C','00197444','001976F8','001966AC','001999A8','00196CB4','001DD050','001DD4C8','00196CE8')}[region]
    for address in se:
        old=f'void func_{address}(ppu_context* ctx) {{'
        if old in text:
            if text.count(old)!=1:raise SystemExit(f'Ambiguous SE log hook {address}')
            text=text.replace(old,f'void cv_original_{address}(ppu_context* ctx) {{')
    # Countdown digits (cv_combat_hud.cpp draws the port's readout instead).
    digits={'jp':'00161C80','us':'00161BD0','eu':'00162F28'}[region]
    old=f'void func_{digits}(ppu_context* ctx) {{'
    if old in text:
        if text.count(old)!=1:raise SystemExit(f'Ambiguous countdown hook {digits}')
        text=text.replace(old,f'void cv_original_{digits}(ppu_context* ctx) {{')
    # Room messages and cutscene subtitles (cv_message_replay.h): the glyph draw and
    # the message routine (two lifted entries), so 60 FPS frames can redraw the text.
    # Last address: the door step (cv_door_trace.h / cv_door_interpolation.h).
    for address in {'jp':('0015FF00','00160494','001604A0','0003B7B8'),
                    'us':('0015FBB0','001601EC','001601F8','0003B810'),
                    'eu':('00160A18','001611BC','001611C8','0003BC10')}[region]:
        old=f'void func_{address}(ppu_context* ctx) {{'
        if old in text:
            if text.count(old)!=1:raise SystemExit(f'Ambiguous message hook {address}')
            text=text.replace(old,f'void cv_original_{address}(ppu_context* ctx) {{')
    pace=f'void cv_original_{hooks[2]}(ppu_context* ctx) {{'
    if pace in text:
        text=text.replace(pace,pace+'\n    cv_appearance::frame(ctx);')
        text=text.replace('#include "cv_cheats_lift.h"','#include "cv_cheats_lift.h"\n#include "cv_appearance_runtime.h"')
    return text

module.main(appearance)
