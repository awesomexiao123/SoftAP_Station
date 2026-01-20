# CMakeLists.txt for Hand Detection Component
#
# This component wraps the ESPDet hand detection model and provides
# a C++ interface for detecting hands in images.

# Get ESP-DL component directory for utilities
idf_build_get_property(component_targets __COMPONENT_TARGETS)
if("___idf_espressif__esp-dl" IN_LIST component_targets)
    idf_component_get_property(espdl_dir espressif__esp-dl COMPONENT_DIR)
elseif("___idf_esp-dl" IN_LIST component_targets)
    idf_component_get_property(espdl_dir esp-dl COMPONENT_DIR)
endif()

set(cmake_dir ${espdl_dir}/fbs_loader/cmake)
include(${cmake_dir}/utilities.cmake)

# Component source files
set(src_dirs .)
set(include_dirs .)
set(requires esp-dl)

# Packed model output path
set(packed_model ${BUILD_DIR}/espdl_models/hand_detect.espdl)

# Register component
idf_component_register(
    SRC_DIRS ${src_dirs}
    INCLUDE_DIRS ${include_dirs}
    REQUIRES ${requires}
)

# Model packaging (if not loading from SD card)
if(NOT CONFIG_HAND_DETECT_MODEL_IN_SDCARD)
    # Select model directory based on target
    if(IDF_TARGET STREQUAL "esp32s3")
        set(models_dir ${COMPONENT_DIR}/models/s3)
    elseif(IDF_TARGET STREQUAL "esp32p4")
        set(models_dir ${COMPONENT_DIR}/models/p4)
    endif()

    # Create output directory
    file(MAKE_DIRECTORY ${BUILD_DIR}/espdl_models)

    # Collect models to pack
    set(models)
    if(CONFIG_FLASH_ESPDET_PICO_224_224_HAND)
        list(APPEND models ${models_dir}/espdet_pico_224_224_hand.espdl)
    endif()

    # Pack models into single file
    set(pack_model_exe ${espdl_dir}/fbs_loader/pack_espdl_models.py)
    add_custom_command(
        OUTPUT ${packed_model}
        COMMENT "Packing hand detection model..."
        COMMAND python ${pack_model_exe} --model_path ${models} --out_file ${packed_model}
        DEPENDS ${models}
        VERBATIM
    )

    # Embed in RODATA section
    if(CONFIG_HAND_DETECT_MODEL_IN_FLASH_RODATA)
        target_add_aligned_binary_data(${COMPONENT_LIB} ${packed_model} BINARY)
    endif()

    # Flash to partition
    if(CONFIG_HAND_DETECT_MODEL_IN_FLASH_PARTITION)
        add_custom_target(HAND_DETECT_MODEL ALL DEPENDS ${packed_model})
        add_dependencies(flash HAND_DETECT_MODEL)
        esptool_py_flash_to_partition(flash "hand_det" ${packed_model})
    endif()
endif()
