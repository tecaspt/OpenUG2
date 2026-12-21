#!/usr/bin/env python3
"""Capture the fixed retail menu with both backends and report RGB differences.

Build first: make build/vk_gl_menu_gl build/vk_gl_menu_vk
Requires Pillow and OPENUG2_DATA. Images are written under build/scratch.
"""
import os
from pathlib import Path
import subprocess
import sys

from PIL import Image, ImageChops, ImageStat


def main():
    root = os.environ.get("OPENUG2_DATA")
    if not root or not Path(root).is_dir():
        print("OPENUG2_DATA must point to the game data", file=sys.stderr)
        return 2
    out = Path("build/scratch")
    out.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env.update(SDL_VIDEODRIVER="offscreen", LIBGL_ALWAYS_SOFTWARE="1")
    for backend in ("gl", "vk"):
        run_env = env.copy()
        if backend == "vk":
            run_env["VK_DRIVER_FILES"] = "/usr/share/vulkan/icd.d/lvp_icd.json"
        result = subprocess.run([f"build/vk_gl_menu_{backend}", root,
                                 str(out / f"menu_{backend}.png")], env=run_env)
        if result.returncode:
            return result.returncode
    with Image.open(out / "menu_gl.png") as gl, Image.open(out / "menu_vk.png") as vk:
        if gl.size != vk.size:
            print("capture sizes differ", file=sys.stderr)
            return 1
        diff = ImageChops.difference(gl.convert("RGB"), vk.convert("RGB"))
        stat = ImageStat.Stat(diff)
        histogram = diff.convert("RGB").histogram()
        maximum = max(i % 256 for i, count in enumerate(histogram) if count)
        changed = sum(1 for pixel in diff.getdata() if pixel != (0, 0, 0))
        total = gl.width * gl.height
        print(f"menu: {total} pixels, changed={changed} ({100 * changed / total:.2f}%), "
              f"mean RGB absolute error={sum(stat.mean) / 3:.4f}, max={maximum}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
