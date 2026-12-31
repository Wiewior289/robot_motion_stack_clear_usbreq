#!/usr/bin/env python3
"""Reapply the reviewed STM32CubeF4 V1.28.3 nonblocking HAL I2C patch."""
import argparse
import hashlib
import os
from pathlib import Path
import stat
import tempfile

ROOT = Path(__file__).resolve().parents[1]
HAL = ROOT / "integrations/STM32_firmware/STM32F405_USB_CDC/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_i2c.c"
# Exact Git blob IDs from CubeMX regeneration and the previous reviewed patch.
PRISTINE = "9ad44f63bd64a5d0cb5f083d88bf271fb0a02bdd"
PATCHED = "b26c64eebff0197aaa40b9e5d81b86105132f125"
OLD = "  __IO uint32_t count = 0U;\r\n\r\n  if (hi2c->State == HAL_I2C_STATE_READY)\r\n  {\r\n    /* Wait until BUSY flag is reset */\r\n    count = I2C_TIMEOUT_BUSY_FLAG * (SystemCoreClock / 25U / 1000U);\r\n    do\r\n    {\r\n      count--;\r\n      if (count == 0U)\r\n      {\r\n        hi2c->PreviousState       = I2C_STATE_NONE;\r\n        hi2c->State               = HAL_I2C_STATE_READY;\r\n        hi2c->Mode                = HAL_I2C_MODE_NONE;\r\n        hi2c->ErrorCode           |= HAL_I2C_ERROR_TIMEOUT;\r\n\r\n        return HAL_BUSY;\r\n      }\r\n    }\r\n    while (__HAL_I2C_GET_FLAG(hi2c, I2C_FLAG_BUSY) != RESET);\r\n\r\n    /* Process Locked */".encode("ascii")
NEW = "  if (hi2c->State == HAL_I2C_STATE_READY)\n  {\n    /*\n     * Interrupt-driven APIs must never spin waiting for the bus. Return\n     * immediately and leave retry/timeout/recovery policy to the caller.\n     */\n    if (__HAL_I2C_GET_FLAG(hi2c, I2C_FLAG_BUSY) != RESET)\n    {\n      return HAL_BUSY;\n    }\n\n    /* Process Locked */".encode("ascii")

def blob_id(data):
    return hashlib.sha1(f"blob {len(data)}\0".encode("ascii") + data).hexdigest()

def patch_bytes(data):
    fingerprint = blob_id(data)
    if fingerprint == PATCHED:
        return data
    if fingerprint != PRISTINE:
        raise ValueError(f"Unknown HAL I2C source {fingerprint}; review vendor changes before updating the patch")
    if data.count(OLD) != 2:
        raise ValueError("Expected exactly two matching BUSY-wait blocks")
    patched = data.replace(OLD, NEW)
    if blob_id(patched) != PATCHED:
        raise ValueError("Patched HAL differs from the previously reviewed version")
    return patched

def apply_file(path, check=False):
    data = path.read_bytes()
    patched = patch_bytes(data)
    if patched == data:
        return "HAL I2C patch already present"
    if check:
        raise ValueError("CubeMX regenerated the unpatched HAL I2C. Run tools/cubemx_post_generate.py before building")
    tmp = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".hal_i2c_patch_", delete=False) as out:
            tmp = Path(out.name)
            out.write(patched)
        os.chmod(tmp, stat.S_IMODE(path.stat().st_mode))
        os.replace(tmp, path)
    finally:
        if tmp is not None:
            tmp.unlink(missing_ok=True)
    return "Restored both nonblocking HAL I2C entry points"

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Validate without modifying files")
    args = parser.parse_args()
    try:
        print(apply_file(HAL, args.check))
    except (OSError, ValueError) as exc:
        parser.exit(1, f"ERROR: {exc}\n")

if __name__ == "__main__":
    main()
