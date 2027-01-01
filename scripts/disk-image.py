"""Makes the disk image people download: disk-image.py Keytray.app out.dmg

The picture in the window is assets/dmg/background.tiff, 660 x 420 points at 1x and 2x. It has a cut-out for each icon, so
the places and the icon size below belong to it. Finder reads it from inside the app, which already carries the assets folder.
A hidden file next to the app would give the window a scroll bar on Macs that show hidden files.
"""
import os
import subprocess
import sys
import tempfile
import time

from ds_store import DSStore
from mac_alias import Alias

app, out = sys.argv[1:3]
size, icon = (660, 420), 144
places = {"Keytray.app": (190, 192), "Applications": (470, 192)}
picture = "Keytray.app/Contents/Resources/assets/dmg/background.tiff"
title_bar = 32


def run(*command):
    subprocess.run(command, check=True, stdout=subprocess.DEVNULL)


def detach(disk):
    """Spotlight or a virus scan can hold on to a new disk for a few seconds."""
    for wait in (1, 2, 4, 8):
        if subprocess.run(["hdiutil", "detach", disk, "-quiet"]).returncode == 0:
            return
        time.sleep(wait)
    run("hdiutil", "detach", disk, "-force", "-quiet")


if not os.path.exists(os.path.join(os.path.dirname(app.rstrip("/")), picture)):
    sys.exit("The app has no assets/dmg/background.tiff. Run scripts/bundle.sh first.")

with tempfile.TemporaryDirectory() as tmp:
    # Mounted away from /Volumes, where an older Keytray disk may still be open. The path has to be the real one, without the
    # /var link, or the reference to the picture comes out wrong and Finder shows an empty window.
    tmp = os.path.realpath(tmp)
    draft, disk = tmp + "/draft.dmg", tmp + "/mount/Keytray"
    os.makedirs(disk)
    used = int(subprocess.check_output(["du", "-sm", app]).split()[0])
    run("hdiutil", "create", "-quiet", "-size", f"{used + 20}m", "-fs", "HFS+", "-volname", "Keytray", draft)
    run("hdiutil", "attach", draft, "-quiet", "-nobrowse", "-noautoopen", "-mountpoint", disk)
    try:
        run("ditto", app, disk + "/Keytray.app")
        os.symlink("/Applications", disk + "/Applications")
        alias = Alias.for_file(f"{disk}/{picture}")
        alias.volume.posix_path = "/Volumes/Keytray"
        if os.fsdecode(alias.target.posix_path).lstrip("/") != picture:
            sys.exit(f"The window would look for its picture in the wrong place: {alias.target.posix_path}")
        with DSStore.open(disk + "/.DS_Store", "w+") as store:
            store["."]["vSrn"] = ("long", 1)
            store["."]["icvl"] = ("type", b"icnv")
            store["."]["bwsp"] = {
                "WindowBounds": "{{200, 200}, {%d, %d}}" % (size[0], size[1] + title_bar),
                "ShowSidebar": False, "ContainerShowSidebar": False, "ShowToolbar": False, "ShowTabView": False,
                "ShowStatusBar": False, "ShowPathbar": False, "PreviewPaneVisibility": False, "SidebarWidth": 0,
            }
            store["."]["icvp"] = {
                "viewOptionsVersion": 1, "backgroundType": 2, "backgroundImageAlias": alias.to_bytes(),
                "backgroundColorRed": 1.0, "backgroundColorGreen": 1.0, "backgroundColorBlue": 1.0,
                "iconSize": float(icon), "textSize": 13.0, "labelOnBottom": True, "arrangeBy": "none",
                "showIconPreview": False, "showItemInfo": False, "gridSpacing": 100.0, "gridOffsetX": 0.0, "gridOffsetY": 0.0,
                "scrollPositionX": 0.0, "scrollPositionY": 0.0,
            }
            for name, place in places.items():
                store[name]["Iloc"] = place
        run("rm", "-rf", disk + "/.fseventsd", disk + "/.Trashes")
    finally:
        detach(disk)
    run("hdiutil", "convert", draft, "-quiet", "-format", "UDZO", "-ov", "-o", out)
