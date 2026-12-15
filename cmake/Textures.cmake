# ekrixi_compile_textures(<target> ASSET_DIR <dir>)
#
# Converts every <dir>/textures/**/*.png to a mipmapped KTX with bgfx's
# texturec, written to <build>/assets/textures/**/<name>.ktx (next to the
# executable, which is where AssetPaths resolves them at runtime). Textures are
# BC7-compressed, except those under textures/blocks/, which stay uncompressed
# RGBA8 so they stay crisp and can be stacked into one texture array.
# Requires find_package(bgfx) with the "tools" feature (provides bgfx_compile_texture).
function(ekrixi_compile_textures TARGET)
    cmake_parse_arguments(ARG "" "ASSET_DIR" "" ${ARGN})
    if(NOT ARG_ASSET_DIR)
        message(FATAL_ERROR "ekrixi_compile_textures: ASSET_DIR is required")
    endif()
    if(NOT COMMAND bgfx_compile_texture)
        message(FATAL_ERROR "bgfx_compile_texture not found: install bgfx with the 'tools' feature")
    endif()

    file(GLOB_RECURSE sources CONFIGURE_DEPENDS ${ARG_ASSET_DIR}/textures/*.png)
    set(outputs "")
    foreach(src ${sources})
        file(RELATIVE_PATH rel ${ARG_ASSET_DIR} ${src})
        string(REGEX REPLACE "\\.png$" ".ktx" rel ${rel})
        set(out ${CMAKE_BINARY_DIR}/assets/${rel})
        get_filename_component(out_dir ${out} DIRECTORY)
        file(MAKE_DIRECTORY ${out_dir})
        if(rel MATCHES "^textures/blocks/")
            bgfx_compile_texture(
                FILE ${src}
                OUTPUT ${out}
                FORMAT RGBA8
                MIPS
            )
        else()
            bgfx_compile_texture(
                FILE ${src}
                OUTPUT ${out}
                FORMAT BC7
                MIPS
                QUALITY highest
            )
        endif()
        list(APPEND outputs ${out})
    endforeach()

    if(outputs)
        add_custom_target(${TARGET}_textures DEPENDS ${outputs})
        add_dependencies(${TARGET} ${TARGET}_textures)
    endif()
endfunction()
