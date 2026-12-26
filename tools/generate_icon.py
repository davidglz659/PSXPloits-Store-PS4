#!/usr/bin/env python3
"""Copy the bundled PSXPloits Store icon to the PS4 package metadata directory."""
from pathlib import Path
import shutil
import sys

source = Path(__file__).resolve().parents[1] / "assets" / "icon0.png"
shutil.copyfile(source, sys.argv[1])
