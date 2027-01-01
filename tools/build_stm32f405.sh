#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FW_DIR="$ROOT/integrations/STM32_firmware/STM32F405_USB_CDC/"
BUILD_DIR="${BUILD_DIR:-${TMPDIR:-/tmp}/stm32f405_usb_cdc_build}"
CC="${ARM_NONE_EABI_GCC:-arm-none-eabi-gcc}"
OBJCOPY="${ARM_NONE_EABI_OBJCOPY:-arm-none-eabi-objcopy}"
SIZE="${ARM_NONE_EABI_SIZE:-arm-none-eabi-size}"

# Refuse to build when CubeMX has silently replaced the reviewed nonblocking HAL.
python3 "$ROOT/tools/cubemx_post_generate.py" --check

for tool in "$CC" "$OBJCOPY" "$SIZE"; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "Missing tool: $tool" >&2
        exit 127
    fi
done

mkdir -p "$BUILD_DIR/obj"
rm -f "$BUILD_DIR/obj/"*.o "$BUILD_DIR/STM32F405_USB_CDC.elf" \
      "$BUILD_DIR/STM32F405_USB_CDC.map" "$BUILD_DIR/STM32F405_USB_CDC.hex" \
      "$BUILD_DIR/STM32F405_USB_CDC.bin"

CPU_FLAGS=(
    -mcpu=cortex-m4
    -mthumb
    -mfpu=fpv4-sp-d16
    -mfloat-abi=hard
)
CFLAGS=(
    "${CPU_FLAGS[@]}"
    -std=gnu11
    -Og
    -g3
    -Wall
    -Wextra
    -Werror=implicit-function-declaration
    -ffunction-sections
    -fdata-sections
    -fno-common
    -DUSE_HAL_DRIVER
    -DSTM32F405xx
)
if [[ "${ROBOT_FIRMWARE_ENABLE_SWD_TRACE:-0}" == "1" ]]; then
    CFLAGS+=(-DROBOT_FIRMWARE_ENABLE_SWD_TRACE=1)
fi
if [[ "${ROBOT_UART_TRACE_ENABLE:-0}" == "1" ]]; then
    CFLAGS+=(-DROBOT_UART_TRACE_ENABLE=1)
    if [[ "${ROBOT_UART_SNAPSHOT_ENABLE:-1}" == "0" ]]; then
        CFLAGS+=(-DROBOT_UART_SNAPSHOT_ENABLE=0)
    fi
fi
INCLUDES=(
    -I"$FW_DIR/Core/Inc"
    -I"$FW_DIR/USB_DEVICE/App"
    -I"$FW_DIR/USB_DEVICE/Target"
    -I"$FW_DIR/Drivers/STM32F4xx_HAL_Driver/Inc"
    -I"$FW_DIR/Drivers/STM32F4xx_HAL_Driver/Inc/Legacy"
    -I"$FW_DIR/Middlewares/ST/STM32_USB_Device_Library/Core/Inc"
    -I"$FW_DIR/Middlewares/ST/STM32_USB_Device_Library/Class/CDC/Inc"
    -I"$FW_DIR/Drivers/CMSIS/Device/ST/STM32F4xx/Include"
    -I"$FW_DIR/Drivers/CMSIS/Include"
)

SOURCE_DIRS=(
    "$FW_DIR/Core/Src"
    "$FW_DIR/Drivers/STM32F4xx_HAL_Driver/Src"
    "$FW_DIR/Middlewares/ST/STM32_USB_Device_Library/Core/Src"
    "$FW_DIR/Middlewares/ST/STM32_USB_Device_Library/Class/CDC/Src"
    "$FW_DIR/USB_DEVICE/App"
    "$FW_DIR/USB_DEVICE/Target"
)

mapfile -t SOURCES < <(find "${SOURCE_DIRS[@]}" -type f -name '*.c' -print | sort)
if [[ ${#SOURCES[@]} -eq 0 ]]; then
    echo "No STM32 C sources found" >&2
    exit 2
fi

OBJECTS=()
for source in "${SOURCES[@]}"; do
    relative="${source#"$ROOT/"}"
    object_name="${relative//\//_}"
    object_name="${object_name//./_}.o"
    object="$BUILD_DIR/obj/$object_name"
    echo "[CC] $relative"
    "$CC" "${CFLAGS[@]}" "${INCLUDES[@]}" -c "$source" -o "$object"
    OBJECTS+=("$object")
done

STARTUP="$FW_DIR/Core/Startup/startup_stm32f405rgtx.s"
if [[ ! -f "$STARTUP" ]]; then
    echo "Missing startup source: $STARTUP" >&2
    exit 2
fi
echo "[AS] Core/Startup/startup_stm32f405rgtx.s"
"$CC" "${CPU_FLAGS[@]}" -x assembler-with-cpp -c "$STARTUP" \
    -o "$BUILD_DIR/obj/startup_stm32f405rgtx.o"
OBJECTS+=("$BUILD_DIR/obj/startup_stm32f405rgtx.o")

echo "[LD] STM32F405_USB_CDC.elf"
"$CC" "${CPU_FLAGS[@]}" "${OBJECTS[@]}" \
    -T"$FW_DIR/STM32F405RGTX_FLASH.ld" \
    -Wl,--gc-sections \
    -Wl,-Map="$BUILD_DIR/STM32F405_USB_CDC.map" \
    --specs=nano.specs --specs=nosys.specs \
    -Wl,--start-group -lc -lm -Wl,--end-group \
    -o "$BUILD_DIR/STM32F405_USB_CDC.elf"

"$OBJCOPY" -O ihex "$BUILD_DIR/STM32F405_USB_CDC.elf" \
    "$BUILD_DIR/STM32F405_USB_CDC.hex"
"$OBJCOPY" -O binary "$BUILD_DIR/STM32F405_USB_CDC.elf" \
    "$BUILD_DIR/STM32F405_USB_CDC.bin"

echo "[SIZE]"
"$SIZE" -A "$BUILD_DIR/STM32F405_USB_CDC.elf"
echo "Build output: $BUILD_DIR"
