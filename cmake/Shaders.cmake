# ekrixi_compile_shaders(<target> SHADER_DIR <dir> NAMESPACE <ns> FUNCTION <name>)
#
# Compiles every <dir>/{vs,fs,cs}_*.sc with bgfx's shaderc and embeds the result
# in <target> as C headers, written to
#   <build>/<profile>/<name>.sc.bin.h
# <dir>/varying.def.sc holds the shared varying/attribute declarations; any
# <dir>/*.sh file is available to shaders as an include.
#
# <build> here is <build>/generated/shaders/<target>. It also generates
# embedded_shaders.cpp there, which includes those headers and defines
# `const bgfx::EmbeddedShader* NAMESPACE::FUNCTION()` for render::Shader::load,
# so adding a shader needs no C++ edit. The shader table is rewritten only when the set of
# shaders changes.
# Requires find_package(bgfx) with the "tools" feature.
#
# Profiles: GLSL 430 (storage buffers, which the chunk shader pulls its
# vertices from), SPIR-V, Metal on Apple and D3D11 (SM 5.0) on Windows. There
# is no ESSL: the game needs desktop GL 4.3 at the least. bgfx_compile_shaders
# can't be used as its profile list is fixed at GLSL 120 and ESSL 300.
function(ekrixi_compile_shaders TARGET)
    cmake_parse_arguments(ARG "" "SHADER_DIR;NAMESPACE;FUNCTION" "" ${ARGN})
    foreach(arg SHADER_DIR NAMESPACE FUNCTION)
        if(NOT ARG_${arg})
            message(FATAL_ERROR "ekrixi_compile_shaders: ${arg} is required")
        endif()
    endforeach()
    if(NOT COMMAND _bgfx_shaderc_parse)
        message(FATAL_ERROR "bgfx shaderc helpers not found: install bgfx with the 'tools' feature")
    endif()

    # <shaderc profile>:<output dir>:<symbol suffix, as in embedded_shader.h>
    set(profiles "430:glsl:glsl" "spirv:spirv:spv")
    if(APPLE)
        set(platform OSX)
        list(APPEND profiles "metal:metal:mtl")
    elseif(WIN32)
        set(platform WINDOWS)
        list(APPEND profiles "s_5_0:dx11:dx11")
    else()
        set(platform LINUX)
    endif()

    file(GLOB includes CONFIGURE_DEPENDS ${ARG_SHADER_DIR}/*.sh)

    set(out_dir ${CMAKE_BINARY_DIR}/generated/shaders/${TARGET})
    set(binaries "")
    set(shader_names "")

    foreach(entry VERTEX:vs FRAGMENT:fs COMPUTE:cs)
        string(REPLACE ":" ";" entry ${entry})
        list(GET entry 0 type)
        list(GET entry 1 prefix)

        file(GLOB sources CONFIGURE_DEPENDS ${ARG_SHADER_DIR}/${prefix}_*.sc)

        foreach(source ${sources})
            get_filename_component(file_name ${source} NAME)
            get_filename_component(name ${source} NAME_WE)
            list(APPEND shader_names ${name})

            set(outputs "")
            set(commands "")
            foreach(profile_entry ${profiles})
                string(REPLACE ":" ";" profile_entry ${profile_entry})
                list(GET profile_entry 0 profile)
                list(GET profile_entry 1 profile_dir)
                list(GET profile_entry 2 profile_suffix)

                set(output ${out_dir}/${profile_dir}/${file_name}.bin.h)
                # SPIR-V is cross-platform: always built the Linux way.
                set(profile_platform ${platform})
                if(profile STREQUAL "spirv")
                    set(profile_platform LINUX)
                endif()
                _bgfx_shaderc_parse(
                    cli
                    BIN2C ${name}_${profile_suffix}
                    ${type} ${profile_platform} WERROR
                    "$<$<CONFIG:debug>:DEBUG>$<$<CONFIG:relwithdebinfo>:DEBUG>"
                    FILE ${source}
                    OUTPUT ${output}
                    PROFILE ${profile}
                    O "$<$<CONFIG:debug>:0>$<$<CONFIG:release>:3>$<$<CONFIG:relwithdebinfo>:3>$<$<CONFIG:minsizerel>:3>"
                    VARYINGDEF ${ARG_SHADER_DIR}/varying.def.sc
                    INCLUDES ${BGFX_SHADER_INCLUDE_PATH} ${ARG_SHADER_DIR}
                )
                list(APPEND outputs ${output})
                list(APPEND commands
                    COMMAND ${CMAKE_COMMAND} -E make_directory ${out_dir}/${profile_dir}
                    COMMAND bgfx::shaderc ${cli})
            endforeach()

            add_custom_command(
                OUTPUT ${outputs}
                ${commands}
                MAIN_DEPENDENCY ${source}
                DEPENDS ${ARG_SHADER_DIR}/varying.def.sc ${includes}
            )
            list(APPEND binaries ${outputs})
        endforeach()
    endforeach()

    ekrixi_generate_shader_table(${out_dir}/embedded_shaders.cpp
        ${ARG_NAMESPACE} ${ARG_FUNCTION} "${shader_names}")

    target_sources(${TARGET} PRIVATE ${binaries} ${out_dir}/embedded_shaders.cpp)
    target_include_directories(${TARGET} PRIVATE ${out_dir})
endfunction()

# Writes the source file that embeds every compiled shader in <names> (e.g.
# vs_chunk) and returns them from <ns>::<function>(). Mirrors bgfx's embedded_shader.h usage: glsl and spirv
# always; metal on Apple; dx11 on Windows.
function(ekrixi_generate_shader_table OUT_FILE NAMESPACE FUNCTION NAMES)
    set(includes "")
    set(entries "")
    foreach(profile glsl spirv)
        foreach(name ${NAMES})
            string(APPEND includes "#include \"${profile}/${name}.sc.bin.h\"\n")
        endforeach()
    endforeach()
    string(APPEND includes "#if BGFX_PLATFORM_SUPPORTS_METAL\n")
    foreach(name ${NAMES})
        string(APPEND includes "#include \"metal/${name}.sc.bin.h\"\n")
    endforeach()
    string(APPEND includes "#endif\n#if BX_PLATFORM_WINDOWS\n")
    foreach(name ${NAMES})
        string(APPEND includes "#include \"dx11/${name}.sc.bin.h\"\n")
    endforeach()
    string(APPEND includes "#else\n"
        "// bgfx also claims DXBC support on Linux (Wine), but we don't build it there.\n"
        "#undef BGFX_EMBEDDED_SHADER_DXBC\n"
        "#define BGFX_EMBEDDED_SHADER_DXBC(...)\n"
        "#endif\n"
        "// Nor ESSL: the game needs desktop GL.\n"
        "#undef BGFX_EMBEDDED_SHADER_ESSL\n"
        "#define BGFX_EMBEDDED_SHADER_ESSL(...)\n")

    foreach(name ${NAMES})
        string(APPEND entries "    BGFX_EMBEDDED_SHADER(${name}),\n")
    endforeach()

    list(LENGTH NAMES count)
    math(EXPR size "${count} + 1")

    file(CONFIGURE OUTPUT ${OUT_FILE} @ONLY NEWLINE_STYLE UNIX CONTENT
"// Generated by cmake/Shaders.cmake. Do not edit.
// NOLINTBEGIN
#include <array>

#include <bgfx/bgfx.h>
#include <bgfx/embedded_shader.h>
#include <bgfx/platform.h>

@includes@
namespace @NAMESPACE@
{

const bgfx::EmbeddedShader* @FUNCTION@();

const bgfx::EmbeddedShader* @FUNCTION@()
{
    static const std::array<bgfx::EmbeddedShader, @size@> kShaders = {{
@entries@        BGFX_EMBEDDED_SHADER_END()
    }};
    return kShaders.data();
}

} // namespace @NAMESPACE@
// NOLINTEND
")
endfunction()
