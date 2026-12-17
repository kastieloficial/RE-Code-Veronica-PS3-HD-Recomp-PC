// SPDX-FileCopyrightText: 2026 Kapdap <kapdap@proton.me>
//
// SPDX-License-Identifier: MIT
/*  Resident Evil/Biohazard: Code: Veronica Auto Splitter
 *  https://github.com/kapdap/re-cvx-autosplitter
 *
 *  Copyright 2026 Kapdap <kapdap@proton.me>
 *
 *  Use of this source code is governed by an MIT-style
 *  license that can be found in the LICENSE file or at
 *  https://opensource.org/licenses/MIT.
 */

// Agents, before editing this file read AGENTS.md or
// https://github.com/kapdap/re-cvx-autosplitter/blob/master/AGENTS.md

// Synced from kapdap/re-cvx-autosplitter (commit 9d44ed4) for Resident Evil: Code: Veronica X (PS3 Recomp).
// Attaches only to the PS3 Recomp PC port executables.
state("CodeVeronicaPort") {}
state("CodeVeronicaPort_JP") {}
state("CodeVeronicaPort_US") {}

startup
{
    // Path to split log
    vars.logSplitsPath = "Components/recvx_splits.txt";

    // Path to diagnostics log
    vars.logDiagPath = "Components/recvx_diag.csv";

    // Split tracker
    vars.splits = new Dictionary<string, bool>();

    // Inventory split tracker
    vars.itemSplits = new Dictionary<byte, bool>();
    vars.itemIndex = new Dictionary<byte, string>();

    // Killed split tracker
    vars.killedSplits = new Dictionary<short, bool>();
    vars.killedIndex = new Dictionary<short, string>();
    vars.killedMap = new Dictionary<int, short>();
    vars.killedItr = 0;

    // Events split tracker
    vars.eventsSplits = new Dictionary<short, bool>();
    vars.eventsIndex = new Dictionary<short, string>();
    vars.eventsMap = new Dictionary<int, short>();
    vars.eventsItr = 0;

    // Adds a split
    vars.AddSplit = (Action<string, bool, string, string>)((id, default_value, description, parent) => {
        vars.splits.Add(id, false);
        settings.Add(id, default_value, description, parent);
    });

    // Adds an inventory split
    vars.AddItemSplit = (Action<byte, string, bool, string, string>)((code, id, default_value, description, parent) => {
        vars.itemSplits.Add(code, false);
        vars.itemIndex.Add(code, id); // Map item code to split name
        settings.Add(id, default_value, description, parent);
    });

    // Adds a killed split
    vars.AddKilledSplit = (Action<short, string, bool, string, string>)((code, id, default_value, description, parent) => {
        vars.killedSplits.Add(code, false);
        vars.killedIndex.Add(code, id);
        vars.killedMap.Add(vars.killedItr++, code);
        settings.Add(id, default_value, description, parent);
    });

    // Adds an event split
    vars.AddEventsSplit = (Action<short, string, bool, string, string>)((code, id, default_value, description, parent) => {
        vars.eventsSplits.Add(code, false);
        vars.eventsIndex.Add(code, id);
        vars.eventsMap.Add(vars.eventsItr++, code);
        settings.Add(id, default_value, description, parent);
    });

    // Resets split tracker
    vars.ResetSplits = (Action) (() => {
        List<string> keys = new List<string>(vars.splits.Keys);
        foreach(string key in keys)
            vars.splits[key] = false;
    });

    // Resets door split tracker
    vars.ResetDoorSplits = (Action) (() => {
        vars.doorsIndex = 0;
    });

    // Resets inventory split tracker
    vars.ResetItemSplits = (Action) (() => {
        List<byte> keys = new List<byte>(vars.itemSplits.Keys);
        foreach(byte key in keys)
            vars.itemSplits[key] = false;
    });

    // Resets killed split tracker
    vars.ResetKilledSplits = (Action) (() => {
        List<short> keys = new List<short>(vars.killedSplits.Keys);
        foreach(short key in keys)
            vars.killedSplits[key] = false;
    });

    // Resets events split tracker
    vars.ResetEventsSplits = (Action) (() => {
        List<short> keys = new List<short>(vars.eventsSplits.Keys);
        foreach(short key in keys)
            vars.eventsSplits[key] = false;
    });

    // Swaps 2 byte values
    vars.SwapBytes = (Func<ushort, ushort>)((value) => {
        int b1 = (value >> 0) & 0xff;
        int b2 = (value >> 8) & 0xff;

        return (ushort) (b1 << 8 | b2 << 0);
    });

    // Swaps 4 byte values
    vars.SwapBytesInt = (Func<uint, uint>)((value) => {
        return ((value & 0x000000ff) << 24) +
            ((value & 0x0000ff00) << 8) +
            ((value & 0x00ff0000) >> 8) +
            ((value & 0xff000000) >> 24);
    });

    // Checks if a specific bit in value is set
    vars.BitCheck = new Func<byte, int, bool>((byte val, int b) => (val & (1 << b)) != 0);

    settings.Add("time", true, "Timing Methods (Only enable 1 option)");
    settings.Add("FRT", false, "Load Remover Time (IGT)", "time");
    settings.SetToolTip("FRT", "Frame accurate load remover time based on the in-game time");
    settings.Add("RRT", false, "Load Remover Time (RTA)", "time");
    settings.SetToolTip("RRT", "Real time based accurate load remover time");
    settings.Add("LRT", false, "Load Remover Time (RTA) (Old)", "time");
    settings.SetToolTip("LRT", "Pauses the timer during door loads (old method)");

    settings.Add("doorSplits", true, "Doors (Only enable 1 option)");
    settings.SetToolTip("doorSplits", "Enables door splits for the selected route");
    settings.Add("anySplits", false, "any% (336 splits)", "doorSplits");
    settings.Add("anySplitsDS", false, "any% (Doorskip) (338 splits)", "doorSplits");
    settings.Add("rocketSplits", false, "Rocket Launcher (334 splits)", "doorSplits");
    settings.Add("rocketSplitsDS", false, "Rocket Launcher (Doorskip) (336 splits)", "doorSplits");
    settings.Add("knifeSplits", false, "Knife Only (336 splits)", "doorSplits");
    settings.Add("knifeSplitsDS", false, "Knife Only (Doorskip) (338 splits)", "doorSplits");
    settings.Add("srankSplits", false, "S-Rank (344 splits)", "doorSplits");
    settings.Add("srankSplitsDS", false, "S-Rank (Glitchless) (Doorskip) (346 splits)", "doorSplits");
    settings.Add("srankSplitsDSGL", false, "S-Rank (Glitched) (Doorskip) (348 splits)", "doorSplits");
    settings.Add("basicSplits", false, "Basic (All doors)", "doorSplits");
    settings.SetToolTip("basicSplits", "Splits on every door transition");

    settings.Add("bosses", true, "Bosses");
    vars.AddEventsSplit(215, "bandersnatchSpawned", false, "Bandersnatch (Spawned)", "bosses");
    vars.AddKilledSplit(133, "bandersnatchKilled", false, "Bandersnatch (Killed)", "bosses");
    vars.AddEventsSplit(129, "drZombieSpawned", false, "Dr. Zombie (Spawned)", "bosses");
    vars.AddKilledSplit(35, "drZombieKilled", false, "Dr. Zombie (Killed)", "bosses");
    vars.AddEventsSplit(169, "tyrant1Spawned", false, "Palace Tyrant (Spawned)", "bosses");
    vars.AddKilledSplit(89, "tyrant1Killed", false, "Palace Tyrant (Killed)", "bosses");
    vars.AddEventsSplit(269, "tyrant2Spawned", false, "Plane Tyrant (Spawned)", "bosses");
    vars.AddKilledSplit(185, "tyrant2Killed", false, "Plane Tyrant (Killed)", "bosses");
    vars.AddEventsSplit(305, "nosferatuSpawned", false, "Nosferatu (Spawned)", "bosses");
    vars.AddKilledSplit(205, "nosferatuKilled", false, "Nosferatu (Killed)", "bosses");
    vars.AddKilledSplit(248, "gulpWormKilled", false, "Tomb Gulp Worm (Killed)", "bosses");
    vars.AddEventsSplit(346, "albinoidSpawned", false, "Albinoid (Spawned)", "bosses");
    vars.AddKilledSplit(221, "albinoidKilled", false, "Albinoid (Killed)", "bosses");
    vars.AddKilledSplit(357, "alexia1Killed", false, "Alexia 1 (Killed)", "bosses");
    vars.AddSplit("alexia2Spawned", false, "Alexia 2 (Spawned)", "bosses");
    vars.AddKilledSplit(348, "alexia2Killed", false, "Alexia 2 (Killed)", "bosses");
    vars.AddKilledSplit(349, "alexia3Killed", false, "Alexia 3 (Killed)", "bosses");

    settings.Add("eventsNew", true, "Events");
    vars.AddEventsSplit(95, "partTwoEvent", false, "Antartic Transport Terminal", "eventsNew");
    settings.SetToolTip("partTwoEvent", "Splits at the start of part two");
    vars.AddEventsSplit(304, "helipadEvent", false, "Antartic Helipad", "eventsNew");
    settings.SetToolTip("helipadEvent", "Splits when Claire and Steve arrive at the helipad");
    vars.AddEventsSplit(366, "chrisEvent", false, "Start as Chris", "eventsNew");
    settings.SetToolTip("chrisEvent", "Splits when taking control of Chris on Rockfort Island");
    vars.AddSplit("endGame", true, "End Game", "eventsNew");
    settings.SetToolTip("endGame", "Splits when the game rank screen is displayed");

    settings.Add("weapongroup", true, "Weapons");
    vars.AddSplit("combatKnife", false, "Combat Knife", "weapongroup");
    vars.AddItemSplit(0x09, "handgun", false, "Handgun", "weapongroup");
    vars.AddSplit("subMachineGun", false, "Sub Machine Gun", "weapongroup");
    vars.AddItemSplit(0x21, "goldLugers", false, "Gold Lugers", "weapongroup");
    vars.AddItemSplit(0x06, "grenadeLauncher", false, "Grenade Launcher", "weapongroup");
    vars.AddItemSplit(0x07, "bowGun", false, "Bow Gun", "weapongroup");
    vars.AddItemSplit(0x04, "shotgun", false, "Shotgun", "weapongroup");
    vars.AddItemSplit(0x0B, "linearLauncher", false, "Linear Launcher", "weapongroup");

    settings.Add("keygroup", true, "Keys (Rockfort)");
    vars.AddItemSplit(0x54, "padlockKey", false, "Padlock Key", "keygroup");
    vars.AddItemSplit(0x44, "goldKey", false, "Gold Key", "keygroup");
    vars.AddItemSplit(0x43, "silverKey", false, "Silver Key", "keygroup");
    vars.AddItemSplit(0x4B, "airportKey", false, "Airport Key", "keygroup");
    vars.AddItemSplit(0x61, "chemStorageKey", false, "Chem. Storage Key", "keygroup");
    vars.AddItemSplit(0x60, "turnTableKey", false, "Turn Table Key", "keygroup");

    settings.Add("keyantarcticagroup", true, "Keys (Antarctica)");
    vars.AddItemSplit(0x5A, "miningRoomKey", false, "Mining Room Key", "keyantarcticagroup");
    vars.AddItemSplit(0x59, "machineRoomKey", false, "Machine Room Key", "keyantarcticagroup");
    vars.AddItemSplit(0x36, "craneKey", false, "Crane Key", "keyantarcticagroup");
    vars.AddItemSplit(0x5C, "sterileRoomKey", false, "Sterile Room Key", "keyantarcticagroup");

    settings.Add("toolsgroup", true, "Tools");
    vars.AddItemSplit(0x52, "extinguisher", false, "Extinguisher", "toolsgroup");
    vars.AddItemSplit(0x35, "steeringWheel", false, "Steering Wheel", "toolsgroup");
    vars.AddItemSplit(0x4D, "skeletonPicture", false, "Skeleton Picture", "toolsgroup");
    vars.AddItemSplit(0x33, "glassEye", false, "Glass Eye", "toolsgroup");
    vars.AddItemSplit(0x67, "rustedSword", false, "Rusted Sword", "toolsgroup");
    vars.AddItemSplit(0x34, "pianoRoll", false, "Piano Roll", "toolsgroup");
    vars.AddItemSplit(0x41, "controlLever", false, "Control Lever", "toolsgroup");
    vars.AddItemSplit(0x5B, "barCodeSticker", false, "Bar Code Sticker", "toolsgroup");
    vars.AddItemSplit(0x27, "gasMask", false, "Gas Mask", "toolsgroup");
    vars.AddItemSplit(0x5E, "batteryPack", false, "Battery Pack", "toolsgroup");
    vars.AddItemSplit(0x5D, "doorKnob", false, "Door Knob", "toolsgroup");
    vars.AddItemSplit(0x64, "tankObject", false, "Tank Object", "toolsgroup");
    vars.AddItemSplit(0x51, "halberd", false, "Halberd", "toolsgroup");
    vars.AddItemSplit(0x75, "paperWeight", false, "Paper Weight", "toolsgroup");

    settings.Add("cardgroup", true, "Cards");
    vars.AddItemSplit(0x3E, "biohazardCard", false, "Biohazard Card", "cardgroup");
    vars.AddItemSplit(0x4C, "emblemCard", false, "Emblem Card", "cardgroup");
    vars.AddItemSplit(0x69, "securityCard", false, "Security Card", "cardgroup");

    settings.Add("emblemgroup", true, "Emblems");
    vars.AddItemSplit(0x3B, "hawkEmblem", false, "Hawk Emblem", "emblemgroup");
    vars.AddItemSplit(0x56, "spAlloyEmblem", false, "Sp. Alloy Emblem", "emblemgroup");
    vars.AddItemSplit(0x53, "briefcase", false, "Briefcase", "emblemgroup");
    vars.AddItemSplit(0x55, "tg01", false, "TG-01", "emblemgroup");

    settings.Add("proofgroup", true, "Proofs");
    vars.AddItemSplit(0x46, "navyProof", false, "Navy Proof", "proofgroup");
    vars.AddItemSplit(0x45, "armyProof", false, "Army Proof", "proofgroup");
    vars.AddSplit("airForceProof", false, "Air Force Proof", "proofgroup");
    vars.AddSplit("airForceProofChris", false, "Air Force Proof (Chris)", "proofgroup");

    settings.Add("jewelgroup", true, "Family Jewels");
    vars.AddItemSplit(0x2B, "alexandersPierce", false, "Alexander's Pierce", "jewelgroup");
    vars.AddItemSplit(0x6B, "alexiasChoker", false, "Alexia's Choker", "jewelgroup");
    vars.AddItemSplit(0x2D, "alfredsRing", false, "Alfred's Ring", "jewelgroup");
    vars.AddItemSplit(0x2C, "alexandersJewel", false, "Alexander's Jewel", "jewelgroup");
    vars.AddItemSplit(0x6C, "alexiasJewel", false, "Alexia's Jewel", "jewelgroup");
    vars.AddItemSplit(0x2E, "alfredsJewel", false, "Alfred's Jewel", "jewelgroup");

    settings.Add("tigergroup", true, "Tiger Jewels");
    vars.AddItemSplit(0x70, "blueJewel", false, "Blue Jewel", "tigergroup");
    vars.AddItemSplit(0x6F, "redJewel", false, "Red Jewel", "tigergroup");

    settings.Add("dragonflygroup", true, "Dragonflies");
    vars.AddItemSplit(0x77, "silverDragonfly", false, "Silver Dragonfly", "dragonflygroup");
    vars.AddItemSplit(0x76, "silverDragonflyObject", false, "Silver Dragonfly (No Wings)", "dragonflygroup");
    vars.AddItemSplit(0x42, "goldDragonfly", false, "Gold Dragonfly", "dragonflygroup");
    vars.AddItemSplit(0x4F, "goldDragonflyObject", false, "Gold Dragonfly (No Wings)", "dragonflygroup");
    vars.AddItemSplit(0x78, "wingObject", false, "Wing Object (First Pickup)", "dragonflygroup");

    settings.Add("antgroup", true, "Ants");
    vars.AddItemSplit(0x3C, "queenAntObject", false, "Queen Ant Object", "antgroup");
    vars.AddItemSplit(0x3D, "kingAntObject", false, "King Ant Object", "antgroup");

    settings.Add("valvegroup", true, "Valves");
    vars.AddItemSplit(0x57, "valveHandle", false, "Valve Handle", "valvegroup");
    vars.AddSplit("octaValveHandle", false, "Octa Valve Handle", "valvegroup");
    vars.AddSplit("octaValveHandleChris", false, "Octa Valve Handle (Chris)", "valvegroup");
    vars.AddItemSplit(0x72, "sqValveHandle", false, "Sq. Valve Handle", "valvegroup");
    vars.AddItemSplit(0x71, "squaresocket", false, "Square Socket", "valvegroup");

    settings.Add("clementgroup", true, "Clement");
    vars.AddItemSplit(0x63, "clementSigma", false, "Clement Sigma", "clementgroup");
    vars.AddItemSplit(0x62, "clementAlpha", false, "Clement Alpha", "clementgroup");
    vars.AddItemSplit(0x90, "clementMixture", false, "Clement Mixture", "clementgroup");

    settings.Add("plategroup", true, "Eagle Plates");
    vars.AddSplit("eaglePlateDiorama", false, "Eagle Plate (Diorama Room)", "plategroup");
    vars.AddSplit("eaglePlateUmbrella", false, "Eagle Plate (Umbrella Meeting Room)", "plategroup");
    vars.AddSplit("eaglePlateWaterPool", false, "Eagle Plate (Water Pool)", "plategroup");

    settings.Add("musicboxgroup", true, "Music Box Plates");
    vars.AddSplit("musicBoxPlate", false, "Music Box Plate", "musicboxgroup");
    vars.AddSplit("musicBoxPlateChris", false, "Music Box Plate (Chris)", "musicboxgroup");

    settings.Add("containers", true, "Containers");
    vars.AddItemSplit(0x74, "earthenwareVase", false, "Earthenware Vase", "containers");
    settings.SetToolTip("earthenwareVase", "Contains the Queen Ant Object");
    vars.AddItemSplit(0x7E, "plantPot", false, "Plant Pot", "containers");
    settings.SetToolTip("plantPot", "Contains the Machine Room Key");
    vars.AddItemSplit(0x79, "crystal", false, "Crystal", "containers");
    settings.SetToolTip("crystal", "Contains the Security Card for Claire");
    vars.AddItemSplit(0x6A, "securityFile", false, "Security File", "containers");
    settings.SetToolTip("securityFile", "Contains the Security Card for Chris");

    // Items that are not normally used in a speedrun
    settings.Add("othergroup", false, "Other");
    vars.AddItemSplit(0x40, "detonator", false, "Detonator", "othergroup");
    vars.AddItemSplit(0x95, "emptyExtinguisher", false, "Empty Extinguisher", "othergroup");
    vars.AddItemSplit(0x68, "hemostatic", false, "Hemostatic", "othergroup");
    vars.AddItemSplit(0x49, "idCard", false, "ID Card", "othergroup");
    vars.AddItemSplit(0x48, "keyWithTag", false, "Key With Tag", "othergroup");
    settings.SetToolTip("keyWithTag", "Changes to Storage Key when examined.");
    vars.AddItemSplit(0x32, "lockpick", false, "Lockpick", "othergroup");
    vars.AddItemSplit(0x88, "lugerReplica", false, "Luger Replica", "othergroup");
    vars.AddItemSplit(0x73, "serum", false, "Serum", "othergroup");

    // Weapons that are not normally used in a speedrun
    settings.Add("otherweapongroup", false, "Other (Weapons)");
    vars.AddItemSplit(0x02, "assaultRifle", false, "Assault Rifle", "otherweapongroup");
    vars.AddItemSplit(0x0A, "customHandgun", false, "Custom Handgun", "otherweapongroup");
    vars.AddItemSplit(0x83, "enhancedHandgun", false, "Enhanced Handgun", "otherweapongroup");
    vars.AddItemSplit(0x8E, "m1p", false, "M-100P", "otherweapongroup");
    vars.AddItemSplit(0x20, "magnum", false, "Magnum", "otherweapongroup");
    vars.AddItemSplit(0x03, "sniperRifle", false, "Sniper Rifle", "otherweapongroup");
    vars.AddSplit("subMachineGunChris", false, "Sub Machine Gun (Chris)", "otherweapongroup");

    settings.Add("events", true, "Events (Old)");
    settings.SetToolTip("events", "Disable door splits to enable legacy event splits");
    vars.AddSplit("tyrantPlane", false, "Tyrant Plane Fight", "events");
    settings.SetToolTip("tyrantPlane", "Splits when Claire opens the door to the cargo hold");
    vars.AddSplit("antarcticaBase", false, "Antartic Transport Terminal", "events");
    settings.SetToolTip("antarcticaBase", "Splits during the cutscene when the plane crashes into the Antartic Transport Terminal");
    vars.AddSplit("nosferatuFight", false, "Nosferatu Fight", "events");
    settings.SetToolTip("nosferatuFight", "Splits during the cutscene when Claire and Steve arrive at the helipad");
    vars.AddSplit("startChris", false, "Start as Chris", "events");
    settings.SetToolTip("startChris", "Splits during cutscene when Chris arrives at Rockfort Island");

    // Splitter Options
    settings.Add("optionsGroup", false, "Options");
    settings.Add("logSplits", false, "Log Splits", "optionsGroup");
    settings.SetToolTip("logSplits", "Split log is saved to LiveSplit/" + vars.logSplitsPath);
    settings.Add("logDiag", false, "Log Diagnostics", "optionsGroup");
    settings.SetToolTip("logDiag", "Diagnostics are saved to LiveSplit/" + vars.logDiagPath);
    settings.Add("highRes", false, "High Resolution Timer (Experimental)", "optionsGroup");
    settings.SetToolTip("highRes", "(Experimental) Poll background threads every 1 ms instead of ~15 ms");

    // Contributors list
    settings.Add("contributors", false, "Contributors");
    settings.Add("contributors1", false, "TheDementedSalad (https://www.twitch.tv/thedementedsalad)", "contributors");
    settings.SetToolTip("contributors1", "Added support for load remover time");
    settings.Add("contributors2", false, "redshines (https://www.twitch.tv/redshines)", "contributors");
    settings.SetToolTip("contributors2", "Door split routes and testing");
    settings.Add("contributors3", false, "Kastiel (https://github.com/kastieloficial)", "contributors");
    settings.SetToolTip("contributors3", "PS3 static recomp and support");

    // Application information
    settings.Add("infogroup", false, "Info");
    settings.Add("infogroup1", false, "Resident Evil: Code: Veronica Auto Splitter by Kapdap", "infogroup");
    settings.Add("infogroup2", false, "Website: https://github.com/kapdap/re-cvx-autosplitter", "infogroup");
    settings.Add("infogroup3", false, "Last Update: 2026-11-03T16:43:00+1300", "infogroup");
}

