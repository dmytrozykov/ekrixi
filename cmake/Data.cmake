# ekrixi_copy_data(<target> ASSET_DIR <dir>)
#
# Copies the data files the game reads at runtime, <dir>/blocks/*.json and
# everything under <dir>/ui/ (RmlUi documents, style sheets, fonts), to
# <build>/assets/ (next to the executable, like the cooked textures).
function(ekrixi_copy_data TARGET)
    cmake_parse_arguments(ARG "" "ASSET_DIR" "" ${ARGN})
    if(NOT ARG_ASSET_DIR)
        message(FATAL_ERROR "ekrixi_copy_data: ASSET_DIR is required")
    endif()

    file(GLOB_RECURSE sources CONFIGURE_DEPENDS
        ${ARG_ASSET_DIR}/blocks/*.json
        ${ARG_ASSET_DIR}/ui/*)
    set(outputs "")
    foreach(src ${sources})
        file(RELATIVE_PATH rel ${ARG_ASSET_DIR} ${src})
        set(out ${CMAKE_BINARY_DIR}/assets/${rel})
        add_custom_command(
            OUTPUT ${out}
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${src} ${out}
            DEPENDS ${src}
            VERBATIM
        )
        list(APPEND outputs ${out})
    endforeach()

    if(outputs)
        add_custom_target(${TARGET}_data DEPENDS ${outputs})
        add_dependencies(${TARGET} ${TARGET}_data)
    endif()
endfunction()
