"""Create a build-only TouchDeck project from the pinned Waveshare demo."""
import argparse
from pathlib import Path
import shutil
import subprocess

REVISION = "77252e5ebd2f1ff9b06e22d8693903c960652669"
DEMO = Path("examples/ESP-IDF/09_lvgl_v9_demo")


# Packs fonts/*.ttf into the "icons" flash partition at build time (see partitions.csv, bringup.c).

ICON_PARTITION_CMAKE = """
# The icon fonts are kept as TrueType in their own flash partition and drawn at any size by LVGL's
# TinyTTF (see icon_font() in bringup.c); they are read from flash, so they take no PSRAM.
idf_build_get_property(python PYTHON)
set(icons_bin "${CMAKE_BINARY_DIR}/icons.bin")
add_custom_command(OUTPUT "${icons_bin}"
    COMMAND "${python}" "${CMAKE_CURRENT_SOURCE_DIR}/pack_icons.py" "${CMAKE_CURRENT_SOURCE_DIR}/fonts/mdi.ttf"
            "${CMAKE_CURRENT_SOURCE_DIR}/fonts/simple-icons.ttf" "${icons_bin}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/pack_icons.py" "${CMAKE_CURRENT_SOURCE_DIR}/fonts/mdi.ttf"
            "${CMAKE_CURRENT_SOURCE_DIR}/fonts/simple-icons.ttf")
add_custom_target(icon_fonts ALL DEPENDS "${icons_bin}")
esptool_py_flash_to_partition(flash "icons" "${icons_bin}")
"""


def replace_once(file, old, new):
    content = file.read_text()
    if content.count(old) != 1:
        raise ValueError(f"Unexpected contents in {file}")
    file.write_text(content.replace(old, new, 1))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("waveshare", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    revision = subprocess.check_output(
        ["git", "-C", str(args.waveshare), "rev-parse", "HEAD"], text=True
    ).strip()
    if revision != REVISION:
        parser.error(f"Waveshare checkout must be at {REVISION}")
    if args.destination.exists():
        parser.error("Destination already exists. Choose a new directory.")
    demo = args.waveshare / DEMO
    if not (demo / "main/main.c").is_file():
        parser.error(f"Missing {demo}. Include it in the upstream checkout.")
    shutil.copytree(demo, args.destination)
    sdkconfig = args.destination / "sdkconfig.defaults"
    with sdkconfig.open("a") as config:
        config.write("\nCONFIG_ESPTOOLPY_FLASHSIZE_16MB=y\nCONFIG_TINYUSB_HID_COUNT=1\nCONFIG_TINYUSB_CDC_ENABLED=y\nCONFIG_TINYUSB_CDC_COUNT=1\n"
                     # Icon fonts are TrueType in the "icons" partition, drawn by TinyTTF.
                     "CONFIG_LV_USE_TINY_TTF=y\n"
                     "CONFIG_LCD_RGB_ISR_IRAM_SAFE=y\nCONFIG_LCD_RGB_RESTART_IN_VSYNC=y\n"
                     "CONFIG_PARTITION_TABLE_CUSTOM=y\nCONFIG_PARTITION_TABLE_CUSTOM_FILENAME=\"partitions.csv\"\n")
    main_dir = args.destination / "main"
    source = Path(__file__).resolve().parent
    shutil.copy2(source / "partitions.csv", args.destination / "partitions.csv")
    for name in ("bringup.c", "touchdeck.c", "touchdeck.h", "defaults.c", "usb_actions.c", "usb_actions.h",
                 "config.c", "config.h", "clock.c", "clock.h", "pack_icons.py",
                 "td_icons_LICENSE.txt"):
        shutil.copy2(source / name, main_dir / name)
    shutil.copytree(source / "fonts", main_dir / "fonts")
    with (main_dir / "idf_component.yml").open("a") as manifest:
        manifest.write('\n  espressif/esp_tinyusb:\n    version: "^2.0.0"\n')
    replace_once(main_dir / "main.c", '#include "lv_demos.h"',
                 "void touchdeck_bringup(void);")
    # Navigation and settings callbacks commit NVS from the LVGL task.
    replace_once(main_dir / "main.c", "adapter_config.stack_in_psram = true;",
                 "adapter_config.stack_in_psram = false;")
    replace_once(main_dir / "main.c", "lv_demo_widgets();", "touchdeck_bringup();")
    replace_once(main_dir / "main.c", "Starting LVGL widgets demo", "Starting TouchDeck")
    replace_once(main_dir / "CMakeLists.txt", '        "main.c"',
                 '        "main.c"\n        "bringup.c"\n        "touchdeck.c"\n        "defaults.c"\n        "usb_actions.c"\n        "config.c"\n        "clock.c"')
    with (main_dir / "CMakeLists.txt").open("a") as cmake:
        cmake.write(ICON_PARTITION_CMAKE)
    port = args.destination / "components"
    replace_once(port / "waveshare_rgb_lcd_port.h",
                 "esp_err_t waveshare_rgb_lcd_backlight_on(void);",
                 "esp_err_t waveshare_rgb_lcd_backlight_on(void);\nesp_err_t waveshare_rgb_lcd_backlight_off(void);")
    replace_once(port / "waveshare_rgb_lcd_port.c",
                 "esp_err_t waveshare_rgb_lcd_backlight_on(void)",
                 "esp_err_t waveshare_rgb_lcd_backlight_off(void)\n"
                 "{\n    /* Clear DISP (EXIO2), preserving reset and chip-select lines. */\n"
                 "    return ch422g_write(0x38, 0x1A);\n}\n\n"
                 "esp_err_t waveshare_rgb_lcd_backlight_on(void)")
    replace_once(args.destination / "components/waveshare_rgb_lcd_port.h",
                 "#define EXAMPLE_USE_1024_600_LCD    0",
                 "#define EXAMPLE_USE_1024_600_LCD    1")
    # 21 MHz gives about 24 frames per second, which shimmers; 30 MHz gives about 34.
    replace_once(port / "waveshare_rgb_lcd_port.h",
                 "#define EXAMPLE_LCD_PIXEL_CLOCK_HZ  (21 * 1000 * 1000)",
                 "#define EXAMPLE_LCD_PIXEL_CLOCK_HZ  (30 * 1000 * 1000)")
    replace_once(port / "waveshare_rgb_lcd_port.h",
                 "#define EXAMPLE_RGB_BOUNCE_LINES    10",
                 "#define EXAMPLE_RGB_BOUNCE_LINES    20")


if __name__ == "__main__":
    main()
