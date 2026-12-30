idf_component_register(
    SRCS
        "main.c"
        "bringup.c"
        "touchdeck.c"
        "defaults.c"
        "usb_actions.c"
        "config.c"
        "clock.c"
        "../components/waveshare_rgb_lcd_port.c"
    INCLUDE_DIRS
        "."
        "../components")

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


idf_build_get_property(build_components BUILD_COMPONENTS)
if("lvgl" IN_LIST build_components)
    idf_component_get_property(lvgl_lib lvgl COMPONENT_LIB)
elseif("lvgl__lvgl" IN_LIST build_components)
    idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
endif()

if(lvgl_lib)
    target_compile_options(${lvgl_lib} PRIVATE -Wno-format)
endif()
