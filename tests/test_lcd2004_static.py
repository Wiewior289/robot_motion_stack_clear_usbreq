#!/usr/bin/env python3
"""Fast source-level invariants for the STM32F405 LCD observer integration."""

from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
FW = ROOT / "integrations/STM32_firmware/STM32F405_USB_CDC/"
CORE = FW / "Core"


class LcdObserverContractTests(unittest.TestCase):
    def read(self, relative: str) -> str:
        return (FW / relative).read_text(encoding="utf-8")

    def test_lcd_path_is_non_blocking(self):
        files = [
            "Core/Src/lcd2004_driver.c",
            "Core/Src/lcd_renderer.c",
            "Core/Src/lcd_diagnostic.c",
            "Core/Src/i2c_async_transport.c",
            "Core/Src/lcd2004_board_config.c",
        ]
        forbidden = (
            "HAL_Delay(",
            "HAL_I2C_Master_Transmit(",
            "malloc(",
            "calloc(",
            "realloc(",
            "free(",
        )
        for name in files:
            source = self.read(name)
            for token in forbidden:
                self.assertNotIn(token, source, f"{name} contains {token}")

        transport = self.read("Core/Src/i2c_async_transport.c")
        self.assertIn("HAL_I2C_Master_Transmit_IT(", transport)
        self.assertIn("HAL_I2C_Master_Abort_IT(", transport)
        self.assertIn("I2C_ASYNC_WAIT_BUS_IDLE", transport)
        self.assertIn("I2C_RECOVERY_STEP_DEINIT", transport)
        self.assertIn("I2C_RECOVERY_STEP_INIT", transport)
        self.assertNotIn("while (", transport)
        driver = self.read("Core/Src/lcd2004_driver.c")
        self.assertNotIn("I2CAsyncTransport_Service();", driver)
        driver = self.read("Core/Src/lcd2004_driver.c")
        self.assertIn("#define LCD_RETRY_DELAY_MS    1U", driver)
        self.assertIn("LCD2004_GetTxCount", driver)
        renderer = self.read("Core/Src/lcd_renderer.c")
        self.assertIn("LCDRenderer_GetRenderCount", renderer)


    def test_hal_interrupt_entry_points_never_spin_on_bus_busy(self):
        hal = self.read(
            "Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_i2c.c"
        )
        for name in (
            "HAL_I2C_Master_Transmit_IT(",
            "HAL_I2C_Master_Receive_IT(",
        ):
            start = hal.index(name)
            end = hal.index("\n/**", start)
            body = hal[start:end]
            self.assertIn(
                "__HAL_I2C_GET_FLAG(hi2c, I2C_FLAG_BUSY)", body, name
            )
            self.assertIn("return HAL_BUSY;", body, name)
            self.assertNotIn("while (", body, name)
            self.assertNotIn("do\n", body, name)

    def test_mapping_gate_is_fail_closed_when_profile_is_unverified(self):
        header = self.read("Core/Inc/lcd2004_board_config.h")
        board = self.read("Core/Src/lcd2004_board_config.c")

        # The profile is verified on the assembled HM-style backpack. Keep
        # the compile-time gate fail-closed for any future unverified profile.
        self.assertIn("#if (LCD2004_PCF8574_MAPPING_VERIFIED == 1U)", board)
        self.assertIn("return LCD2004_Init(&board_lcd_config);", board)
        self.assertIn("#else", board)
        self.assertIn("LCD2004_Init((const LCD2004Config *)0)", board)
        self.assertIn("return 0U;", board)
        self.assertIn("#if (LCD2004_PCF8574_MAPPING_VERIFIED > 1U)", header)
        self.assertIn("LCD2004_DEFAULT_ADDRESS", self.read("Core/Inc/lcd2004_driver.h"))

    def test_queue_capacity_and_one_event_per_render(self):
        header = self.read("Core/Inc/lcd_diagnostic.h")
        self.assertIn("#define LCD_DIAG_QUEUE_CAPACITY 16U", header)
        source = self.read("Core/Src/lcd_diagnostic.c")
        self.assertIn("queue_count", source)
        renderer = self.read("Core/Src/lcd_renderer.c")
        self.assertEqual(renderer.count("LCD_DiagnosticPopEvent(&incoming)"), 1)
        self.assertIn("#define LCD_RENDER_PERIOD_MS 200U", renderer)

    def test_i2c2_generated_configuration_and_irqs_exist(self):
        ioc = (FW / "STM32F405_USB_CDC.ioc").read_text(encoding="utf-8")
        self.assertIn("PB10.Signal=I2C2_SCL", ioc)
        self.assertIn("PB11.Signal=I2C2_SDA", ioc)
        self.assertIn("NVIC.I2C2_EV_IRQn=true", ioc)
        self.assertIn("NVIC.I2C2_ER_IRQn=true", ioc)
        irq = self.read("Core/Src/stm32f4xx_it.c")
        self.assertIn("HAL_I2C_EV_IRQHandler(&hi2c2)", irq)
        self.assertIn("HAL_I2C_ER_IRQHandler(&hi2c2)", irq)

    def test_lcd_observer_is_initialized_and_serviced_by_firmware_app(self):
        main = self.read("Core/Src/main.c")
        app = self.read("Core/Src/robot_firmware_app.c")
        i2c = main.index("MX_I2C2_Init();")
        app_init = main.index("RobotFirmwareApp_Init();")
        self.assertLess(i2c, app_init)

        init_start = app.index("void RobotFirmwareApp_Init(void)")
        service_start = app.index("void RobotFirmwareApp_Service(void)", init_start)
        init_body = app[init_start:service_start]
        self.assertIn("LCD_DiagnosticInit();", init_body)
        self.assertIn("LCDRenderer_Init();", init_body)
        self.assertIn("I2CAsyncTransport_Init(&hi2c2);", init_body)
        self.assertIn("(void)LCD2004_BoardInit();", init_body)
        self.assertLess(init_body.index("I2CAsyncTransport_Init(&hi2c2);"),
                        init_body.index("(void)LCD2004_BoardInit();"))

        service_end = app.index("\n}", service_start)
        service_body = app[service_start:service_end]
        self.assertIn("RobotControlScheduler_HasBackgroundBudget(", service_body)
        self.assertIn("I2CAsyncTransport_Service();", service_body)
        self.assertIn("LCD_ObserveSources();", service_body)
        self.assertIn("LCDRenderer_Service(HAL_GetTick());", service_body)
        self.assertIn("LCD2004_Service();", service_body)
        self.assertLess(service_body.index("RobotControlScheduler_HasBackgroundBudget("),
                        service_body.index("I2CAsyncTransport_Service();"))
        self.assertLess(service_body.index("I2CAsyncTransport_Service();"),
                        service_body.index("LCD2004_Service();"))
        self.assertIn('"MOTION: STANDBY"', self.read("Core/Src/lcd_renderer.c"))
        self.assertIn("LCD_DIAG_VALID_MOTION_STATE", app)
        self.assertIn("LCD_DIAG_EVENT_BENCH_CONTROL_ACCEPTED", app)
        self.assertIn("LCD_DIAG_EVENT_BENCH_CONTROL_REJECTED", self.read("Core/Src/lcd_renderer.c"))

        # The CubeMX entry point owns application lifecycle, not LCD internals.
        self.assertIn("RobotFirmwareApp_Init();", main)
        self.assertIn("RobotFirmwareApp_Service();", main)
        self.assertNotIn("LCD_DiagnosticInit();", main)

    def test_board_mapping_is_explicit_and_enabled(self):
        board = self.read("Core/Inc/lcd2004_board_config.h")
        self.assertIn("#define LCD2004_PCF8574_MAPPING_VERIFIED 1U", board)
        expected = {
            "RS_MASK": "0x01U",
            "RW_MASK": "0x02U",
            "EN_MASK": "0x04U",
            "BACKLIGHT_MASK": "0x08U",
            "D4_MASK": "0x10U",
            "D5_MASK": "0x20U",
            "D6_MASK": "0x40U",
            "D7_MASK": "0x80U",
            "BACKLIGHT_ON_LEVEL": "1U",
        }
        for key, value in expected.items():
            self.assertIn(f"#define LCD2004_PCF8574_{key}", board)
            self.assertRegex(board, rf"#define LCD2004_PCF8574_{key}\s+{value}")

    def test_timer_hal_matches_committed_tim2_configuration(self):
        hal_conf = self.read("Core/Inc/stm32f4xx_hal_conf.h")
        self.assertIn("#define HAL_TIM_MODULE_ENABLED", hal_conf)
        self.assertNotIn("/* #define HAL_TIM_MODULE_ENABLED */", hal_conf)

    def test_usb_declarations_are_present_and_untouched(self):
        header = self.read("USB_DEVICE/App/usbd_cdc_if.h")
        for prototype in ("CDC_Read(", "CDC_TxReady(", "CDC_TakeRxOverflow("):
            self.assertIn(prototype, header)


if __name__ == "__main__":
    unittest.main(verbosity=2)
