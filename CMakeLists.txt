cmake_minimum_required(VERSION 3.21.1)

project(MediaTranscode LANGUAGES CXX)

# Runtime library selection belongs to the deployment environment.
set(CMAKE_SKIP_RPATH TRUE)

find_package(Threads REQUIRED)

set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
# Preserve compiler-provided depfiles for GCC incremental header rebuilds.
if(MSVC)
    set(CMAKE_DEPFILE_FLAGS_CXX "")
    set(CMAKE_CXX_DEPFILE_FORMAT "")
endif()
set(CMAKE_CXX_SCANDEP_SOURCE "")

set(TARGET_CORE "media_transcode_core")
set(TARGET_REALTIME_APPLICATION "media_transcode_realtime_application")
set(TARGET_BETA "media_transcode_beta")
set(TARGET_LOCAL_VIDEO_CLI "media_transcode_local_video_cli")
set(TARGET_REALTIME_VIDEO_CLI "media_transcode_realtime_video_cli")
set(THIRD_PARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/3rds")

option(MEDIA_TRANSCODE_BUILD_GRAPH_TOOLS "Build graph command line tools" ON)
if(POLICY CMP0141)
    cmake_policy(SET CMP0141 NEW)
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<IF:$<AND:$<C_COMPILER_ID:MSVC>,$<CXX_COMPILER_ID:MSVC>>,$<$<CONFIG:Debug,RelWithDebInfo>:EditAndContinue>,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>")
endif()

# Keep optimized MSVC Release binaries diagnosable with matching symbols.
if(MSVC)
    add_compile_options("$<$<CONFIG:Release>:/Z7>")
endif()

set(MEDIA_TRANSCODE_GRAPH_DIAGNOSTICS_SOURCES
    src/internal/graph/diagnostics/MediaGraphDiagnostics.cpp
    src/internal/graph/diagnostics/MediaGraphDiagnostics.h
)

set(MEDIA_TRANSCODE_GRAPH_PLANNER_SOURCES
    src/internal/graph/planner/MediaEncoderRateControlPlanner.cpp
    src/internal/graph/planner/MediaEncoderRateControlPlanner.h
    src/internal/graph/planner/MediaPipelineAudioSourceProbe.cpp
    src/internal/graph/planner/MediaPipelineAudioSourceProbe.h
    src/internal/graph/planner/MediaPipelineCapabilityScanner.cpp
    src/internal/graph/planner/MediaPipelineCapabilityScanner.h
    src/internal/graph/planner/capability/MediaHardwareCapabilityProbe.cpp
    src/internal/graph/planner/capability/MediaHardwareCapabilityProbe.h
    src/internal/graph/planner/capability/MediaInputCapabilityProbe.cpp
    src/internal/graph/planner/capability/MediaInputCapabilityProbe.h
    src/internal/graph/planner/capability/MediaVideoCapabilityScanner.h
    src/internal/graph/planner/MediaPipelinePlanner.cpp
    src/internal/graph/planner/MediaPipelinePlanner.h
    src/internal/graph/planner/MediaPipelineScorer.cpp
    src/internal/graph/planner/MediaPipelineScorer.h
)

file(GLOB_RECURSE MEDIA_TRANSCODE_GRAPH_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/internal/graph/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/internal/graph/*.h"
)
list(FILTER MEDIA_TRANSCODE_GRAPH_SOURCES EXCLUDE REGEX ".*/src/internal/graph/diagnostics/MediaGraphDiagnostics\\.(cpp|h)$")
list(FILTER MEDIA_TRANSCODE_GRAPH_SOURCES EXCLUDE REGEX ".*/src/internal/graph/planner/MediaPipeline.*\\.(cpp|h)$")
if(WIN32)
    list(FILTER MEDIA_TRANSCODE_GRAPH_SOURCES EXCLUDE REGEX ".*/MediaRgaCanvasAdapter\\.cpp$")
else()
    list(FILTER MEDIA_TRANSCODE_GRAPH_SOURCES EXCLUDE REGEX ".*/MediaCudaCanvasAdapter\\.cpp$")
    find_path(MEDIA_RGA_INCLUDE_DIR im2d.h PATH_SUFFIXES rga)
    find_library(MEDIA_RGA_LIBRARY NAMES rga)
    if(NOT MEDIA_RGA_INCLUDE_DIR OR NOT MEDIA_RGA_LIBRARY)
        list(FILTER MEDIA_TRANSCODE_GRAPH_SOURCES EXCLUDE REGEX ".*/MediaRgaCanvasAdapter\\.cpp$")
    endif()
endif()
list(APPEND MEDIA_TRANSCODE_GRAPH_SOURCES ${MEDIA_TRANSCODE_GRAPH_DIAGNOSTICS_SOURCES})
list(APPEND MEDIA_TRANSCODE_GRAPH_SOURCES ${MEDIA_TRANSCODE_GRAPH_PLANNER_SOURCES})
list(REMOVE_DUPLICATES MEDIA_TRANSCODE_GRAPH_SOURCES)
list(SORT MEDIA_TRANSCODE_GRAPH_SOURCES)

add_library(${TARGET_CORE} STATIC
    ${MEDIA_TRANSCODE_GRAPH_SOURCES}
    include/media_transcode/Result.h
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    ${MEDIA_TRANSCODE_GRAPH_SOURCES}
    include/media_transcode/Result.h
)

add_library(MediaTranscode::core ALIAS ${TARGET_CORE})

target_include_directories(${TARGET_CORE}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(${TARGET_CORE} PUBLIC cxx_std_20)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(ALSA QUIET)
    if(ALSA_FOUND)
        set_source_files_properties(src/internal/graph/runtime/capture/AlsaCapturePcm.cpp
            PROPERTIES COMPILE_DEFINITIONS MT_HAVE_ALSA_CAPTURE=1)
        target_link_libraries(${TARGET_CORE} PRIVATE ALSA::ALSA)
    endif()
endif()
if(NOT WIN32 AND MEDIA_RGA_INCLUDE_DIR AND MEDIA_RGA_LIBRARY)
    target_compile_definitions(${TARGET_CORE} PRIVATE MT_HAVE_RGA_CANVAS=1)
    target_include_directories(${TARGET_CORE} PRIVATE ${MEDIA_RGA_INCLUDE_DIR})
    target_link_libraries(${TARGET_CORE} PRIVATE ${MEDIA_RGA_LIBRARY})
endif()

if(MSVC)
    target_compile_options(${TARGET_CORE} PRIVATE /utf-8 /EHsc)
endif()

add_library(thirdparty_spdlog INTERFACE)
target_include_directories(thirdparty_spdlog INTERFACE
    "${THIRD_PARTY_DIR}/include"
)

add_library(thirdparty_ffmpeg INTERFACE)

if(WIN32)
    set(FFMPEG_ROOT "${THIRD_PARTY_DIR}/ffmpeg")

    target_include_directories(thirdparty_ffmpeg INTERFACE
        "${FFMPEG_ROOT}/include"
    )

    target_link_directories(thirdparty_ffmpeg INTERFACE
        "$<$<CONFIG:Debug>:${FFMPEG_ROOT}/debug/lib>"
        "$<$<NOT:$<CONFIG:Debug>>:${FFMPEG_ROOT}/lib>"
    )

    target_link_libraries(thirdparty_ffmpeg INTERFACE
        avfilter
        avcodec
        avformat
        avutil
        swscale
        swresample
    )
elseif(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
    find_package(PkgConfig REQUIRED)
    if(DEFINED ENV{PKG_CONFIG_PATH})
        set(ffmpeg_pkg_config_path_was_defined TRUE)
    else()
        set(ffmpeg_pkg_config_path_was_defined FALSE)
    endif()
    if(DEFINED ENV{PKG_CONFIG_LIBDIR})
        set(ffmpeg_pkg_config_libdir_was_defined TRUE)
    else()
        set(ffmpeg_pkg_config_libdir_was_defined FALSE)
    endif()
    set(ffmpeg_original_pkg_config_path "$ENV{PKG_CONFIG_PATH}")
    set(ffmpeg_original_pkg_config_libdir "$ENV{PKG_CONFIG_LIBDIR}")
    include(cmake/MediaTranscodeFFmpegDiscovery.cmake)
    media_transcode_select_runtime_ffmpeg_pkg_config(FFMPEG_PKG_CONFIG_DIR)

    pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
        libavfilter
        libavcodec
        libavformat
        libavutil
        libswscale
        libswresample
    )
    if(ffmpeg_pkg_config_path_was_defined)
        set(ENV{PKG_CONFIG_PATH} "${ffmpeg_original_pkg_config_path}")
    else()
        unset(ENV{PKG_CONFIG_PATH})
    endif()
    if(ffmpeg_pkg_config_libdir_was_defined)
        set(ENV{PKG_CONFIG_LIBDIR} "${ffmpeg_original_pkg_config_libdir}")
    else()
        unset(ENV{PKG_CONFIG_LIBDIR})
    endif()
    unset(ffmpeg_pkg_config_path_was_defined)
    unset(ffmpeg_pkg_config_libdir_was_defined)
    unset(ffmpeg_original_pkg_config_path)
    unset(ffmpeg_original_pkg_config_libdir)

    target_link_libraries(thirdparty_ffmpeg INTERFACE
        PkgConfig::FFMPEG
    )
else()
    find_package(PkgConfig REQUIRED)

    pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
        libavfilter
        libavcodec
        libavformat
        libavutil
        libswscale
        libswresample
    )

    target_link_libraries(thirdparty_ffmpeg INTERFACE
        PkgConfig::FFMPEG
    )
endif()

target_link_libraries(${TARGET_CORE}
    PUBLIC
        thirdparty_ffmpeg
        Threads::Threads
    PRIVATE
        thirdparty_spdlog
        ${CMAKE_DL_LIBS}
)

if(WIN32)
    target_link_libraries(${TARGET_CORE} PUBLIC ws2_32 avrt)
endif()

add_library(${TARGET_REALTIME_APPLICATION} STATIC
    src/application/realtime/MediaRealtimePresentationRun.cpp
    src/application/realtime/MediaRealtimeCompositionDecoderContract.cpp
    src/application/realtime/MediaRealtimeCompositionInputPreparer.cpp
    src/application/realtime/MediaRealtimeCompositionPreparationState.cpp
    src/application/realtime/MediaRealtimeCompositionPreparer.cpp
    src/application/realtime/MediaRealtimeCompositionSourcePreparer.cpp
    src/application/realtime/MediaRealtimeOutputControl.cpp
    src/application/realtime/MediaRealtimeOutputPreparer.cpp
    src/application/realtime/MediaRealtimeOutputRunController.cpp
    src/application/realtime/MediaRealtimeEncodingGroupRegistry.cpp
    src/application/realtime/MediaRealtimeSegmentFactory.cpp
    src/application/realtime/MediaRealtimeVideoRunController.cpp
    src/application/realtime/MediaRealtimeVideoRunController.h
)
add_library(MediaTranscode::realtime_application ALIAS
    ${TARGET_REALTIME_APPLICATION}
)
target_include_directories(${TARGET_REALTIME_APPLICATION} PRIVATE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)
target_compile_features(${TARGET_REALTIME_APPLICATION} PUBLIC cxx_std_20)
target_link_libraries(${TARGET_REALTIME_APPLICATION} PUBLIC
    MediaTranscode::core
)
if(MSVC)
    target_compile_options(${TARGET_REALTIME_APPLICATION} PRIVATE /utf-8 /EHsc)
endif()

add_library(${TARGET_BETA} STATIC
    src/media_transcode_beta/MediaHdmiInventory.cpp
    src/media_transcode_beta/MediaRealtimeBetaApi.cpp
    src/media_transcode_beta/MediaRealtimeBetaFixedProfile.cpp
    src/media_transcode_beta/MediaRealtimeBetaOwnedConfig.cpp
    src/media_transcode_beta/MediaRealtimeBetaRequestMapper.cpp
    src/media_transcode_beta/MediaRealtimeBetaSession.cpp
    src/media_transcode_beta/MediaRealtimeBetaSnapshotProjector.cpp
    src/media_transcode_beta/MediaRealtimeBetaTemporaryDescription.cpp
)
add_library(MediaTranscode::beta ALIAS ${TARGET_BETA})
target_include_directories(${TARGET_BETA}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_features(${TARGET_BETA} PUBLIC cxx_std_20)
target_link_libraries(${TARGET_BETA} PUBLIC
    MediaTranscode::realtime_application
)
if(MSVC)
    target_compile_options(${TARGET_BETA} PRIVATE /utf-8 /EHsc)
endif()

function(media_transcode_configure_app target_name linked_target)
    target_link_libraries(${target_name} PRIVATE ${linked_target})
    target_compile_features(${target_name} PRIVATE cxx_std_20)
    target_include_directories(${target_name} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /utf-8 /EHsc)
        target_link_options(${target_name} PRIVATE "$<$<CONFIG:Debug,RelWithDebInfo>:/DEBUG>")
        target_link_options(${target_name} PRIVATE
            "$<$<CONFIG:Release>:/DEBUG:FULL>"
            "$<$<CONFIG:Release>:/OPT:REF>"
            "$<$<CONFIG:Release>:/OPT:ICF>"
        )
    endif()
endfunction()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    pkg_check_modules(MT_DRM QUIET IMPORTED_TARGET libdrm)
    if(TARGET PkgConfig::MT_DRM)
        add_library(media_transcode_drm STATIC
            src/internal/display/drm/DrmConnectorSnapshot.cpp
            src/internal/display/drm/DrmObjectProperties.cpp
            src/internal/display/drm/DrmPrimeFramebuffer.cpp
            src/internal/display/drm/DrmPlaneCommit.cpp
            src/internal/display/drm/DrmScanoutPlanner.cpp
            src/internal/display/drm/DrmScanoutLease.cpp
            src/internal/display/drm/DrmPortLease.cpp)
        target_compile_features(media_transcode_drm PUBLIC cxx_std_20)
        target_include_directories(media_transcode_drm PUBLIC
            "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/include")
        target_link_libraries(media_transcode_drm PUBLIC PkgConfig::MT_DRM thirdparty_ffmpeg)
        target_compile_definitions(${TARGET_CORE} PRIVATE MT_HAVE_DRM_PRESENTATION=1)
        target_sources(${TARGET_CORE} PRIVATE
            src/internal/display/drm/DrmFramePresenter.cpp
            src/internal/display/drm/DrmPresentationTarget.cpp)
        target_link_libraries(${TARGET_CORE} PRIVATE media_transcode_drm)
        target_link_libraries(${TARGET_BETA} PRIVATE media_transcode_drm)
        target_compile_definitions(${TARGET_BETA} PRIVATE MT_HAVE_DRM_PRESENTATION=1)
    else()
        message(STATUS "HDMI DRM backend unavailable: libdrm development package missing")
    endif()
endif()

if(WIN32)
    add_library(media_transcode_windows_display STATIC
        src/internal/display/windows/D3D11Nv12Renderer.cpp
        src/internal/display/windows/WindowsSwapChain.cpp
        src/internal/display/windows/WindowsPresentationWindow.cpp
        src/internal/display/windows/WindowsConnectorSnapshot.cpp
        src/internal/display/windows/D3D11PresentationDevice.cpp)
    find_program(MT_FXC_EXECUTABLE NAMES fxc REQUIRED)
    set(mt_shader "${CMAKE_CURRENT_SOURCE_DIR}/src/internal/display/windows/Nv12Presentation.hlsl")
    foreach(stage IN ITEMS vertex pixel)
        if(stage STREQUAL "vertex")
            set(profile vs_4_0)
        else()
            set(profile ps_4_0)
        endif()
        set(header "${CMAKE_CURRENT_BINARY_DIR}/Nv12Presentation_${stage}.h")
        add_custom_command(OUTPUT "${header}"
            COMMAND "${MT_FXC_EXECUTABLE}" /nologo /WX /T ${profile} /E ${stage}Main
                /Vn mt_nv12_${stage} /Fh "${header}" "${mt_shader}"
            DEPENDS "${mt_shader}" VERBATIM)
        target_sources(media_transcode_windows_display PRIVATE "${header}")
    endforeach()
    target_include_directories(media_transcode_windows_display PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_features(media_transcode_windows_display PUBLIC cxx_std_20)
    target_include_directories(media_transcode_windows_display PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/include"
        PRIVATE "${THIRD_PARTY_DIR}/include")
    target_compile_definitions(media_transcode_windows_display PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(media_transcode_windows_display PUBLIC user32 d3d11 dxgi)
    target_sources(${TARGET_CORE} PRIVATE
        src/internal/display/windows/CudaD3D11Textures.cpp
        src/internal/display/windows/WindowsPresentationTarget.cpp
        src/internal/display/windows/WindowsPortLease.cpp)
    target_link_libraries(${TARGET_CORE} PRIVATE media_transcode_windows_display)
    target_link_libraries(${TARGET_BETA} PRIVATE media_transcode_windows_display)
endif()

if(MEDIA_TRANSCODE_BUILD_GRAPH_TOOLS)
    if(TARGET media_transcode_windows_display)
        add_executable(media_transcode_hdmi_devices tools/hdmi_devices/main.cpp)
        target_link_libraries(media_transcode_hdmi_devices PRIVATE MediaTranscode::core media_transcode_windows_display)
    elseif(TARGET media_transcode_drm)
        add_executable(media_transcode_hdmi_devices tools/hdmi_devices/main.cpp)
        target_link_libraries(media_transcode_hdmi_devices PRIVATE media_transcode_drm)
    endif()
    add_executable(${TARGET_LOCAL_VIDEO_CLI}
        tools/local_video_cli/main.cpp
    )
    media_transcode_configure_app(${TARGET_LOCAL_VIDEO_CLI} MediaTranscode::core)

    add_executable(${TARGET_REALTIME_VIDEO_CLI}
        tools/realtime_video_cli/main.cpp
        tools/realtime_video_cli/RealtimeStopSignal.cpp
    )
    media_transcode_configure_app(
        ${TARGET_REALTIME_VIDEO_CLI}
        MediaTranscode::realtime_application
    )
endif()
