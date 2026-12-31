# CubeMX generation ownership and HAL patch guard

Status: implementation of regeneration guard; manual CubeMX hook setup and on-target timing validation pending.

## Evidence

CubeMX commit 5f5c0a93c55618721fb0cfb276ca859f4f7d7c7c overwrote the custom HAL I2C source. At HEAD 454c04ee52e571eff7c86fc80b45e5f3ab425db8 the firmware built, but static-observer-contract failed (Actions run 53040082345). Comparison against pre-generation e0ab7c7c1727026a2a278f501d1ad37a06979f78 shows exactly two replaced BUSY-wait blocks, in HAL_I2C_Master_Transmit_IT and HAL_I2C_Master_Receive_IT. No other changes in this HAL file.

CubeMX owns generated peripheral setup, MSP/interrupt initialization, vendor packages. Keep custom application entry points inside the existing USER CODE areas and independent application modules in their own files. USER CODE markers do not preserve arbitrary modifications to copied vendor files.

## Reproduction and policy

- Restore the exact previous patched HAL blob (b26c64eebff0197aaa40b9e5d81b86105132f125).
- The versioned executable tools/cubemx_post_generate.py applies the exact same two changes to the pristine regenerated blob (9ad44f63bd64a5d0cb5f083d88bf271fb0a02bdd). It verifies input and output Git blob fingerprints and is idempotent.
- Unknown vendor contents fail closed without modifying files. Whenever updating STM32CubeF4, review the HAL source and patch against the new vendor version before updating fingerprints.
- Preserve the original blob byte layout with a targeted .gitattributes rule.
- The normal firmware build checks the patched version before compiling. CI runs both the regeneration test and the existing observer contract tests. No silent auto-patch at build time.
- CubeMX backups remain local (ignored); do not version Core/Inc/Backup or Core/Src/Backup.
- The generated USART1/DMA configuration is verified against the UART bring-up contract. CI builds the normal image and an explicit UART-enabled image; default remains unchanged until on-target qualification.

## STM32CubeMX: local hook setup

Project Manager > Code Generator:
- Keep User Code when re-generating: enabled.
- Backup previously generated files when re-generating: optional; backups are ignored.
- Do not change Copy only necessary library files to reference an external SDK (build expects local vendor sources).
- In User Actions > After Code Generation, use Browse to select the executable script tools/cubemx_post_generate.py from the current checkout. Get its absolute path with `realpath tools/cubemx_post_generate.py` from the repository root.
- A machine-specific path is not a portable repository setting. Verify the configured path after moving the checkout. The .ioc callback configuration is left to the local UI; if a relative path is supported by the installed version, verify it before sharing it.
- Recheck the post-generation console for patch output. If the callback is missing or fails, manually run `python3 tools/cubemx_post_generate.py`, followed by `python3 tools/cubemx_post_generate.py --check`.

For CubeIDE, optionally configure a local pre-build command invoking the same script with --check. The CLI build already checks it. Do not ignore a nonzero script result or a failed static test. Review git diff before commit; do not overwrite unrelated changes or use force push.
