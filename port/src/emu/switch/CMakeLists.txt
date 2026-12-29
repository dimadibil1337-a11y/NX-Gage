add_executable(EKA2L1-NX main.cpp dialogs.cpp startup_trace.c)
target_link_libraries(EKA2L1-NX PRIVATE common cpu drivers epoc epockern epocloader epocpkg epocservs lunasvg sqlite3 yaml-cpp)
set_target_properties(EKA2L1-NX PROPERTIES OUTPUT_NAME EKA2L1-NX)
set(NX_ROMFS "${CMAKE_CURRENT_BINARY_DIR}/romfs")
file(MAKE_DIRECTORY "${NX_ROMFS}/resources/upscale" "${NX_ROMFS}/patch" "${NX_ROMFS}/compat")
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/../drivers/resources/gles/" DESTINATION "${NX_ROMFS}/resources")
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/../drivers/resources/defaultbank.sf2" "${CMAKE_CURRENT_SOURCE_DIR}/../drivers/resources/defaultbank.hsb" DESTINATION "${NX_ROMFS}/resources")
file(GLOB NX_UPSCALE "${CMAKE_CURRENT_SOURCE_DIR}/../drivers/resources/upscale/*.frag")
file(COPY ${NX_UPSCALE} DESTINATION "${NX_ROMFS}/resources/upscale")
file(GLOB NX_PATCHES "${CMAKE_CURRENT_SOURCE_DIR}/../../patch/*/group/*.map" "${CMAKE_CURRENT_SOURCE_DIR}/../../patch/*/group/*.dll")
file(COPY ${NX_PATCHES} DESTINATION "${NX_ROMFS}/patch")
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/../../../miscs/compat/" DESTINATION "${NX_ROMFS}/compat")
add_custom_command(TARGET EKA2L1-NX POST_BUILD
    COMMAND ${NX_NACPTOOL_EXE} --create "NX Gage" "EKA2L1 contributors" "0.0.16" ${CMAKE_CURRENT_BINARY_DIR}/EKA2L1-NX.nacp
    COMMAND ${NX_ELF2NRO_EXE} $<TARGET_FILE:EKA2L1-NX> ${CMAKE_CURRENT_BINARY_DIR}/EKA2L1-NX.nro --nacp=${CMAKE_CURRENT_BINARY_DIR}/EKA2L1-NX.nacp --icon=${CMAKE_CURRENT_SOURCE_DIR}/nx_gage_icon.jpg --romfsdir=${NX_ROMFS}
    VERBATIM)
