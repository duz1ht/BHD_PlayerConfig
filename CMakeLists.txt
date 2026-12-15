cmake_minimum_required(VERSION 3.15)
project(BHD_QoL_WinMM LANGUAGES CXX)

add_library(winmm SHARED src/winmm_proxy.cpp src/bhd_patches.cpp src/game_window.cpp
    src/cursor_clip.cpp src/cursor_visibility.cpp
    src/borderless_fullscreen.cpp src/borderless_gamma.cpp
    src/raw_input.cpp src/raw_input_math.cpp src/high_frequency_menu_cursor.cpp src/mouse_scaling_fix.cpp src/mousescale_fix.cpp src/camera_fov.cpp src/camera_fov_math.cpp
    src/high_frequency_camera.cpp src/high_frequency_camera_math.cpp
    src/camera_position.cpp src/camera_position_math.cpp
    src/high_frequency_viewmodel.cpp src/high_frequency_viewmodel_math.cpp
    src/remote_player_interpolation.cpp src/bandwidth_saving_policy.cpp
    src/animation_blend_fix.cpp src/audio_volume_fix.cpp src/particle_vertex_write_fix.cpp src/particle_depth_sort.cpp src/particle_batching.cpp src/particle_buffer_upload.cpp
    src/allow_high_resolution_fonts.cpp src/fnt_layout.cpp src/hud_aspect_ratio.cpp src/aimpoint.cpp src/aimpoint_config.cpp
    src/pixel_perfect_crosshair.cpp src/pixel_perfect_crosshair_math.cpp
    src/radar_psp_labels.cpp src/radar_viewport_fix.cpp src/friendly_tags_crosshair_fade.cpp src/model_detail.cpp
    src/winmm.def)
target_compile_features(winmm PRIVATE cxx_std_17)

if(NOT WIN32)
    message(FATAL_ERROR "winmm.dll must be cross-compiled for Windows, for example with a MinGW toolchain.")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "winmm.dll must be built for x86 (32-bit), matching dfbhd.exe.")
endif()

set_target_properties(winmm PROPERTIES
    OUTPUT_NAME "winmm"
    ARCHIVE_OUTPUT_NAME "BHD_QoL_winmm"
    PREFIX ""
)

