"""Packs the release archives into dist/ (run by tools/build.ps1 -Package after the builds):

  dist/ULANA-SkyrimSE-<version>.zip       the game mod (install with a mod manager): Data layout
      SKSE/Plugins/ULANA.dll, ULANA.esp, SEQ/ULANA.seq, Scripts/*.pex, Scripts/Source/*.psc, Sound/ULANA/*.wav, ULANA-README.md
  dist/skyrim_se-profile-<version>.zip    the ULANA game profile (ULANA: Settings > Game > Import game)
      game.json, characters.csv, characters_csv_attribution.txt, lore.txt, actions/*.json,
      prompts/*.txt  (no voices)

Usage: python tools/package.py <version>
"""
import os
import struct
import subprocess
import sys
import time
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def archive_time():
    """The last commit's time: equal inputs give equal archives (SOURCE_DATE_EPOCH overrides it)."""
    epoch = os.environ.get("SOURCE_DATE_EPOCH")
    if not epoch:
        try:
            epoch = subprocess.check_output(["git", "-C", ROOT, "log", "-1", "--format=%ct"], text=True).strip()
        except (OSError, subprocess.CalledProcessError):
            epoch = "315532800"  # the earliest time a zip can hold
    return time.gmtime(int(epoch))[:6]


FIXED_TIME = archive_time()


def add(z, src, name):
    with open(src, "rb") as f:
        add_bytes(z, f.read(), name)


def add_bytes(z, data, name):
    info = zipfile.ZipInfo(name.replace("\\", "/"), FIXED_TIME)
    info.compress_type = zipfile.ZIP_DEFLATED
    info.flag_bits |= 0x800  # UTF-8 names
    z.writestr(info, data, compresslevel=6)


# SEQ/ULANA.seq: the Start Game Enabled quests that have dialogue. Without it the engine never loads their
# dialogue and the lines do not show. Form ids as stored in ULANA.esp: the file's own index is its master count
# (Skyrim.esm only: 01), then the local id.
SEQ_QUESTS = [0x000892]  # ULANADialogue (game_data/esp/Quests)
ESP_MASTERS = 1


def seq_bytes():
    return b"".join(struct.pack("<I", (ESP_MASTERS << 24) | q) for q in SEQ_QUESTS)


def need(path):
    if not os.path.isfile(path):
        raise SystemExit(f"missing {path}: build first (tools/build.ps1 -Package)")
    return path


def main():
    version = sys.argv[1]
    dist = os.path.join(ROOT, "dist")
    os.makedirs(dist, exist_ok=True)

    mod_zip = os.path.join(dist, f"ULANA-SkyrimSE-{version}.zip")
    entries = [
        (need(os.path.join(ROOT, "build", "ULANA.dll")), "SKSE/Plugins/ULANA.dll"),
        (need(os.path.join(ROOT, "build", "plugin", "ULANA.esp")), "ULANA.esp"),
        (need(os.path.join(ROOT, "README.md")), "ULANA-README.md"),
    ]
    # Loose files the mod rewrites at runtime (the engine only finds names that exist when the game starts).
    sounds = os.path.join(ROOT, "game_data", "Sound", "ULANA")
    for name in sorted(os.listdir(sounds)):
        entries.append((os.path.join(sounds, name), f"Sound/ULANA/{name}"))
    scripts = os.path.join(ROOT, "game_data", "scripts")
    for name in sorted(os.listdir(scripts)):
        if name.endswith(".psc"):
            entries.append((os.path.join(scripts, name), f"Scripts/Source/{name}"))
            pex = name[:-4] + ".pex"
            entries.append((need(os.path.join(ROOT, "build", "papyrus", pex)), f"Scripts/{pex}"))
    with zipfile.ZipFile(mod_zip, "w") as z:
        for src, name in sorted(entries, key=lambda e: e[1]):
            add(z, src, name)
        add_bytes(z, seq_bytes(), "SEQ/ULANA.seq")
    print(f"{mod_zip}: {len(entries) + 1} files")

    prof = os.path.join(ROOT, "profile", "skyrim_se")
    prof_zip = os.path.join(dist, f"skyrim_se-profile-{version}.zip")
    files = []
    for dirpath, _, names in os.walk(prof):
        for n in names:
            full = os.path.join(dirpath, n)
            rel = os.path.relpath(full, prof).replace("\\", "/")
            low = rel.lower()
            if low.endswith((".wav", ".mp3", ".ogg", ".flac", ".xwm", ".fuz", ".lip")):
                raise SystemExit(f"voices never go in the profile: {rel}")
            files.append((full, rel))
    with zipfile.ZipFile(prof_zip, "w") as z:
        for src, name in sorted(files, key=lambda e: e[1]):
            add(z, src, name)
    print(f"{prof_zip}: {len(files)} files")


if __name__ == "__main__":
    main()
