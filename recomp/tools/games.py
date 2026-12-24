"""The games this project builds, told apart by the boot program on the disc.

Search for Reptar (all seven discs, tools/regions.py) is the original port: its build is everything in recomp/ as it
was before a second game came. Studio Tour is a separate port of the same developer's next game (same engine and
PsyQ libraries, different program): its own native code lives in recomp/studio/, its build in build_studio/, and it
shares only the PS1 device runtime with Reptar. Nothing in here changes a Reptar build.
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
RECOMP = os.path.dirname(HERE)


class Game:
    def __init__(self, gid, name, boots, exe, out, file, **kw):
        self.id = gid
        self.name = name        # full title
        self.boots = boots      # boot programs on the disc (upper case, no ;1)
        self.exe = exe          # built program name (Windows)
        self.out = out          # default build folder next to recomp/
        self.file = file        # base name of the ini and log
        self.discs = kw.get("discs", {})   # sha1 -> (disc name, serial, language), for games outside regions.py
        self.gp = kw.get("gp", 0)


REPTAR = Game("reptar", "Rugrats: Search for Reptar", None, "Rugrats.exe", "build", "rugrats")
# The USA disc. Its SHA1 is the image here (one MODE2/2352 track, 505,830,528 bytes); not yet checked against redump.
STUDIO = Game("studio", "Rugrats: Studio Tour", ["SLUS_008.80"], "StudioTour.exe", "build_studio", "studiotour",
              discs={"9b5ff700d9b10365f5d16a12409b9ccd4a1bbd84": ("Rugrats: Studio Tour (USA)", "SLUS-00880", "English")},
              gp=0x800C7138)
GAMES = [REPTAR, STUDIO]
STUDIO_DIR = os.path.join(RECOMP, "studio")   # Studio Tour's own native code (hooks, per-game tables)


def by_boot(boot):
    """the game whose disc boots this program; Reptar for anything else (regions.py checks its discs)"""
    b = boot.strip("/").upper()
    return next((g for g in GAMES if g.boots and b in g.boots), REPTAR)


def by_id(gid):
    return next((g for g in GAMES if g.id == gid), REPTAR)


def of_disc(path):
    """game of a disc image, read from its SYSTEM.CNF (fast: no hashing); extract.py checks the SHA1"""
    from psxdisc import Disc
    try:
        return by_boot(Disc(path).boot_exe_name())
    except (OSError, ValueError, KeyError):
        return REPTAR
