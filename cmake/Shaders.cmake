# ekrixi_compile_shaders(<target> SHADER_DIR <dir>)
#
# Compiles every <dir>/{vs,fs,cs}_*.sc with bgfx's shaderc and embeds the result
# in <target> as C headers, written to
#   <build>/generated/shaders/<profile>/<name>.sc.bin.h
# <dir>/varying.def.sc holds the shared varying/attribute declarations.
# Requires find_package(bgfx) with the "tools" feature (provides bgfx_compile_shaders).
function(ekrixi_compile_shaders TARGET)
    cmake_parse_arguments(ARG "" "SHADER_DIR" "" ${ARGN})
    if(NOT ARG_SHADER_DIR)
        message(FATAL_ERROR "ekrixi_compile_shaders: SHADER_DIR is required")
    endif()
    if(NOT COMMAND bgfx_compile_shaders)
        message(FATAL_ERROR "bgfx_compile_shaders not found: install bgfx with the 'tools' feature")
    endif()

    set(out_dir ${CMAKE_BINARY_DIR}/generated/shaders)
    set(binaries "")

    foreach(entry VERTEX:vs FRAGMENT:fs COMPUTE:cs)
        string(REPLACE ":" ";" entry ${entry})
        list(GET entry 0 type)
        list(GET entry 1 prefix)

        file(GLOB sources CONFIGURE_DEPENDS ${ARG_SHADER_DIR}/${prefix}_*.sc)
        if(NOT sources)
            continue()
        endif()

        bgfx_compile_shaders(
            TYPE ${type}
            SHADERS ${sources}
            VARYING_DEF ${ARG_SHADER_DIR}/varying.def.sc
            OUTPUT_DIR ${out_dir}
            OUT_FILES_VAR out_files
            AS_HEADERS
        )
        list(APPEND binaries ${out_files})
    endforeach()

    target_sources(${TARGET} PRIVATE ${binaries})
    target_include_directories(${TARGET} PRIVATE ${out_dir})
endfunction()