target_compile_definitions(winmm PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(winmm PRIVATE shlwapi)

add_executable(bhd_player_config WIN32
    src/player_config.cpp
    src/server_settings_page.cpp
    src/name_editor.cpp
    src/crosshair_editor.cpp
    src/aimpoint_editor.cpp
    src/editor_preview.cpp
    src/aimpoint_config.cpp
    src/crosshair_presets.cpp
    src/crosshair_tga.cpp
    src/pff_archive.cpp
    src/player_config.rc)
target_compile_features(bhd_player_config PRIVATE cxx_std_17)
target_compile_definitions(bhd_player_config PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(bhd_player_config PRIVATE comctl32 shlwapi gdiplus msimg32 comdlg32)
set_target_properties(bhd_player_config PROPERTIES OUTPUT_NAME "BHD Player Config")

# Multi-configuration generators place binaries in Release/Debug subfolders.
# Keep the default configuration beside the executable in every generator.
file(GENERATE
    OUTPUT "$<TARGET_FILE_DIR:bhd_player_config>/bhd_player_config.ini"
    INPUT "${CMAKE_CURRENT_SOURCE_DIR}/bhd_player_config.ini")

include(CTest)
if(BUILD_TESTING)
    add_executable(server_settings_page_test tests/server_settings_page_test.cpp src/server_settings_page.cpp)
    target_include_directories(server_settings_page_test PRIVATE src)
    target_compile_features(server_settings_page_test PRIVATE cxx_std_17)
    target_compile_definitions(server_settings_page_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
    target_link_libraries(server_settings_page_test PRIVATE comctl32)
    add_test(NAME server_settings_page COMMAND server_settings_page_test)

    add_executable(bandwidth_saving_policy_test tests/bandwidth_saving_policy_test.cpp src/bandwidth_saving_policy.cpp)
    target_include_directories(bandwidth_saving_policy_test PRIVATE src)
    target_compile_features(bandwidth_saving_policy_test PRIVATE cxx_std_17)
    target_compile_definitions(bandwidth_saving_policy_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME bandwidth_saving_policy COMMAND bandwidth_saving_policy_test)

    add_executable(telemetry_csv_test tests/telemetry_csv_test.cpp)
    target_include_directories(telemetry_csv_test PRIVATE src)
    target_compile_features(telemetry_csv_test PRIVATE cxx_std_17)
    target_compile_definitions(telemetry_csv_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME telemetry_csv COMMAND telemetry_csv_test)

    add_executable(patch_settings_test tests/patch_settings_test.cpp)
    target_include_directories(patch_settings_test PRIVATE src)
    target_compile_features(patch_settings_test PRIVATE cxx_std_17)
    target_compile_definitions(patch_settings_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(patch_settings_test PRIVATE shlwapi)
    add_test(NAME patch_settings COMMAND patch_settings_test)

    add_executable(sight_aspect_ratio_test tests/sight_aspect_ratio_test.cpp)
    target_include_directories(sight_aspect_ratio_test PRIVATE src)
    target_compile_features(sight_aspect_ratio_test PRIVATE cxx_std_17)
    add_test(NAME sight_aspect_ratio COMMAND sight_aspect_ratio_test)
    add_executable(aimpoint_test tests/aimpoint_test.cpp src/aimpoint_config.cpp)
    target_include_directories(aimpoint_test PRIVATE src)
    target_compile_features(aimpoint_test PRIVATE cxx_std_17)
    target_compile_definitions(aimpoint_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME aimpoint COMMAND aimpoint_test)
    add_executable(radar_viewport_fix_test tests/radar_viewport_fix_test.cpp)
    target_compile_features(radar_viewport_fix_test PRIVATE cxx_std_17)
    add_test(NAME radar_viewport_fix COMMAND radar_viewport_fix_test)
    add_executable(radar_psp_labels_test tests/radar_psp_labels_test.cpp)
    target_compile_features(radar_psp_labels_test PRIVATE cxx_std_17)
    add_test(NAME radar_psp_labels COMMAND radar_psp_labels_test)
    add_executable(pixel_perfect_crosshair_math_test tests/pixel_perfect_crosshair_math_test.cpp src/pixel_perfect_crosshair_math.cpp)
    target_include_directories(pixel_perfect_crosshair_math_test PRIVATE src)
    target_compile_features(pixel_perfect_crosshair_math_test PRIVATE cxx_std_17)
    add_test(NAME pixel_perfect_crosshair_math COMMAND pixel_perfect_crosshair_math_test)
    add_executable(friendly_tags_crosshair_fade_test tests/friendly_tags_crosshair_fade_test.cpp)
    target_include_directories(friendly_tags_crosshair_fade_test PRIVATE src)
    target_compile_features(friendly_tags_crosshair_fade_test PRIVATE cxx_std_17)
    add_test(NAME friendly_tags_crosshair_fade COMMAND friendly_tags_crosshair_fade_test)
    add_executable(hud_aspect_ratio_test tests/hud_aspect_ratio_test.cpp)
    target_include_directories(hud_aspect_ratio_test PRIVATE src)
    target_compile_features(hud_aspect_ratio_test PRIVATE cxx_std_17)
    add_test(NAME hud_aspect_ratio COMMAND hud_aspect_ratio_test)
    add_executable(high_frequency_menu_cursor_test tests/high_frequency_menu_cursor_test.cpp)
    target_compile_features(high_frequency_menu_cursor_test PRIVATE cxx_std_17)
    add_test(NAME high_frequency_menu_cursor COMMAND high_frequency_menu_cursor_test)
    add_executable(particle_buffer_upload_test tests/particle_buffer_upload_test.cpp)
    target_compile_features(particle_buffer_upload_test PRIVATE cxx_std_17)
    target_compile_definitions(particle_buffer_upload_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME particle_buffer_upload COMMAND particle_buffer_upload_test)
    add_executable(particle_batching_test tests/particle_batching_test.cpp)
    target_compile_features(particle_batching_test PRIVATE cxx_std_17)
    target_compile_definitions(particle_batching_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME particle_batching COMMAND particle_batching_test)
    add_executable(particle_depth_sort_test tests/particle_depth_sort_test.cpp)
    target_compile_features(particle_depth_sort_test PRIVATE cxx_std_17)
    target_compile_definitions(particle_depth_sort_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME particle_depth_sort COMMAND particle_depth_sort_test)
    add_executable(particle_vertex_write_fix_test tests/particle_vertex_write_fix_test.cpp)
    target_compile_features(particle_vertex_write_fix_test PRIVATE cxx_std_17)
    add_test(NAME particle_vertex_write_fix COMMAND particle_vertex_write_fix_test)
    add_executable(audio_volume_fix_test tests/audio_volume_fix_test.cpp)
    target_compile_features(audio_volume_fix_test PRIVATE cxx_std_17)
    add_test(NAME audio_volume_fix COMMAND audio_volume_fix_test)
    add_executable(animation_blend_fix_test tests/animation_blend_fix_test.cpp)
    target_compile_features(animation_blend_fix_test PRIVATE cxx_std_17)
    target_compile_definitions(animation_blend_fix_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME animation_blend_fix COMMAND animation_blend_fix_test)

    add_executable(cursor_clip_recovery_test tests/cursor_clip_recovery_test.cpp)
    target_compile_features(cursor_clip_recovery_test PRIVATE cxx_std_17)
    target_compile_definitions(cursor_clip_recovery_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME cursor_clip_recovery COMMAND cursor_clip_recovery_test)

    add_executable(mousescale_fix_test tests/mousescale_fix_test.cpp)
    target_compile_features(mousescale_fix_test PRIVATE cxx_std_17)
    target_compile_definitions(mousescale_fix_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME mousescale_fix COMMAND mousescale_fix_test)
    add_executable(fnt_layout_test tests/fnt_layout_test.cpp src/fnt_layout.cpp)
    target_include_directories(fnt_layout_test PRIVATE src)
    target_compile_features(fnt_layout_test PRIVATE cxx_std_17)
    add_test(NAME fnt_layout COMMAND fnt_layout_test)

    add_executable(allow_high_resolution_fonts_test tests/allow_high_resolution_fonts_test.cpp src/fnt_layout.cpp)
    target_include_directories(allow_high_resolution_fonts_test PRIVATE src)
    target_compile_features(allow_high_resolution_fonts_test PRIVATE cxx_std_17)
    target_compile_definitions(allow_high_resolution_fonts_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME allow_high_resolution_fonts COMMAND allow_high_resolution_fonts_test)

    add_executable(camera_position_math_test tests/camera_position_math_test.cpp src/camera_position_math.cpp)
    target_include_directories(camera_position_math_test PRIVATE src)
    target_compile_features(camera_position_math_test PRIVATE cxx_std_17)
    add_test(NAME camera_position_math COMMAND camera_position_math_test)

    add_executable(camera_position_hook_test tests/camera_position_hook_test.cpp)
    target_include_directories(camera_position_hook_test PRIVATE src)
    target_compile_features(camera_position_hook_test PRIVATE cxx_std_17)
    add_test(NAME camera_position_hook COMMAND camera_position_hook_test)

    add_executable(camera_position_backend_test tests/camera_position_backend_test.cpp src/camera_position_math.cpp)
    target_include_directories(camera_position_backend_test PRIVATE src)
    target_compile_features(camera_position_backend_test PRIVATE cxx_std_17)
    target_compile_definitions(camera_position_backend_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    # The backend test uses a synthetic module image and controlled OS state.
    add_test(NAME camera_position_backend COMMAND camera_position_backend_test)
    add_test(NAME camera_position_extrapolation COMMAND camera_position_backend_test extrapolate)
    add_test(NAME camera_position_signature COMMAND camera_position_backend_test signature)
    add_test(NAME camera_position_rollback COMMAND camera_position_backend_test rollback)
    set_tests_properties(camera_position_backend camera_position_extrapolation
        camera_position_signature camera_position_rollback PROPERTIES TIMEOUT 20)
    add_executable(winmm_proxy_test tests/winmm_proxy_test.cpp)
    target_include_directories(winmm_proxy_test PRIVATE src)
    target_compile_features(winmm_proxy_test PRIVATE cxx_std_17)
    # Use the SDK import library, rather than linking against the proxy target.
    # This exercises automatic loading via the executable's normal WinMM imports.
    if(MSVC)
        target_link_libraries(winmm_proxy_test PRIVATE winmm.lib)
    else()
        target_link_libraries(winmm_proxy_test PRIVATE -lwinmm)
    endif()
    add_dependencies(winmm_proxy_test winmm)
    add_test(NAME winmm_proxy COMMAND winmm_proxy_test "$<TARGET_FILE:winmm>")
    set_tests_properties(winmm_proxy PROPERTIES TIMEOUT 30)

    add_executable(camera_fov_math_test tests/camera_fov_math_test.cpp src/camera_fov_math.cpp)
    target_include_directories(camera_fov_math_test PRIVATE src)
    target_compile_features(camera_fov_math_test PRIVATE cxx_std_17)
    add_test(NAME camera_fov_math COMMAND camera_fov_math_test)

    add_executable(cursor_clip_math_test tests/cursor_clip_math_test.cpp)
    target_include_directories(cursor_clip_math_test PRIVATE src)
    target_compile_features(cursor_clip_math_test PRIVATE cxx_std_17)
    add_test(NAME cursor_clip_math COMMAND cursor_clip_math_test)

    add_executable(high_frequency_camera_math_test tests/high_frequency_camera_math_test.cpp
        src/high_frequency_camera_math.cpp)
    target_include_directories(high_frequency_camera_math_test PRIVATE src)
    target_compile_features(high_frequency_camera_math_test PRIVATE cxx_std_17)
    add_test(NAME high_frequency_camera_math COMMAND high_frequency_camera_math_test)

    add_executable(raw_input_math_test tests/raw_input_math_test.cpp src/raw_input_math.cpp)
    target_include_directories(raw_input_math_test PRIVATE src)
    target_compile_features(raw_input_math_test PRIVATE cxx_std_17)
    add_test(NAME raw_input_math COMMAND raw_input_math_test)

    add_executable(raw_input_packets_test tests/raw_input_packets_test.cpp)
    target_include_directories(raw_input_packets_test PRIVATE src)
    target_compile_features(raw_input_packets_test PRIVATE cxx_std_17)
    add_test(NAME raw_input_packets COMMAND raw_input_packets_test)

    add_executable(high_frequency_viewmodel_math_test
        tests/high_frequency_viewmodel_math_test.cpp src/high_frequency_viewmodel_math.cpp)
    target_include_directories(high_frequency_viewmodel_math_test PRIVATE src)
    target_compile_features(high_frequency_viewmodel_math_test PRIVATE cxx_std_17)
    add_test(NAME high_frequency_viewmodel_math COMMAND high_frequency_viewmodel_math_test)

    add_executable(high_frequency_viewmodel_test
        tests/high_frequency_viewmodel_test.cpp src/high_frequency_viewmodel_math.cpp)
    target_compile_features(high_frequency_viewmodel_test PRIVATE cxx_std_17)
    target_compile_definitions(high_frequency_viewmodel_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME high_frequency_viewmodel COMMAND high_frequency_viewmodel_test)

    add_executable(remote_player_interpolation_test tests/remote_player_interpolation_test.cpp
        src/camera_position_math.cpp src/high_frequency_viewmodel_math.cpp)
    target_compile_features(remote_player_interpolation_test PRIVATE cxx_std_17)
    target_compile_definitions(remote_player_interpolation_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME remote_player_interpolation COMMAND remote_player_interpolation_test)

    add_executable(pff_archive_test tests/pff_archive_test.cpp
        src/pff_archive.cpp src/crosshair_tga.cpp)
    target_include_directories(pff_archive_test PRIVATE src)
    target_compile_features(pff_archive_test PRIVATE cxx_std_17)
    target_compile_definitions(pff_archive_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_test(NAME pff_archive COMMAND pff_archive_test)

    add_executable(crosshair_presets_test tests/crosshair_presets_test.cpp
        src/crosshair_presets.cpp src/crosshair_tga.cpp)
    target_include_directories(crosshair_presets_test PRIVATE src)
    target_compile_features(crosshair_presets_test PRIVATE cxx_std_17)
    add_test(NAME crosshair_presets COMMAND crosshair_presets_test)

endif()