init
{
    IntPtr basePointer = IntPtr.Zero; // Emulator virtual memory base pointer
    IntPtr productPointer = IntPtr.Zero; // Product code memory pointer

    IntPtr timePtr = IntPtr.Zero;
    IntPtr roomPtr = IntPtr.Zero;
    IntPtr screenPtr = IntPtr.Zero;
    IntPtr healthPtr = IntPtr.Zero;
    IntPtr statusPtr = IntPtr.Zero;
    IntPtr characterPtr = IntPtr.Zero;
    IntPtr inventoryPtr = IntPtr.Zero;
    IntPtr doorFlagPtr = IntPtr.Zero;
    IntPtr enemyPtr = IntPtr.Zero;
    IntPtr killedPtr = IntPtr.Zero;
    IntPtr eventsPtr = IntPtr.Zero;

    object sync = new object(); // Thread state lock
    var queue = new Queue<ExpandoObject>(); // Split queue, oldest first

    dynamic last = new ExpandoObject(); // Last computed time and delta
    last.delta = 0;
    last.time = -1;
    last.igt = -1; // Last in game timer used
    last.readStamp = 0L; // When that timer was read
    last.real = 0;
    last.stamp = System.Diagnostics.Stopwatch.GetTimestamp();

    vars.start = false; // Start this tick
    vars.split = false; // Split this tick
    vars.queue = null; // Last queued split

    vars.lastSplit = String.Empty; // Name of the most recent split
    vars.productCode = String.Empty; // Used to detect when the game release has changed
    vars.isBigEndian = false; // Console uses big endian (e.g. PS3 and GCN)
    vars.console = String.Empty; // Console code (PS3, PS2, GCN)
    vars.doorsIndex = 0; // Current door split index
    vars.doorsEnabled = // Door splits enabled
        settings["basicSplits"]    ||
        settings["anySplits"]      ||
        settings["anySplitsDS"]    ||
        settings["rocketSplits"]   ||
        settings["rocketSplitsDS"] ||
        settings["knifeSplits"]    ||
        settings["knifeSplitsDS"]  ||
        settings["srankSplits"]    ||
        settings["srankSplitsDS"]  ||
        settings["srankSplitsDSGL"];

    // Supported game release product codes and associated memory pointers
    vars.productPointers = new Dictionary<string, Dictionary<string, int>>();
    vars.productPointers.Add("GCDJ08", new Dictionary<string, int>
    { // [GCN] [JP] Biohazard: Code: Veronica Kanzenban
        { "timePtr", 0x00438B9C },
        { "roomPtr", 0x00438BB0 },
        { "screenPtr", 0x00438349 },
        { "healthPtr", 0x004378FC },
        { "statusPtr", 0x00437579 },
        { "doorFlagPtr", 0x00438363 },
        { "characterPtr", 0x00438380 },
        { "inventoryPtr", 0x0043856C },
        { "enemyPtr", 0x0041C1F0 },
        { "killedPtr", 0x0043848C },
        { "eventsPtr", 0x0043838C }
    });
    vars.productPointers.Add("GCDE08", new Dictionary<string, int>
    { // [GCN] [US] Resident Evil: Code: Veronica X
        { "timePtr", 0x004345BC },
        { "roomPtr", 0x004345D0 },
        { "screenPtr", 0x00433D69 },
        { "healthPtr", 0x0043331C },
        { "statusPtr", 0x00432F99 },
        { "doorFlagPtr", 0x00433D83 },
        { "characterPtr", 0x00433DA0 },
        { "inventoryPtr", 0x00433F8C },
        { "enemyPtr", 0x00417C10 },
        { "killedPtr", 0x00433EAC },
        { "eventsPtr", 0x00433DAC }
    });
    vars.productPointers.Add("GCDP08", new Dictionary<string, int>
    { // [GCN] [EU] Resident Evil: Code: Veronica X
        { "timePtr", 0x00438B5C },
        { "roomPtr", 0x00438B70 },
        { "screenPtr", 0x00438309 },
        { "healthPtr", 0x004378BC },
        { "statusPtr", 0x00437539 },
        { "doorFlagPtr", 0x00438323 },
        { "characterPtr", 0x00438340 },
        { "inventoryPtr", 0x0043852C },
        { "enemyPtr", 0x0041C1B0 },
        { "killedPtr", 0x0043844C },
        { "eventsPtr", 0x0043834C }
    });
    vars.productPointers.Add("SLPM_650.22", new Dictionary<string, int>
    { // [PS2] [JP] Biohazard: Code: Veronica Kanzenban
        { "timePtr", 0x004314A0 },
        { "roomPtr", 0x004314B4 },
        { "screenPtr", 0x00430C4C },
        { "healthPtr", 0x004301FC },
        { "statusPtr", 0x0042FE6A },
        { "doorFlagPtr", 0x00430C64 },
        { "characterPtr", 0x00430C84 },
        { "inventoryPtr", 0x00430E70 },
        { "enemyPtr", 0x00403DE0 },
        { "killedPtr", 0x00430D90 },
        { "eventsPtr", 0x00430C90 }
    });
    vars.productPointers.Add("SLUS_201.84", new Dictionary<string, int>
    { // [PS2] [US] Resident Evil: Code: Veronica X
        { "timePtr", 0x004339A0 },
        { "roomPtr", 0x004339B4 },
        { "screenPtr", 0x0043314C },
        { "healthPtr", 0x004326FC },
        { "statusPtr", 0x0043236A },
        { "doorFlagPtr", 0x00433164 },
        { "characterPtr", 0x00433184 },
        { "inventoryPtr", 0x00433370 },
        { "enemyPtr", 0x004062E0 },
        { "killedPtr", 0x00433290 },
        { "eventsPtr", 0x00433190 }
    });
    vars.productPointers.Add("SLES_503.06", new Dictionary<string, int>
    { // [PS2] [EU] Resident Evil: Code: Veronica X
        { "timePtr", 0x0044A1D0 },
        { "roomPtr", 0x0044A1E4 },
        { "screenPtr", 0x0044997C },
        { "healthPtr", 0x00448F2C },
        { "statusPtr", 0x00448B9A },
        { "doorFlagPtr", 0x00449994 },
        { "characterPtr", 0x004499B4 },
        { "inventoryPtr", 0x00449BA0 },
        { "enemyPtr", 0x0041CB10 },
        { "killedPtr", 0x00449AC0 },
        { "eventsPtr", 0x004499C0 }
    });
    vars.productPointers.Add("NPUB30467", new Dictionary<string, int>
    { // [PS3] [US] Resident Evil Code: Veronica X HD
        { "timePtr", 0x00BB3DB8 },
        { "roomPtr", 0x00BB3DCC },
        { "screenPtr", 0x00BB3565 },
        { "healthPtr", 0x00BDEA1C },
        { "statusPtr", 0x00BDE689 },
        { "doorFlagPtr", 0x00BB357F },
        { "characterPtr", 0x00BB359C },
        { "inventoryPtr", 0x00BB3788 },
        { "enemyPtr", 0x00BDEB78 },
        { "killedPtr", 0x00BB36A8 },
        { "eventsPtr", 0x00BB35A8 }
    });
    vars.productPointers.Add("NPEB00553", new Dictionary<string, int>
    { // [PS3] [EU] Resident Evil Code: Veronica X
        { "timePtr", 0x00BC40B8 },
        { "roomPtr", 0x00BC40CC },
        { "screenPtr", 0x00BC3865 },
        { "healthPtr", 0x00BEED1C },
        { "statusPtr", 0x00BEE989 },
        { "doorFlagPtr", 0x00BC387F },
        { "characterPtr", 0x00BC389C },
        { "inventoryPtr", 0x00BC3A88 },
        { "enemyPtr", 0x00BEEE78 },
        { "killedPtr", 0x00BC39A8 },
        { "eventsPtr", 0x00BC38A8 }
    });
    vars.productPointers.Add("NPJB00135", new Dictionary<string, int>
    { // [PS3] [JP] Biohazard Code: Veronica Kanzenban
        { "timePtr", 0x00BB3E38 },
        { "roomPtr", 0x00BB3E4C },
        { "screenPtr", 0x00BB35E5 },
        { "healthPtr", 0x00BDEA9C },
        { "statusPtr", 0x00BDE709 },
        { "doorFlagPtr", 0x00BB35FF },
        { "characterPtr", 0x00BB361C },
        { "inventoryPtr", 0x00BB3808 },
        { "enemyPtr", 0x00BDEBF8 },
        { "killedPtr", 0x00BB3728 },
        { "eventsPtr", 0x00BB3628 }
    });

    vars.productOffsets = new Dictionary<string, List<int>>();
    vars.productOffsets.Add("PS2", new List<int>()
    {
        0x00012610,
        0x000155D0,
        0x00015B90
    });

    // Any% Glitched and Glitchless Non-Doorskip Non-LTR
    vars.anySplits = new List<int>()
    {
        1,    2,    3,    5,    8,    9,    4,    9,    8,    5,
        3,    2,    3,    5,    8,    9,    8,    5,    3,    10,
        268,  256,  258,  263,  261,  263,  258,  263,  261,  263,
        258,  256,  269,  270,  1027, 1024, 1025, 1026, 1025, 1024,
        1027, 1029, 269,  256,  268,  777,  776,  769,  783,  778,
        786,  785,  789,  790,  768,  771,  772,  771,  768,  770,
        777,  776,  769,  785,  784,  785,  789,  790,  780,  782,
        780,  769,  776,  781,  782,  781,  776,  777,  770,  768,
        771,  772,  771,  768,  770,  777,  268,  256,  258,  263,
        260,  263,  258,  264,  265,  266,  512,  513,  515,  517,
        515,  513,  512,  266,  265,  264,  258,  263,  262,  263,
        258,  256,  268,  10,   3,    5,    8,    16,   11,   12,
        11,   13,   14,   15,   14,   13,   11,   16,   8,    5,
        3,    10,   268,  256,  258,  267,  258,  264,  265,  266,
        512,  513,  515,  516,  518,  519,  518,  517,  516,  515,
        513,  512,  266,  265,  264,  258,  256,  269,  270,  1024,
        1025, 1280, 1025, 1024, 1025, 1026, 1025, 1024, 1025, 1026,
        1028, 791,  268,  256,  269,  270,  1027, 1024, 1025, 1280,
        1281, 1280, 1536, 1539, 1541, 1544, 1541, 1545, 1541, 1542,
        1543, 1542, 1541, 1545, 1541, 1539, 1540, 1539, 1536, 1541,
        1542, 1543, 1542, 1541, 1538, 1541, 1536, 1539, 1541, 1542,
        1546, 1814, 1815, 1804, 1792, 1800, 1792, 1804, 1795, 1793,
        1798, 1799, 1803, 1797, 1803, 1799, 1798, 1793, 1795, 1806,
        1810, 1809, 1804, 1809, 1810, 1806, 1795, 1793, 1811, 1794,
        1811, 1793, 1798, 1799, 1803, 1808, 1805, 2052, 2050, 2049,
        2048, 2049, 2050, 2049, 2048, 2049, 2048, 2049, 2050, 2052,
        1805, 1808, 1807, 1806, 1813, 1812, 1796, 1812, 1813, 1798,
        1793, 1811, 1794, 1817, 1802, 1817, 1794, 1811, 1793, 1798,
        1800, 2313, 2304, 2307, 2308, 2307, 2304, 2309, 2310, 2309,
        2314, 2317, 2316, 2318, 2316, 2320, 2321, 2322, 2321, 2320,
        2316, 2318, 2316, 2317, 2314, 2315, 2314, 2309, 2314, 2317,
        2319, 2330, 2331, 2333, 2332, 2336, 2324, 2325, 2324, 2336,
        2320, 2336, 2324, 2327, 2328, 2327, 2329, 2327, 2324, 2326,
        2331, 2333, 2334, 2335, 2334
    };

    // Any% Glitched and Glitchless Doorskip LTR
    vars.anySplitsDS = new List<int>()
    {
        1,    2,    3,    5,    8,    9,    4,    9,    8,    5,
        3,    2,    3,    5,    8,    9,    8,    5,    3,    10,
        268,  256,  258,  263,  261,  263,  258,  263,  261,  263,
        258,  256,  269,  270,  1027, 1024, 1025, 1026, 1025, 1024,
        1027, 1029, 269,  256,  268,  777,  776,  769,  783,  778,
        786,  785,  789,  790,  768,  771,  772,  771,  768,  770,
        777,  776,  769,  785,  784,  785,  789,  790,  780,  782,
        780,  769,  776,  781,  782,  781,  776,  777,  770,  768,
        771,  772,  771,  768,  770,  777,  268,  256,  258,  263,
        260,  263,  258,  264,  265,  266,  512,  513,  515,  517,
        515,  513,  512,  266,  265,  264,  258,  263,  262,  263,
        258,  256,  268,  10,   3,    5,    8,    16,   11,   12,
        11,   13,   14,   15,   14,   13,   11,   16,   8,    5,
        3,    10,   268,  256,  258,  267,  258,  264,  265,  266,
        512,  513,  515,  516,  518,  519,  518,  517,  516,  515,
        513,  512,  266,  265,  264,  258,  256,  269,  270,  1024,
        1025, 1280, 1025, 1024, 1025, 1026, 1025, 1024, 1025, 1026,
        1028, 791,  268,  256,  269,  270,  1027, 1024, 1025, 1280,
        1281, 1280, 1536, 1539, 1541, 1544, 1541, 1545, 1541, 1542,
        1543, 1542, 1541, 1545, 1541, 1539, 1540, 1539, 1536, 1541,
        1542, 1543, 1542, 1541, 1538, 1541, 1536, 1539, 1541, 1542,
        1546, 1814, 1815, 1804, 1792, 1800, 1792, 1804, 1795, 1793,
        1798, 1799, 1803, 1797, 1803, 1799, 1798, 1793, 1795, 1806,
        1810, 1809, 1804, 1809, 1810, 1806, 1795, 1793, 1811, 1794,
        1811, 1793, 1798, 1799, 1803, 1808, 1805, 2052, 2050, 2049,
        2048, 2049, 2050, 2049, 2048, 2049, 2048, 2049, 2050, 2052,
        1805, 1808, 1807, 1806, 1813, 1812, 1796, 1812, 1813, 1798,
        1793, 1811, 1794, 1817, 1802, 1817, 1794, 1811, 1793, 1795,
        1804, 1792, 1800, 2313, 2304, 2307, 2308, 2307, 2304, 2309,
        2310, 2309, 2314, 2317, 2316, 2318, 2316, 2320, 2321, 2322,
        2321, 2320, 2316, 2318, 2316, 2317, 2314, 2315, 2314, 2309,
        2314, 2317, 2319, 2330, 2331, 2333, 2332, 2336, 2324, 2325,
        2324, 2336, 2320, 2336, 2324, 2327, 2328, 2327, 2329, 2327,
        2324, 2326, 2331, 2333, 2334, 2335, 2334
    };

    // Rocket Launcher Non-Doorskip Non-LTR
    vars.rocketSplits = new List<int>()
    {
        1,    2,    3,    5,    8,    9,    4,    9,    8,    5,
        3,    2,    3,    5,    8,    9,    8,    5,    3,    10,
        268,  256,  258,  263,  261,  263,  258,  263,  261,  263,
        258,  256,  269,  270,  1027, 1024, 1025, 1026, 1025, 1024,
        1027, 1029, 269,  256,  268,  777,  776,  769,  783,  778,
        786,  785,  789,  790,  768,  771,  772,  771,  768,  770,
        777,  776,  769,  785,  789,  790,  780,  782,  780,  769,
        776,  781,  782,  781,  776,  777,  770,  768,  771,  772,
        771,  768,  770,  777,  268,  256,  258,  263,  260,  263,
        258,  264,  265,  266,  512,  513,  515,  517,  515,  513,
        512,  266,  265,  264,  258,  263,  262,  263,  258,  256,
        268,  10,   3,    5,    8,    16,   11,   12,   11,   13,
        14,   15,   14,   13,   11,   16,   8,    5,    3,    10,
        268,  256,  258,  267,  258,  264,  265,  266,  512,  513,
        515,  516,  518,  519,  518,  517,  516,  515,  513,  512,
        266,  265,  264,  258,  256,  269,  270,  1024, 1025, 1280,
        1025, 1024, 1025, 1026, 1025, 1024, 1025, 1026, 1028, 791,
        268,  256,  269,  270,  1027, 1024, 1025, 1280, 1281, 1280,
        1536, 1539, 1541, 1544, 1541, 1545, 1541, 1542, 1543, 1542,
        1541, 1545, 1541, 1539, 1540, 1539, 1536, 1541, 1542, 1543,
        1542, 1541, 1538, 1541, 1536, 1539, 1541, 1542, 1546, 1814,
        1815, 1804, 1792, 1800, 1792, 1804, 1795, 1793, 1798, 1799,
        1803, 1797, 1803, 1799, 1798, 1793, 1795, 1806, 1810, 1809,
        1804, 1809, 1810, 1806, 1795, 1793, 1811, 1794, 1811, 1793,
        1798, 1799, 1803, 1808, 1805, 2052, 2050, 2049, 2048, 2049,
        2050, 2049, 2048, 2049, 2048, 2049, 2050, 2052, 1805, 1808,
        1807, 1806, 1813, 1812, 1796, 1812, 1813, 1798, 1793, 1811,
        1794, 1817, 1802, 1817, 1794, 1811, 1793, 1798, 1800, 2313,
        2304, 2307, 2308, 2307, 2304, 2309, 2310, 2309, 2314, 2317,
        2316, 2318, 2316, 2320, 2321, 2322, 2321, 2320, 2316, 2318,
        2316, 2317, 2314, 2315, 2314, 2309, 2314, 2317, 2319, 2330,
        2331, 2333, 2332, 2336, 2324, 2325, 2324, 2336, 2320, 2336,
        2324, 2327, 2328, 2327, 2329, 2327, 2324, 2326, 2331, 2333,
        2334, 2335, 2334
    };

    // Rocket Launcher Doorskip LTR
    vars.rocketSplitsDS = new List<int>()
    {
        1,    2,    3,    5,    8,    9,    4,    9,    8,    5,
        3,    2,    3,    5,    8,    9,    8,    5,    3,    10,
        268,  256,  258,  263,  261,  263,  258,  263,  261,  263,
        258,  256,  269,  270,  1027, 1024, 1025, 1026, 1025, 1024,
        1027, 1029, 269,  256,  268,  777,  776,  769,  783,  778,
        786,  785,  789,  790,  768,  771,  772,  771,  768,  770,
        777,  776,  769,  785,  789,  790,  780,  782,  780,  769,
        776,  781,  782,  781,  776,  777,  770,  768,  771,  772,
        771,  768,  770,  777,  268,  256,  258,  263,  260,  263,
        258,  264,  265,  266,  512,  513,  515,  517,  515,  513,
        512,  266,  265,  264,  258,  263,  262,  263,  258,  256,
        268,  10,   3,    5,    8,    16,   11,   12,   11,   13,
        14,   15,   14,   13,   11,   16,   8,    5,    3,    10,
        268,  256,  258,  267,  258,  264,  265,  266,  512,  513,
        515,  516,  518,  519,  518,  517,  516,  515,  513,  512,
        266,  265,  264,  258,  256,  269,  270,  1024, 1025, 1280,
        1025, 1024, 1025, 1026, 1025, 1024, 1025, 1026, 1028, 791,
        268,  256,  269,  270,  1027, 1024, 1025, 1280, 1281, 1280,
        1536, 1539, 1541, 1544, 1541, 1545, 1541, 1542, 1543, 1542,
        1541, 1545, 1541, 1539, 1540, 1539, 1536, 1541, 1542, 1543,
        1542, 1541, 1538, 1541, 1536, 1539, 1541, 1542, 1546, 1814,
        1815, 1804, 1792, 1800, 1792, 1804, 1795, 1793, 1798, 1799,
        1803, 1797, 1803, 1799, 1798, 1793, 1795, 1806, 1810, 1809,
        1804, 1809, 1810, 1806, 1795, 1793, 1811, 1794, 1811, 1793,
        1798, 1799, 1803, 1808, 1805, 2052, 2050, 2049, 2048, 2049,
        2050, 2049, 2048, 2049, 2048, 2049, 2050, 2052, 1805, 1808,
        1807, 1806, 1813, 1812, 1796, 1812, 1813, 1798, 1793, 1811,
        1794, 1817, 1802, 1817, 1794, 1811, 1793, 1795, 1804, 1792,
        1800, 2313, 2304, 2307, 2308, 2307, 2304, 2309, 2310, 2309,
        2314, 2317, 2316, 2318, 2316, 2320, 2321, 2322, 2321, 2320,
        2316, 2318, 2316, 2317, 2314, 2315, 2314, 2309, 2314, 2317,
        2319, 2330, 2331, 2333, 2332, 2336, 2324, 2325, 2324, 2336,
        2320, 2336, 2324, 2327, 2328, 2327, 2329, 2327, 2324, 2326,
        2331, 2333, 2334, 2335, 2334
    };

    // Knife Only Non-Doorskip
    vars.knifeSplits = new List<int>()
    {
        1,    2,    3,    5,    8,    9,    4,    9,    8,    5,
        3,    2,    3,    5,    8,    9,    8,    5,    3,    10,
        268,  256,  258,  263,  261,  263,  258,  263,  261,  263,
        258,  256,  269,  270,  1027, 1024, 1025, 1026, 1025, 1024,
        1027, 1029, 269,  256,  268,  777,  776,  769,  783,  778,
        786,  785,  789,  790,  768,  771,  772,  771,  768,  770,
        777,  776,  769,  785,  789,  790,  780,  782,  780,  769,
        776,  781,  782,  781,  776,  777,  770,  768,  771,  772,
        771,  768,  770,  777,  268,  256,  258,  263,  260,  263,
        258,  264,  265,  266,  512,  513,  515,  517,  515,  513,
        512,  266,  265,  264,  258,  263,  262,  263,  258,  256,
        268,  10,   3,    5,    8,    16,   11,   12,   11,   13,
        14,   15,   14,   13,   11,   16,   8,    5,    3,    10,
        268,  256,  258,  267,  258,  264,  265,  266,  512,  513,
        515,  516,  518,  519,  518,  517,  516,  515,  513,  512,
        266,  265,  264,  258,  256,  269,  270,  1024, 1025, 1280,
        1025, 1024, 1025, 1026, 1025, 1024, 1025, 1026, 1028, 791,
        268,  256,  269,  270,  1027, 1024, 1025, 1280, 1281, 1280,
        1536, 1539, 1541, 1544, 1541, 1545, 1541, 1542, 1543, 1542,
        1541, 1545, 1541, 1539, 1540, 1539, 1536, 1541, 1542, 1543,
        1542, 1541, 1538, 1541, 1536, 1539, 1541, 1542, 1546, 1814,
        1815, 1814, 1815, 1804, 1792, 1800, 1792, 1804, 1795, 1793,
        1798, 1799, 1803, 1797, 1803, 1799, 1798, 1793, 1795, 1806,
        1810, 1809, 1804, 1809, 1810, 1806, 1795, 1793, 1811, 1794,
        1811, 1793, 1798, 1799, 1803, 1808, 1805, 2052, 2050, 2049,
        2048, 2049, 2050, 2049, 2048, 2049, 2048, 2049, 2050, 2052,
        1805, 1808, 1807, 1806, 1813, 1812, 1796, 1812, 1813, 1798,
        1793, 1811, 1794, 1817, 1802, 1817, 1794, 1811, 1793, 1798,
        1800, 2313, 2304, 2307, 2308, 2307, 2304, 2309, 2310, 2309,
        2314, 2317, 2316, 2318, 2316, 2320, 2321, 2322, 2321, 2320,
        2316, 2318, 2316, 2317, 2314, 2315, 2314, 2309, 2314, 2317,
        2319, 2330, 2331, 2333, 2332, 2336, 2324, 2325, 2324, 2336,
        2320, 2336, 2324, 2327, 2328, 2327, 2329, 2327, 2324, 2326,
        2331, 2333, 2334, 2335, 2334
    };

    // Knife Only Doorskip LTR
    vars.knifeSplitsDS = new List<int>()
    {
        1,    2,    3,    5,    8,    9,    4,    9,    8,    5,
        3,    2,    3,    5,    8,    9,    8,    5,    3,    10,
        268,  256,  258,  263,  261,  263,  258,  263,  261,  263,
        258,  256,  269,  270,  1027, 1024, 1025, 1026, 1025, 1024,
        1027, 1029, 269,  256,  268,  777,  776,  769,  783,  778,
        786,  785,  789,  790,  768,  771,  772,  771,  768,  770,
        777,  776,  769,  785,  789,  790,  780,  782,  780,  769,
        776,  781,  782,  781,  776,  777,  770,  768,  771,  772,
        771,  768,  770,  777,  268,  256,  258,  263,  260,  263,
        258,  264,  265,  266,  512,  513,  515,  517,  515,  513,
        512,  266,  265,  264,  258,  263,  262,  263,  258,  256,
        268,  10,   3,    5,    8,    16,   11,   12,   11,   13,
        14,   15,   14,   13,   11,   16,   8,    5,    3,    10,
        268,  256,  258,  267,  258,  264,  265,  266,  512,  513,
        515,  516,  518,  519,  518,  517,  516,  515,  513,  512,
        266,  265,  264,  258,  256,  269,  270,  1024, 1025, 1280,
        1025, 1024, 1025, 1026, 1025, 1024, 1025, 1026, 1028, 791,
        268,  256,  269,  270,  1027, 1024, 1025, 1280, 1281, 1280,
        1536, 1539, 1541, 1544, 1541, 1545, 1541, 1542, 1543, 1542,
        1541, 1545, 1541, 1539, 1540, 1539, 1536, 1541, 1542, 1543,
        1542, 1541, 1538, 1541, 1536, 1539, 1541, 1542, 1546, 1814,
        1815, 1814, 1815, 1804, 1792, 1800, 1792, 1804, 1795, 1793,
        1798, 1799, 1803, 1797, 1803, 1799, 1798, 1793, 1795, 1806,
        1810, 1809, 1804, 1809, 1810, 1806, 1795, 1793, 1811, 1794,
        1811, 1793, 1798, 1799, 1803, 1808, 1805, 2052, 2050, 2049,
        2048, 2049, 2050, 2049, 2048, 2049, 2048, 2049, 2050, 2052,
        1805, 1808, 1807, 1806, 1813, 1812, 1796, 1812, 1813, 1798,
        1793, 1811, 1794, 1817, 1802, 1817, 1794, 1811, 1793, 1795,
        1804, 1792, 1800, 2313, 2304, 2307, 2308, 2307, 2304, 2309,
        2310, 2309, 2314, 2317, 2316, 2318, 2316, 2320, 2321, 2322,
        2321, 2320, 2316, 2318, 2316, 2317, 2314, 2315, 2314, 2309,
        2314, 2317, 2319, 2330, 2331, 2333, 2332, 2336, 2324, 2325,
        2324, 2336, 2320, 2336, 2324, 2327, 2328, 2327, 2329, 2327,
        2324, 2326, 2331, 2333, 2334, 2335, 2334
    };

    // S-Rank Glitched and Glitchless Non-Doorskip Non-LTR
    vars.srankSplits = new List<int>()
    {
        1,    2,    3,    5,    8,    9,    4,    9,    8,    5,
        3,    2,    3,    5,    8,    9,    8,    5,    3,    10,
        268,  256,  258,  263,  261,  263,  258,  263,  261,  263,
        258,  256,  269,  270,  1027, 1024, 1025, 1026, 1025, 1024,
        1027, 1029, 269,  256,  268,  777,  776,  769,  783,  779,
        783,  778,  786,  785,  789,  790,  768,  771,  772,  771,
        768,  770,  777,  776,  769,  785,  784,  785,  789,  790,
        780,  782,  780,  769,  776,  781,  782,  781,  776,  777,
        770,  768,  771,  772,  771,  768,  770,  777,  268,  256,
        258,  263,  260,  263,  258,  264,  265,  266,  512,  513,
        515,  517,  515,  513,  512,  266,  265,  264,  258,  263,
        262,  263,  258,  256,  268,  10,   3,    5,    8,    16,
        11,   12,   11,   13,   14,   15,   14,   13,   11,   16,
        8,    5,    3,    2,    1,    0,    1,    2,    3,    10,
        268,  256,  258,  267,  258,  264,  265,  266,  512,  513,
        515,  516,  518,  519,  518,  517,  516,  515,  513,  512,
        266,  265,  264,  258,  256,  269,  270,  1024, 1025, 1280,
        1025, 1024, 1025, 1026, 1025, 1024, 1025, 1026, 1028, 791,
        268,  256,  269,  270,  1027, 1024, 1025, 1280, 1281, 1280,
        1536, 1539, 1541, 1544, 1541, 1545, 1541, 1542, 1543, 1542,
        1541, 1545, 1541, 1539, 1540, 1539, 1536, 1541, 1542, 1543,
        1542, 1541, 1538, 1541, 1536, 1539, 1541, 1542, 1546, 1814,
        1815, 1804, 1792, 1800, 1792, 1804, 1795, 1793, 1798, 1799,
        1803, 1797, 1803, 1799, 1798, 1793, 1795, 1806, 1810, 1809,
        1804, 1809, 1810, 1806, 1795, 1793, 1811, 1794, 1811, 1793,
        1798, 1799, 1803, 1808, 1805, 2052, 2050, 2049, 2048, 2049,
        2050, 2049, 2048, 2049, 2048, 2049, 2050, 2052, 1805, 1808,
        1807, 1806, 1813, 1812, 1796, 1812, 1813, 1798, 1793, 1811,
        1794, 1817, 1802, 1817, 1794, 1811, 1793, 1798, 1800, 2313,
        2304, 2307, 2308, 2307, 2304, 2309, 2310, 2309, 2314, 2317,
        2316, 2318, 2316, 2320, 2321, 2322, 2321, 2320, 2316, 2318,
        2316, 2317, 2314, 2315, 2314, 2309, 2314, 2317, 2319, 2330,
        2331, 2333, 2332, 2336, 2324, 2325, 2324, 2336, 2320, 2336,
        2324, 2327, 2328, 2327, 2329, 2327, 2324, 2326, 2331, 2333,
        2334, 2335, 2334
    };

    // S-Rank Glitchless Doorskip
    vars.srankSplitsDS = new List<int>()
    {
        1,    2,    3,    5,    8,    9,    4,    9,    8,    5,
        3,    2,    3,    5,    8,    9,    8,    5,    3,    10,
        268,  256,  258,  263,  261,  263,  258,  263,  261,  263,
        258,  256,  269,  270,  1027, 1024, 1025, 1026, 1025, 1024,
        1027, 1029, 269,  256,  268,  777,  776,  769,  783,  779,
        783,  778,  786,  785,  789,  790,  768,  771,  772,  771,
        768,  770,  777,  776,  769,  785,  784,  785,  789,  790,
        780,  782,  780,  769,  776,  781,  782,  781,  776,  777,
        770,  768,  771,  772,  771,  768,  770,  777,  268,  256,
        258,  263,  260,  263,  258,  264,  265,  266,  512,  513,
        515,  517,  515,  513,  512,  266,  265,  264,  258,  263,
        262,  263,  258,  256,  268,  10,   3,    5,    8,    16,
        11,   12,   11,   13,   14,   15,   14,   13,   11,   16,
        8,    5,    3,    2,    1,    0,    1,    2,    3,    10,
        268,  256,  258,  267,  258,  264,  265,  266,  512,  513,
        515,  516,  518,  519,  518,  517,  516,  515,  513,  512,
        266,  265,  264,  258,  256,  269,  270,  1024, 1025, 1280,
        1025, 1024, 1025, 1026, 1025, 1024, 1025, 1026, 1028, 791,
        268,  256,  269,  270,  1027, 1024, 1025, 1280, 1281, 1280,
        1536, 1539, 1541, 1544, 1541, 1545, 1541, 1542, 1543, 1542,
        1541, 1545, 1541, 1539, 1540, 1539, 1536, 1541, 1542, 1543,
        1542, 1541, 1538, 1541, 1536, 1539, 1541, 1542, 1546, 1814,
        1815, 1804, 1792, 1800, 1792, 1804, 1795, 1793, 1798, 1799,
        1803, 1797, 1803, 1799, 1798, 1793, 1795, 1806, 1810, 1809,
        1804, 1809, 1810, 1806, 1795, 1793, 1811, 1794, 1811, 1793,
        1798, 1799, 1803, 1808, 1805, 2052, 2050, 2049, 2048, 2049,
        2050, 2049, 2048, 2049, 2048, 2049, 2050, 2052, 1805, 1808,
        1807, 1806, 1813, 1812, 1796, 1812, 1813, 1798, 1793, 1811,
        1794, 1817, 1802, 1817, 1794, 1811, 1793, 1795, 1804, 1792,
        1800, 2313, 2304, 2307, 2308, 2307, 2304, 2309, 2310, 2309,
        2314, 2317, 2316, 2318, 2316, 2320, 2321, 2322, 2321, 2320,
        2316, 2318, 2316, 2317, 2314, 2315, 2314, 2309, 2314, 2317,
        2319, 2330, 2331, 2333, 2332, 2336, 2324, 2325, 2324, 2336,
        2320, 2336, 2324, 2327, 2328, 2327, 2329, 2327, 2324, 2326,
        2331, 2333, 2334, 2335, 2334
    };

    // S-Rank Glitched Doorskip
    vars.srankSplitsDSGL = new List<int>()
    {
        1,    2,    3,    5,    8,    9,    4,    9,    8,    5,
        3,    2,    3,    5,    8,    9,    8,    5,    3,    10,
        268,  256,  258,  263,  261,  263,  258,  263,  261,  263,
        258,  256,  269,  270,  1027, 1024, 1025, 1026, 1025, 1024,
        1027, 1029, 269,  256,  268,  777,  776,  769,  783,  779,
        783,  778,  786,  785,  789,  790,  768,  771,  772,  771,
        768,  770,  777,  776,  769,  783,  769,  785,  784,  785,
        789,  790,  780,  782,  780,  769,  776,  781,  782,  781,
        776,  777,  770,  768,  771,  772,  771,  768,  770,  777,
        268,  256,  258,  263,  260,  263,  258,  264,  265,  266,
        512,  513,  515,  517,  515,  513,  512,  266,  265,  264,
        258,  263,  262,  263,  258,  256,  268,  10,   3,    5,
        8,    16,   11,   12,   11,   13,   14,   15,   14,   13,
        11,   16,   8,    5,    3,    2,    1,    0,    1,    2,
        3,    10,   268,  256,  258,  267,  258,  264,  265,  266,
        512,  513,  515,  516,  518,  519,  518,  517,  516,  515,
        513,  512,  266,  265,  264,  258,  256,  269,  270,  1024,
        1025, 1280, 1025, 1024, 1025, 1026, 1025, 1024, 1025, 1026,
        1028, 791,  268,  256,  269,  270,  1027, 1024, 1025, 1280,
        1281, 1280, 1536, 1539, 1541, 1544, 1541, 1545, 1541, 1542,
        1543, 1542, 1541, 1545, 1541, 1539, 1540, 1539, 1536, 1541,
        1542, 1543, 1542, 1541, 1538, 1541, 1536, 1539, 1541, 1542,
        1546, 1814, 1815, 1804, 1792, 1800, 1792, 1804, 1795, 1793,
        1798, 1799, 1803, 1797, 1803, 1799, 1798, 1793, 1795, 1806,
        1810, 1809, 1804, 1809, 1810, 1806, 1795, 1793, 1811, 1794,
        1811, 1793, 1798, 1799, 1803, 1808, 1805, 2052, 2050, 2049,
        2048, 2049, 2050, 2049, 2048, 2049, 2048, 2049, 2050, 2052,
        1805, 1808, 1807, 1806, 1813, 1812, 1796, 1812, 1813, 1798,
        1793, 1811, 1794, 1817, 1802, 1817, 1794, 1811, 1793, 1795,
        1804, 1792, 1800, 2313, 2304, 2307, 2308, 2307, 2304, 2309,
        2310, 2309, 2314, 2317, 2316, 2318, 2316, 2320, 2321, 2322,
        2321, 2320, 2316, 2318, 2316, 2317, 2314, 2315, 2314, 2309,
        2314, 2317, 2319, 2330, 2331, 2333, 2332, 2336, 2324, 2325,
        2324, 2336, 2320, 2336, 2324, 2327, 2328, 2327, 2329, 2327,
        2324, 2326, 2331, 2333, 2334, 2335, 2334
    };

    // Check flags from a block read
    vars.CheckFlag = (Func<byte[], int, bool>)((buffer, id) => {
        int idx = (id / 32);
        int bit = (id % 32);

        uint word = BitConverter.ToUInt32(buffer, idx * 4);

        int value = vars.isBigEndian ? (int)vars.SwapBytesInt(word) : (int)word;

        return ((value >> (31 - bit)) & 1) != 0;
    });

    // Locates an export by name in the PE export table
    vars.ReadExport = (Func<IntPtr, string, IntPtr>)((module, name) => {
        try
        {
            int pe = memory.ReadValue<int>(IntPtr.Add(module, 0x3C));
            int exports = memory.ReadValue<int>(IntPtr.Add(module, pe + 0x88));
            int count = memory.ReadValue<int>(IntPtr.Add(module, exports + 0x18));
            int functions = memory.ReadValue<int>(IntPtr.Add(module, exports + 0x1C));
            int names = memory.ReadValue<int>(IntPtr.Add(module, exports + 0x20));
            int ordinals = memory.ReadValue<int>(IntPtr.Add(module, exports + 0x24));

            for (int i = 0; i < count; i++)
            {
                int entry = memory.ReadValue<int>(IntPtr.Add(module, names + i * 4));
                if (memory.ReadString(IntPtr.Add(module, entry), 32) != name)
                    continue;

                ushort ordinal = memory.ReadValue<ushort>(IntPtr.Add(module, ordinals + i * 2));
                return IntPtr.Add(module, memory.ReadValue<int>(IntPtr.Add(module, functions + ordinal * 4)));
            }
        } catch (Exception e) {
            print("ReadExport: " + e.Message);
        }

        return IntPtr.Zero;
    });

    // Logs diagnostics entry to csv.
    vars.LogDiag = (Action<dynamic>)((entry) => {
        try {
            bool missing = true;
            string header = "time,event,product,room,igt,mode,game_time,real_time";

            if (File.Exists(vars.logDiagPath))
            {
                string[] existing = File.ReadAllLines(vars.logDiagPath);
                missing = existing.Length == 0 || existing[0] != header;
            }

            if (missing)
                File.AppendAllText(vars.logDiagPath, header + System.Environment.NewLine);

            var fields = (IDictionary<string, object>)entry;
            string[] columns = header.Split(',');
            string[] values = new string[columns.Length];

            for (int i = 0; i < columns.Length; ++i)
            {
                object field = null;
                string value = null;

                if (fields.TryGetValue(columns[i], out field) && field != null)
                    value = field.ToString();

                if (String.IsNullOrEmpty(value))
                {
                    if (columns[i] == "time")
                        value = DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss.fff");
                    else if (columns[i] == "product" && vars.productCode != null)
                        value = vars.productCode.ToString();
                    else if (columns[i] == "mode")
                        value = settings["FRT"] ? "igt_lrt" : settings["LRT"] ? "rta_lrt" : "igt";
                    else if (columns[i] == "game_time" && timer.CurrentTime.GameTime.HasValue)
                        value = timer.CurrentTime.GameTime.Value.Ticks.ToString();
                    else if (columns[i] == "real_time" && timer.CurrentTime.RealTime.HasValue)
                        value = timer.CurrentTime.RealTime.Value.Ticks.ToString();
                    else
                        value = String.Empty;
                }

                values[i] = value;
            }

            File.AppendAllText(vars.logDiagPath, String.Join(",", values) + System.Environment.NewLine);
        } catch (Exception e) {
            print("LogDiag: " + e.Message);
        }
    });

    // Log splits
    vars.LogSplit = (Action<string>)((text) => {
        try {
            vars.lastSplit = text;

            string log = timer.CurrentTime[timer.CurrentTimingMethod] + ": " + text;

            if (settings["logSplits"])
                File.AppendAllText(vars.logSplitsPath, log + System.Environment.NewLine);
        } catch (Exception e) {
            print("LogSplit: " + e.Message);
        }
    });

    // Update split status
    vars.UpdateSplit = (Func<string, bool>)((split) => {
        if (!vars.splits[split] && settings[split])
        {
            vars.splits[split] = true;
            vars.LogSplit(split);
            return true;
        }

        return false;
    });

    // Update item split status
    vars.UpdateItemSplit = (Func<byte, bool>)((id) => {
        if (!vars.itemSplits[id] && settings[vars.itemIndex[id]])
        {
            vars.itemSplits[id] = true;
            vars.LogSplit(vars.itemIndex[id] + " (" + id.ToString() + ") (" + settings[vars.itemIndex[id]].ToString() + ")");
            return true;
        }

        return false;
    });

    // Update door split status
    vars.UpdateDoorSplit = (Func<int, int, bool>)((id, prevId) => {
        if (
             settings["basicSplits"] ||
            (settings["anySplits"]       && vars.doorsIndex < vars.anySplits.Count       && vars.anySplits[vars.doorsIndex] == id)      ||
            (settings["anySplitsDS"]     && vars.doorsIndex < vars.anySplitsDS.Count     && vars.anySplitsDS[vars.doorsIndex] == id)    ||
            (settings["rocketSplits"]    && vars.doorsIndex < vars.rocketSplits.Count    && vars.rocketSplits[vars.doorsIndex] == id)   ||
            (settings["rocketSplitsDS"]  && vars.doorsIndex < vars.rocketSplitsDS.Count  && vars.rocketSplitsDS[vars.doorsIndex] == id) ||
            (settings["knifeSplits"]     && vars.doorsIndex < vars.knifeSplits.Count     && vars.knifeSplits[vars.doorsIndex] == id)    ||
            (settings["knifeSplitsDS"]   && vars.doorsIndex < vars.knifeSplitsDS.Count   && vars.knifeSplitsDS[vars.doorsIndex] == id)  ||
            (settings["srankSplits"]     && vars.doorsIndex < vars.srankSplits.Count     && vars.srankSplits[vars.doorsIndex] == id)    ||
            (settings["srankSplitsDS"]   && vars.doorsIndex < vars.srankSplitsDS.Count   && vars.srankSplitsDS[vars.doorsIndex] == id)  ||
            (settings["srankSplitsDSGL"] && vars.doorsIndex < vars.srankSplitsDSGL.Count && vars.srankSplitsDSGL[vars.doorsIndex] == id)
        )
        {
            vars.LogSplit("Door " + prevId + " to " + id);
            vars.doorsIndex++;
            return true;
        }

        return false;
    });

    // Update killed split status
    vars.UpdateKilledSplit = (Func<short, bool>)((id) => {
        if (!vars.killedSplits[id] && settings[vars.killedIndex[id]])
        {
            vars.killedSplits[id] = true;
            vars.LogSplit(vars.killedIndex[id] + " (" + id.ToString() + ")");
            return true;
        }

        return false;
    });

    // Update events split status
    vars.UpdateEventsSplit = (Func<short, bool>)((id) => {
        if (!vars.eventsSplits[id] && settings[vars.eventsIndex[id]])
        {
            vars.eventsSplits[id] = true;
            vars.LogSplit(vars.eventsIndex[id] + " (" + id.ToString() + ")");
            return true;
        }

        return false;
    });

    // Sets memory pointers for the detected game release
    vars.UpdatePointers = (Action) (() => {
        string product = (string)vars.productCode ?? String.Empty;
        if (vars.productPointers.ContainsKey(product))
        {
            timePtr = IntPtr.Add(basePointer, vars.productPointers[product]["timePtr"]);
            roomPtr = IntPtr.Add(basePointer, vars.productPointers[product]["roomPtr"]);
            screenPtr = IntPtr.Add(basePointer, vars.productPointers[product]["screenPtr"]);
            healthPtr = IntPtr.Add(basePointer, vars.productPointers[product]["healthPtr"]);
            statusPtr = IntPtr.Add(basePointer, vars.productPointers[product]["statusPtr"]);
            characterPtr = IntPtr.Add(basePointer, vars.productPointers[product]["characterPtr"]);
            inventoryPtr = IntPtr.Add(basePointer, vars.productPointers[product]["inventoryPtr"]);
            doorFlagPtr = IntPtr.Add(basePointer, vars.productPointers[product]["doorFlagPtr"]);
            enemyPtr = IntPtr.Add(basePointer, vars.productPointers[product]["enemyPtr"]);
            killedPtr = IntPtr.Add(basePointer, vars.productPointers[product]["killedPtr"]);
            eventsPtr = IntPtr.Add(basePointer, vars.productPointers[product]["eventsPtr"]);
        }
        else
        {
            timePtr = IntPtr.Zero;
            roomPtr = IntPtr.Zero;
            screenPtr = IntPtr.Zero;
            healthPtr = IntPtr.Zero;
            statusPtr = IntPtr.Zero;
            characterPtr = IntPtr.Zero;
            inventoryPtr = IntPtr.Zero;
            doorFlagPtr = IntPtr.Zero;
            enemyPtr = IntPtr.Zero;
            killedPtr = IntPtr.Zero;
            eventsPtr = IntPtr.Zero;
        }
    });

    // Set emulator base pointer and product pointer
    vars.UpdateProcess = (Action) (() => {
        switch ((string)game.ProcessName.ToLower())
        {
            case "dolphin":
                try
                {
                    // https://github.com/Jujstme/Autosplitters/blob/e6adbd04390cabd0a594f0b0ad47a64884a64b03/Template_GameCube.asl#L37
                    basePointer = game.MemoryPages(true).First(p => p.Type == MemPageType.MEM_MAPPED && p.State == MemPageState.MEM_COMMIT && (int)p.RegionSize == 0x2000000).BaseAddress;
                }
                catch
                {
                    basePointer = IntPtr.Zero;
                }

                productPointer = basePointer;

                vars.isBigEndian = true;
                vars.console = "GCN";

                // Prevent debugger spam
                if (basePointer != IntPtr.Zero)
                {
                    print("dolphin basePointer: " + basePointer.ToString("X8"));
                    print("dolphin productPointer: " + productPointer.ToString("X8"));
                }
                break;

            case "pcsx2": // PCSX2 1.6
                basePointer = new IntPtr(0x20000000);
                productPointer = basePointer;

                vars.isBigEndian = false;
                vars.console = "PS2";

                print("pcsx2 basePointer: " + basePointer.ToString("X8"));
                print("pcsx2 productPointer: " + productPointer.ToString("X8"));
                break;

            case "pcsx2-qtx64": // PCSX2 1.7+
            case "pcsx2-qt": // PCSX2 2.4.0+
                try
                {
                    IntPtr eemem = vars.ReadExport(game.ModulesWow64Safe()[0].BaseAddress, "EEmem");

                    basePointer = eemem != IntPtr.Zero ? (IntPtr)memory.ReadValue<long>(eemem) : IntPtr.Zero;
                    productPointer = basePointer;
                }
                catch
                {
                    basePointer = IntPtr.Zero;
                    productPointer = IntPtr.Zero;
                }

                vars.isBigEndian = false;
                vars.console = "PS2";

                print("pcsx2-qtx64 basePointer: " + basePointer.ToString("X16"));
                print("pcsx2-qtx64 productPointer: " + productPointer.ToString("X16"));
                break;

            case "rpcs3":
                basePointer = new IntPtr(0x300000000);
                productPointer = IntPtr.Add(basePointer, 0x10010251);

                vars.isBigEndian = true;
                vars.console = "PS3";

                print("rpcs3 basePointer: " + basePointer.ToString("X16"));
                print("rpcs3 productPointer: " + productPointer.ToString("X16"));
                break;

            case "codeveronicaport":
            case "codeveronicaport_jp":
            case "codeveronicaport_us":
                IntPtr marker = IntPtr.Zero;
                IntPtr basept = IntPtr.Zero;

                try
                {
                    marker = vars.ReadExport(game.ModulesWow64Safe()[0].BaseAddress, "g_cv_livesplit");
                    basept = marker != IntPtr.Zero ? (IntPtr)memory.ReadValue<long>(IntPtr.Add(marker, 0x10)) : IntPtr.Zero;
                }
                catch
                {
                    marker = IntPtr.Zero;
                    basept = IntPtr.Zero;
                }

                // Base is zero until the game has reserved its memory, retry on next update
                if (memory.ReadString(marker, 13) == "PS3RECOMP-CVX" && basept != IntPtr.Zero)
                {
                    basePointer = basept;
                    productPointer = IntPtr.Add(marker, 0x18);
                }
                else
                {
                    basePointer = IntPtr.Zero;
                    productPointer = IntPtr.Zero;
                }

                vars.isBigEndian = true;
                vars.console = "PS3";

                // Prevent debugger spam
                if (basePointer != IntPtr.Zero)
                {
                    print("ps3recomp basePointer: " + basePointer.ToString("X16"));
                    print("ps3recomp productPointer: " + productPointer.ToString("X16"));
                }
                break;

            default:
                basePointer = IntPtr.Zero;
                productPointer = IntPtr.Zero;

                vars.isBigEndian = false;
                vars.console = String.Empty;

                print("default basePointer: " + basePointer.ToString("X8"));
                print("default productPointer: " + productPointer.ToString("X8"));
                break;
        }
    });

    // Detects if the game release has changed
    vars.UpdateProduct = (Action) (() => {
        string productCode = String.Empty;

        // Update the emulator base pointers if the product pointer is 0
        if (productPointer == IntPtr.Zero)
        {
            vars.UpdateProcess();
        }
        else
        {
            // Read the product code
            productCode = vars.ReadProduct(productPointer);

            // Update product code and memory pointers if the game release has changed
            if (vars.productCode != productCode)
            {
                // Update the base emulator pointers
                vars.UpdateProcess();

                // Re-read product code since productPointer will be different if the emulator changed
                vars.productCode = vars.ReadProduct(productPointer);

                if (!String.IsNullOrEmpty(vars.productCode))
                    print("productCode: " + vars.productCode);

                // Update game memory pointers
                vars.UpdatePointers();
            }
        }
    });

    // Read game release product code from memory
    vars.ReadProduct = (Func<IntPtr, string>)((pointer) => {
        switch ((string)game.ProcessName.ToLower())
        {
            case "dolphin":
                return memory.ReadString(pointer, 6);
            case "pcsx2":
            case "pcsx2-qt":
            case "pcsx2-qtx64":
                // Check all possible product code offsets
                foreach (int offset in vars.productOffsets["PS2"])
                {
                    string product = memory.ReadString(IntPtr.Add(pointer, offset), 11);
                    if (!String.IsNullOrEmpty(product) && vars.productPointers.ContainsKey(product))
                        return product;
                }
                break;
            case "rpcs3":
            case "codeveronicaport":
            case "codeveronicaport_jp":
            case "codeveronicaport_us":
                return memory.ReadString(pointer, 9);
        }

        return String.Empty;
    });

    // Default game state values
    vars.DefaultState = (Func<ExpandoObject>)(() => {
        dynamic state = new ExpandoObject();
        state.slot = 0; // Inventory slot number of the equipped item
        state.ammo = 0; // Ammo count for the equipped weapon
        state.room = 0;
        state.screen = 0;
        state.health = 0;
        state.status = "Normal";
        state.character = 0;
        state.inventory = new byte[11]; // Current characters inventory
        state.door = 0;
        state.loading = false;
        state.enemy = 0;
        state.killed = new bool[vars.killedSplits.Count]; // Killed enemy flags
        state.events = new bool[vars.eventsSplits.Count]; // Events flags
        state.igt = 0;
        state.delta = 0;
        state.time = 0;
        state.real = 0;
        return (ExpandoObject)state;
    });

    // Read current game state from memory
    vars.ReadState = (Func<ExpandoObject>)(() => {
        uint time = 0; // In Game Timer
        ushort room = 0; // Room the character is in
        byte screen = 0; // Current game screen
        uint health = 0; // Character health
        byte status = 0; // Character status info
        byte character = 0; // Character ID (0 Claire, 1 Chris, 2 Steve, 3 Wesker)
        byte door = 0; // Current status of door for load remover time
        ushort enemy = 0; // Enemy type
        byte[] inventory = null; // Character inventory table, 12 entries x 4 bytes
        byte[] killed = null; // Killed enemy flags, 512 bits
        byte[] events = null; // Events flags, 512 bits
        long readStamp = 0; // When the timer was read

        if (timePtr == IntPtr.Zero)
            return vars.DefaultState();

        try
        {
            memory.ReadValue<uint>(timePtr, out time);
            readStamp = System.Diagnostics.Stopwatch.GetTimestamp();
            memory.ReadValue<ushort>(roomPtr, out room);
            memory.ReadValue<byte>(screenPtr, out screen);
            memory.ReadValue<uint>(healthPtr, out health);
            memory.ReadValue<byte>(statusPtr, out status);
            memory.ReadValue<byte>(characterPtr, out character);
            memory.ReadValue<byte>(doorFlagPtr, out door);
            memory.ReadValue<ushort>(IntPtr.Add(enemyPtr, 0x4), out enemy);
            memory.ReadBytes(IntPtr.Add(inventoryPtr, (character * 0x40)), 48, out inventory);
            memory.ReadBytes(killedPtr, 64, out killed);
            memory.ReadBytes(eventsPtr, 64, out events);
        }
        catch
        {
            return vars.DefaultState();
        }

        if (inventory == null) inventory = new byte[48];
        if (killed == null) killed = new byte[64];
        if (events == null) events = new byte[64];

        dynamic state = new ExpandoObject();
        state.slot = 0; // Inventory slot number of the equipped item
        state.ammo = 0; // Ammo count for the equipped weapon
        state.room = vars.SwapBytes(room); // Room bytes always need to be swapped
        state.screen = screen;
        state.health = vars.isBigEndian ? (int)vars.SwapBytesInt(health) : (int)health;
        state.status = "Normal";
        state.character = character;
        state.inventory = new byte[11]; // Current characters inventory
        state.door = door;
        state.loading = vars.BitCheck(door, 0);
        state.enemy = vars.isBigEndian ? (short)vars.SwapBytes(enemy) : (short)enemy;
        state.killed = new bool[vars.killedSplits.Count]; // Killed enemy flags
        state.events = new bool[vars.eventsSplits.Count]; // Events flags
        state.igt = vars.isBigEndian ? (int)vars.SwapBytesInt(time) : (int)time;

        lock (sync)
        {
            // The state is read from two threads (the poller and LiveSplit's update).
            // A read taken before the last one used, but processed after it, looked
            // like the timer going back and threw the removed load time away. Such a
            // read keeps the newer time instead.
            if (last.readStamp != 0L && readStamp < last.readStamp)
            {
                state.delta = last.delta;
                state.time = last.time;
            }
            else
            {
                if (state.igt == 0)
                    last.delta = 0;

                if (last.time >= 0 && state.loading)
                {
                    int add = state.igt - last.time - last.delta;
                    if (add > 0)
                        last.delta += add;
                }

                int newTime = state.igt - last.delta;
                bool held = false;
                if (newTime < last.time)
                {
                    // A step back of one or two ticks is held; a new game or a
                    // loaded save still resets the removed load time.
                    if (last.igt >= 0 && state.igt <= last.igt && last.igt - state.igt <= 2)
                    {
                        newTime = last.time;
                        held = true;
                    }
                    else
                    {
                        last.delta = 0;
                        newTime = state.igt;
                    }
                }

                state.delta = last.delta;
                state.time = newTime;
                last.time = state.time;
                // A held step keeps the newer timer as the reference.
                if (!held)
                    last.igt = state.igt;
                last.readStamp = readStamp;
            }
        }

        lock (sync)
        {
            long stamp = System.Diagnostics.Stopwatch.GetTimestamp();
            double elapsed = (double)(stamp - last.stamp) * 1000.0 / (double)System.Diagnostics.Stopwatch.Frequency;
            last.stamp = stamp;

            if (elapsed < 0)
                elapsed = 0;

            if (state.igt == 0)
                last.real = 0;

            if (last.time >= 0 && !state.loading)
                last.real += elapsed;

            if (state.igt < last.time)
                last.real = 0;

            state.real = last.real;
        }

        // Check status for gassed or poison flags
        if ((status & 0x20) != 0)
            state.status = "Gassed";
        else if ((status & 0x08) != 0)
            state.status = "Poison";

        int index = -1; // Inventory array index

        // Decode inventory of the current character
        for (int i = 0; i < 12; ++i)
        {
            uint item = BitConverter.ToUInt32(inventory, i * 4); // Inventory entry

            // Convert to little endian if the console uses big endian
            item = vars.isBigEndian ? vars.SwapBytesInt(item) : item;

            // First entry is the slot number of the equipped item
            if (i == 0)
            {
                state.slot = item;
                continue;
            }

            // Remaing entries are inventory items
            byte[] bytes = BitConverter.GetBytes(item);

            // Set inventory index to the item ID
            state.inventory[++index] = bytes[2];

            // Read quantity if this item is equipped
            if (state.slot == (index + 1))
                state.ammo = BitConverter.ToInt16(bytes, 0);
        }

        foreach(int i in vars.killedMap.Keys)
            state.killed[i] = vars.CheckFlag(killed, vars.killedMap[i]);

        foreach(int i in vars.eventsMap.Keys)
            state.events[i] = vars.CheckFlag(events, vars.eventsMap[i]);

        return (ExpandoObject)state;
    });

    // Updates current object from state
    vars.UpdateCurrent = (Action) (() => {
        dynamic state = vars.ReadState();
        current.slot = state.slot;
        current.ammo = state.ammo;
        current.room = state.room;
        current.screen = state.screen;
        current.health = state.health;
        current.status = state.status;
        current.character = state.character;
        current.inventory = state.inventory;
        current.door = state.door;
        current.enemy = state.enemy;
        current.killed = state.killed;
        current.events = state.events;
        current.loading = state.loading;
        current.igt = state.igt;
        current.delta = state.delta;
        current.time = state.time;
        current.real = state.real;
    });

    // Start when IGT is 0, in the Prison Cell room and the 1st item slot contains the Lighter
    vars.CheckStart = (Func<dynamic, dynamic, bool>)((cur, prev) =>
        prev.time == 0 && cur.time > 0 && cur.room == 0 && cur.inventory[0] == 0x37
    );

    // Split conditions for one state change
    vars.CheckSplit = (Func<dynamic, dynamic, bool>)((cur, prev) => {
        bool split = false;

        // End Game Rank Screen
        if (cur.screen == 0x04)
            return vars.UpdateSplit("endGame");

        // Split when an inventory entry changes
        for (int i = 0; i < cur.inventory.Length; i++)
        {
            byte item = cur.inventory[i];

            // Continue if the entry has not changed
            if (item == prev.inventory[i]) continue;

            switch (item)
            {
                // Items picked up more than once are tracked by the room they are found in
                case 0x08: // Combat Knife
                    if (cur.room == 0x0000) // Prison B1 Cells
                        // Prevents splitting when changing to Chris if the knife is skipped in the prison cells
                        return vars.UpdateSplit("combatKnife");
                    break;

                case 0x22: // Sub Machine Gun
                    if (cur.room == 0x030A) // Military Training Facility Warehouse
                        return vars.UpdateSplit("subMachineGun");

                    if (cur.room == 0x0716) // Military Training Facility B3 Cave
                        return vars.UpdateSplit("subMachineGunChris");
                    break;

                case 0x47: // Air Force Proof
                    if (cur.room == 0x0207) // Private Residence 4F Private Study
                        return vars.UpdateSplit("airForceProof");

                    if (cur.room == 0x0801) // Airport Bridge
                        return vars.UpdateSplit("airForceProofChris");
                    break;

                case 0x4E: // Music Box Plate
                    if (cur.room == 0x0205) // Private Residence 2F Alexias Bedroom
                        return vars.UpdateSplit("musicBoxPlate");

                    if (cur.room == 0x0918) // Antartic Transport Terminal B4 Alexias Bedroom
                        return vars.UpdateSplit("musicBoxPlateChris");
                    break;

                case 0x58: // Octo Valve Handle
                    if (cur.room == 0x0602) // Antartic Transport Terminal B1 Tool Storeroom
                        return vars.UpdateSplit("octaValveHandle");

                    if (cur.room == 0x0906) // Antartic Transport Terminal B1 Mining Room
                        return vars.UpdateSplit("octaValveHandleChris");
                    break;

                case 0x38: // Eagle Plate
                    if (cur.room == 0x0304) // Military Training Facility 1F Diorama Room
                        return vars.UpdateSplit("eaglePlateDiorama");

                    if (cur.room == 0x0106) // Palace 1F Umbrella Meeting Room
                        return vars.UpdateSplit("eaglePlateUmbrella");

                    if (cur.room == 0x070A) // Military Training Facility B2 Water Pool
                        return vars.UpdateSplit("eaglePlateWaterPool");
                    break;

                default: // Split the first time an item is added to the inventory
                    if (vars.itemSplits.ContainsKey(item))
                        split = split || vars.UpdateItemSplit(item);
                    break;
            }
        }

        // Change to the next room
        if (cur.room != prev.room)
        {
            if (vars.doorsEnabled)
                split = split || vars.UpdateDoorSplit(cur.room, prev.room);
            else
            {
                if (cur.room == 0x0501) // Transport Plane Cargo Hold
                    split = split || vars.UpdateSplit("tyrantPlane");

                if (cur.room == 0x0600) // Antartic Transport Terminal B1 Silo
                    split = split || vars.UpdateSplit("antarcticaBase");

                if (cur.room == 0x060A) // Antartic Transport Terminal 1F Helipad
                    split = split || vars.UpdateSplit("nosferatuFight");

                if (cur.room == 0x0716) // Military Training Facility B3 Cave
                    split = split || vars.UpdateSplit("startChris");
            }
        }

        if (cur.enemy != prev.enemy && cur.enemy == 13)
            split = split || vars.UpdateSplit("alexia2Spawned");

        foreach(int i in vars.killedMap.Keys)
            if (cur.killed[i] != prev.killed[i] && cur.killed[i])
                split = split || vars.UpdateKilledSplit(vars.killedMap[i]);

        foreach(int i in vars.eventsMap.Keys)
            if (cur.events[i] != prev.events[i] && cur.events[i])
                split = split || vars.UpdateEventsSplit(vars.eventsMap[i]);

        return split;
    });

    // Return oldest queued change or null
    vars.NextChange = (Func<ExpandoObject>)(() => {
        lock (sync) return queue.Count > 0 ? queue.Dequeue() : null;
    });

    // (Experimental) Creates a 1 ms high-resolution timer for background threads.
    vars.CreateWaitTimer = (Func<dynamic>)(() => {
        const uint timerHighResolution = 0x2;   // CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
        const uint timerAllAccess = 0x1F0003;   // TIMER_ALL_ACCESS

        dynamic ticker = new ExpandoObject();
        ticker.waitFor = null;
        ticker.closeHandle = null;
        ticker.handle = IntPtr.Zero;

        if (!settings["highRes"])
            return ticker;

        try
        {
            var nativeType = (Type)AppDomain.CurrentDomain.GetData("recvx_native");
            if (nativeType == null)
            {
                var typeBuilder = AppDomain.CurrentDomain
                    .DefineDynamicAssembly(new AssemblyName("recvx_native"), System.Reflection.Emit.AssemblyBuilderAccess.Run)
                    .DefineDynamicModule("recvx_native")
                    .DefineType("Native", TypeAttributes.Public | TypeAttributes.Abstract | TypeAttributes.Sealed);

                Action<string, Type, Type[]> import = (name, ret, args) => {
                    var method = typeBuilder.DefinePInvokeMethod(name, "kernel32.dll",
                        MethodAttributes.Public | MethodAttributes.Static | MethodAttributes.PinvokeImpl,
                        CallingConventions.Standard, ret, args,
                        System.Runtime.InteropServices.CallingConvention.Winapi, System.Runtime.InteropServices.CharSet.Unicode);
                    method.SetImplementationFlags(method.GetMethodImplementationFlags() | MethodImplAttributes.PreserveSig);
                };
                import("CreateWaitableTimerExW", typeof(IntPtr), new[] { typeof(IntPtr), typeof(IntPtr), typeof(uint), typeof(uint) });
                import("SetWaitableTimer", typeof(bool), new[] { typeof(IntPtr), typeof(IntPtr), typeof(int), typeof(IntPtr), typeof(IntPtr), typeof(bool) });
                import("WaitForSingleObject", typeof(uint), new[] { typeof(IntPtr), typeof(uint) });
                import("CloseHandle", typeof(bool), new[] { typeof(IntPtr) });

                nativeType = typeBuilder.CreateType();
                AppDomain.CurrentDomain.SetData("recvx_native", nativeType);
            }

            var createTimer = (Func<IntPtr, IntPtr, uint, uint, IntPtr>)Delegate.CreateDelegate(
                typeof(Func<IntPtr, IntPtr, uint, uint, IntPtr>), nativeType.GetMethod("CreateWaitableTimerExW"));
            var setTimer = (Func<IntPtr, IntPtr, int, IntPtr, IntPtr, bool, bool>)Delegate.CreateDelegate(
                typeof(Func<IntPtr, IntPtr, int, IntPtr, IntPtr, bool, bool>), nativeType.GetMethod("SetWaitableTimer"));
            ticker.waitFor = (Func<IntPtr, uint, uint>)Delegate.CreateDelegate(
                typeof(Func<IntPtr, uint, uint>), nativeType.GetMethod("WaitForSingleObject"));
            ticker.closeHandle = (Func<IntPtr, bool>)Delegate.CreateDelegate(
                typeof(Func<IntPtr, bool>), nativeType.GetMethod("CloseHandle"));

            ticker.handle = createTimer(IntPtr.Zero, IntPtr.Zero, timerHighResolution, timerAllAccess);

            IntPtr dueTime = System.Runtime.InteropServices.Marshal.AllocHGlobal(8);

            // 1 ms, relative, in 100 ns units
            System.Runtime.InteropServices.Marshal.WriteInt64(dueTime, -10000L);

            // refire every 1 ms (0 = one-shot)
            if (ticker.handle != IntPtr.Zero && !setTimer(ticker.handle, dueTime, 1, IntPtr.Zero, IntPtr.Zero, false))
            {
                ticker.closeHandle(ticker.handle);
                ticker.handle = IntPtr.Zero;
            }

            System.Runtime.InteropServices.Marshal.FreeHGlobal(dueTime);
        } catch (Exception e) {
            print("CreateWaitTimer: " + e.Message);
            ticker.handle = IntPtr.Zero;
        }

        return ticker;
    });

    // Stops the background thread
    bool stopThread = false;
    vars.StopThread = (Action)(() => {
        lock (sync) stopThread = true;
    });

    // Stalls on the LiveSplit UI thread can cause timing issues, such as delayed splits
    // and missed door transitions. Poll game memory on a separate thread so state changes
    // are never missed. Splits are queued and replayed in order in `update` with exact timing.
    dynamic readTimer = vars.CreateWaitTimer();
    var thread = new System.Threading.Thread(() => {
        dynamic prev = null;
        while (true)
        {
            lock (sync)
            {
                if (stopThread)
                    break;
            }

            if (game.HasExited)
                break;

            dynamic state = vars.ReadState();

            bool changed = prev == null ||
                state.room != prev.room ||
                state.enemy != prev.enemy ||
                state.screen != prev.screen ||
                (state.igt == 0) != (prev.igt == 0);

            for (int i = 0; i < 11 && !changed; ++i)
                changed = state.inventory[i] != prev.inventory[i];

            for (int i = 0; i < state.killed.Length && !changed; ++i)
                changed = state.killed[i] != prev.killed[i];

            for (int i = 0; i < state.events.Length && !changed; ++i)
                changed = state.events[i] != prev.events[i];

            if (changed)
            {
                lock (sync)
                {
                    if (queue.Count < 1024)
                        queue.Enqueue((ExpandoObject)state);
                }
                prev = state;
            }

            if (readTimer.handle != IntPtr.Zero)
                readTimer.waitFor(readTimer.handle, 100);
            else
                System.Threading.Thread.Sleep(1);
        }

        if (readTimer.handle != IntPtr.Zero)
            readTimer.closeHandle(readTimer.handle);
    });
    thread.IsBackground = true;
    thread.Start();

    // Diagnostics thread (measurement only, never splits or retimes).
    dynamic diagTimer = vars.CreateWaitTimer();
    var logger = new System.Threading.Thread(() => {
        bool opened = false;
        TimerPhase prevPhase = timer.CurrentPhase;
        while (true)
        {
            lock (sync)
            {
                if (stopThread)
                    break;
            }

            if (game.HasExited)
                break;

            if (!settings["logDiag"])
            {
                System.Threading.Thread.Sleep(100);
                continue;
            }

            if (timePtr == IntPtr.Zero)
            {
                System.Threading.Thread.Sleep(100);
                continue;
            }

            uint time = 0;
            ushort room = 0;
            byte door = 0;

            try
            {
                memory.ReadValue<uint>(timePtr, out time);
                memory.ReadValue<ushort>(roomPtr, out room);
                memory.ReadValue<byte>(doorFlagPtr, out door);
            }
            catch
            {
                System.Threading.Thread.Sleep(10);
                continue;
            }

            int igt = vars.isBigEndian ? (int)vars.SwapBytesInt(time) : (int)time;
            bool loading = vars.BitCheck(door, 0);

            TimerPhase phase = timer.CurrentPhase;
            if (phase != prevPhase)
            {
                if (prevPhase == TimerPhase.NotRunning && phase == TimerPhase.Running)
                {
                    // Run started
                    dynamic entry = new ExpandoObject();
                    entry.@event = "started";
                    vars.LogDiag(entry);
                }

                if (phase == TimerPhase.Ended)
                {
                    // Run finished
                    dynamic entry = new ExpandoObject();
                    entry.@event = "finished";
                    vars.LogDiag(entry);
                }

                if (phase == TimerPhase.NotRunning && prevPhase != TimerPhase.Ended)
                {
                    // Run reset
                    dynamic entry = new ExpandoObject();
                    entry.@event = "reset";
                    vars.LogDiag(entry);
                }

                if (phase == TimerPhase.NotRunning)
                    opened = false;

                prevPhase = phase;
            }

            if (loading && !opened)
            {
                // Door load started
                opened = true;

                dynamic entry = new ExpandoObject();
                entry.@event = "door_opened";
                entry.room = vars.SwapBytes(room);
                entry.igt = igt;
                vars.LogDiag(entry);
            }
            else if (!loading && opened)
            {
                // Door load finished
                opened = false;

                dynamic entry = new ExpandoObject();
                entry.@event = "door_closed";
                entry.room = vars.SwapBytes(room);
                entry.igt = igt;
                vars.LogDiag(entry);
            }

            if (diagTimer.handle != IntPtr.Zero)
                diagTimer.waitFor(diagTimer.handle, 100);
            else
                System.Threading.Thread.Sleep(1);
        }

        if (diagTimer.handle != IntPtr.Zero)
            diagTimer.closeHandle(diagTimer.handle);
    });
    logger.IsBackground = true;
    logger.Start();

    // Initialise values
    vars.UpdateProduct();
    vars.UpdateCurrent();
}

