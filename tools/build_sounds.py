"""Copies the sounds the game uses from the CC0 packs into assets/sounds/.

    python tools/build_sounds.py

A file is <cue>_<n>.<ext>; the game plays a cue by picking one of its files.
The files are copied untouched: src/audio/sound_player.cpp trims and levels
them as it loads them. So to try another sound, change a line here - or just
drop a .ogg or .wav of the right name into assets/sounds/ - and configure.

All four packs are CC0 (public domain), from opengameart.org:
  creature 1         80 CC0 creature SFX, by rubberduck
  creature 2         80 CC0 creature SFX #2, by rubberduck
  breaking and hits  75 CC0 breaking / falling / hit sfx, by rubberduck
  swishes            Swishes Sound Pack, by artisticdude
"""
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PACKS = ROOT.parent / "Asset packs" / "Sounds (CC0)"
OUT = ROOT / "assets" / "sounds"

# cue -> the files that can answer it
CUES = {
    # The bat: air, a low thud, and something cracking on top of it.
    "bat_swing": "swish-3 swish-7 swish-9",
    "bat_thud": "bfh1_wood_hit_02 bfh1_hit_07 bfh1_hit_02",
    "bat_crack": "bfh1_hit_01 bfh1_wood_breaking_03 bfh1_hit_12",
    "bat_kill": "bfh1_breaking_02 bfh1_falling_06 bfh1_wood_breaking_04",
    "boss_kill": "bfh1_falling_04",
    "player_hurt": "human_02 human_05 human_07",
    "player_eat": "eat_01 eat_02 eat_03",
    "player_die": "human_03",
    # The bones: dry and mid-pitched.
    "bones_notice": "monster_08 monster_15 troll_03",
    "bones_prowl": "weird_07 weird_08 grunt_05",
    "bones_attack": "attack_02 monster_10 monster_11",
    "bones_hurt": "hurt_05 misc_20 misc_03",
    "bones_die": "die_01 die_02 hurt_03",
    # Whatever flies: shrill.
    "flyer_notice": "monster_02 monster_18",
    "flyer_prowl": "bug_10 bug_04",
    "flyer_attack": "monster_16 alien_07",
    "flyer_hurt": "hurt_02 misc_17",
    "flyer_die": "die_04 monster_01",
    # The dark ones: low, since they are heard before they are seen.
    "dark_notice": "roar_03 grunt_04",
    "dark_prowl": "misc_09 misc_10 monster_12",
    "dark_attack": "monster_05 misc_18 misc_19",
    "dark_hurt": "misc_15 hurt_04",
    "dark_die": "die_03 misc_05",
    "brute_notice": "roar_06",
    "brute_prowl": "grunt_02 grunt_08",
    "brute_attack": "grunt_07 troll_02",
    "brute_hurt": "troll_01",
    "brute_die": "roar_04",
    "giant_notice": "roar_04",
    "giant_prowl": "monster_06 monster_09",
    "giant_attack": "roar_05",
    "giant_hurt": "monster_03 monster_12",
    "giant_die": "monster_20",
    "slam_thud": "stomp_01",
    "slam_rubble": "bfh1_rock_falling_01 bfh1_falling_05",
    "hooded_notice": "scream_02",
    "hooded_prowl": "weird_06 breath",
    "hooded_attack": "spit_02",
    "hooded_summon": "scream_01",
    "hooded_hurt": "monster_13",
    "hooded_die": "monster_19",
    "bolt_burst": "slime_02 slime_07",
}


def main():
    found = {p.stem: p for p in PACKS.rglob("*")
             if p.suffix in (".ogg", ".wav") and not p.name.startswith("._")}
    missing = [s for names in CUES.values() for s in names.split() if s not in found]
    if missing:
        sys.exit(f"not in {PACKS}: {' '.join(missing)}")
    OUT.mkdir(parents=True, exist_ok=True)
    total = 0
    for cue, names in CUES.items():
        for n, name in enumerate(names.split(), 1):
            out = OUT / f"{cue}_{n}{found[name].suffix}"
            shutil.copyfile(found[name], out)
            total += out.stat().st_size
    print(f"{len(CUES)} cues, {total // 1024} KB in {OUT}")


if __name__ == "__main__":
    main()
