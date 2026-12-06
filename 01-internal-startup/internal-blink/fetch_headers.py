#!/usr/bin/env python3
"""Download official device/core headers; never invent substitutes for them."""
import json
from pathlib import Path
import sys
import urllib.error
import urllib.request

ROOT = Path(__file__).resolve().parent
ST = "https://raw.githubusercontent.com/STMicroelectronics/cmsis-device-f4/master"
ARM = "https://raw.githubusercontent.com/ARM-software/CMSIS_5/5.9.0"
FILES = [
    *((f"{ST}/Include/{name}", f"vendor/st/{name}") for name in (
        "stm32f4xx.h", "stm32f407xx.h", "system_stm32f4xx.h")),
    (f"{ST}/LICENSE.md", "vendor/st/LICENSE.md"),
    *((f"{ARM}/CMSIS/Core/Include/{name}", f"vendor/cmsis/{name}") for name in (
        "core_cm4.h", "cmsis_version.h", "cmsis_compiler.h", "cmsis_gcc.h",
        "mpu_armv7.h")),
    (f"{ARM}/LICENSE.txt", "vendor/cmsis/LICENSE.txt"),
]


def main():
    for url, relative in FILES:
        target = ROOT / relative
        if target.is_file():
            print(f"Present: {relative}")
            continue
        print(f"Downloading: {relative}", flush=True)
        try:
            with urllib.request.urlopen(url, timeout=30) as response:
                data = response.read()
        except (urllib.error.URLError, TimeoutError) as error:
            print(f"Download failed: {error}\nRun this script in your host terminal with internet access.", file=sys.stderr)
            return 1
        target.parent.mkdir(parents=True, exist_ok=True)
        temporary = target.with_suffix(target.suffix + ".part")
        temporary.write_bytes(data)
        temporary.replace(target)
    (ROOT / "vendor/sources.json").write_text(json.dumps(
        {relative: url for url, relative in FILES}, indent=2) + "\n")
    print("Official headers are ready. Run: make -C internal-blink")
    return 0


if __name__ == "__main__":
    sys.exit(main())