update
{
    vars.start = false;
    vars.split = false;

    vars.UpdateProduct();
    vars.UpdateCurrent();

    TimerPhase phase = timer.CurrentPhase;
    if (phase == TimerPhase.NotRunning)
    {
        vars.ResetSplits();
        vars.ResetDoorSplits();
        vars.ResetItemSplits();
        vars.ResetKilledSplits();
        vars.ResetEventsSplits();
    }

    // Replay the state changes since the last tick, in order
    for (dynamic state = vars.NextChange(); state != null; state = vars.NextChange())
    {
        dynamic prev = vars.queue;
        vars.queue = state;

        if (prev == null || phase == TimerPhase.Ended)
            continue;

        bool start = phase == TimerPhase.NotRunning;
        bool match = start
            ? vars.CheckStart(state, prev)
            : vars.CheckSplit(state, prev);

        if (!match)
            continue;

        vars.start = start;
        vars.split = !start;

        current.igt = state.igt;
        current.time = state.time;
        current.real = state.real;

        break;
    }
}

start
{
    return vars.start;
}

split
{
    return vars.split;
}

gameTime
{
    if (settings["FRT"])
        return TimeSpan.FromSeconds(current.time / 60.0);

    if (settings["RRT"])
        return TimeSpan.FromMilliseconds((double)current.real);

    if (settings["LRT"])
        return;

    return TimeSpan.FromSeconds(current.igt / 60.0);
}

isLoading
{
    bool enabled = settings["LRT"] && !settings["FRT"] && !settings["RRT"];
    return enabled ? current.loading : true;
}

exit
{
    vars.StopThread();
}

shutdown
{
    if (((IDictionary<string, object>)vars).ContainsKey("StopThread"))
        vars.StopThread();
}
