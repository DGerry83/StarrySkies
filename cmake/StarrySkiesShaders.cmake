function(starry_skies_compile_shader output_var source_name output_name profile symbol)
    set(entry_point main)
    if(ARGC GREATER 5)
        set(entry_point "${ARGV5}")
    endif()
    set(source_path "${CMAKE_SOURCE_DIR}/shaders/${source_name}")
    set(base_name "${output_name}")
    set(output_dir "${CMAKE_BINARY_DIR}/generated/shaders")
    set(cso_path "${output_dir}/${base_name}.cso")
    set(header_path "${output_dir}/${base_name}.fxc.h")

    add_custom_command(
        OUTPUT "${cso_path}" "${header_path}"
        COMMAND "${STARRYSKIES_FXC_EXECUTABLE}"
            /nologo /WX /O3
            /T "${profile}"
            /E "${entry_point}"
            /I "${CMAKE_SOURCE_DIR}/shaders"
            /Fo "${cso_path}"
            /Fh "${header_path}"
            /Vn "${symbol}"
            "${source_path}"
        DEPENDS
            "${source_path}"
            "${CMAKE_SOURCE_DIR}/shaders/ShaderLayout.hlsli"
            "${CMAKE_SOURCE_DIR}/shaders/StarMotion.pixel.hlsl"
            "${CMAKE_SOURCE_DIR}/shaders/SmoothLayout.hlsli"
        COMMENT "fxc ${profile} ${source_name}"
        VERBATIM
    )

    set(${output_var} "${cso_path};${header_path}" PARENT_SCOPE)
endfunction()
