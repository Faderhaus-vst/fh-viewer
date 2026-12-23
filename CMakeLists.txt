cmake_minimum_required(VERSION 3.22)

# Statische MSVC-Runtime: das Plugin braucht kein extra VC++-Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Versionsnummer kommt aus der Datei VERSION (wird beim Release hochgezählt)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" APP_VERSION LIMIT_COUNT 1)
string(STRIP "${APP_VERSION}" APP_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

project(PbViewer VERSION ${APP_VERSION})

add_subdirectory(libs/JUCE)
include(design/DesignSystem.cmake)
include(kit/PbKit.cmake)

# Teile ohne Editor (auch im Messprogramm): Abgriff, Lautheitsfarben, Wellenform-Daten, Audio-Merkmale
set(VIEWER_CORE Source/AudioTap.cpp Source/Loudness.cpp Source/Waveform.cpp Source/Features.cpp)
# Kreativ-Szene und Video (OpenGL, Media Foundation)
set(VIEWER_RENDER Source/Fonts.cpp Source/Themes.cpp Source/Scene.cpp Source/SceneRenderer.cpp Source/GlOffscreen.cpp Source/PreviewRenderer.cpp
    Source/Mp4Writer.cpp Source/VideoExporter.cpp Source/ScopeTap.cpp Source/ScopeRenderer.cpp Source/VisualsBridge.cpp)

# Linux: Video über das ffmpeg des Systems statt Media Foundation
if(NOT WIN32)
    list(TRANSFORM VIEWER_RENDER REPLACE "Source/Mp4Writer.cpp" "Source/Mp4WriterLinux.cpp")
endif()

pb_add_plugin(PbViewer
    NAME        "FH Viewer"
    CODE        Vwer
    PRO
    CATEGORIES  Fx Analyzer
    SOURCES     ${VIEWER_CORE} ${VIEWER_RENDER} Source/Plugin.cpp
    DSP_SOURCES ${VIEWER_CORE}
    TEST        Tests/ViewerTest.cpp
    STRINGS     Source/Strings.cpp)

# FH Visuals Engine (Szenen des Plugins FH Visuals als Bild im Video). Liegt im Nachbar-Repository; fehlt es, wird
# ohne gebaut und das Bild "FH Visuals" bleibt leer.
set(FHVIS_ENGINE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../PB Visuals/Engine" CACHE PATH "Ordner der FH Visuals Engine")
if(EXISTS "${FHVIS_ENGINE_PATH}/FhVisEngine.cmake")
    include("${FHVIS_ENGINE_PATH}/FhVisEngine.cmake")
    fhvis_engine_add(PbViewer)
    target_compile_definitions(PbViewer PRIVATE VIEWER_WITH_FHVIS=1)
    message(STATUS "FH Viewer: mit FH Visuals Engine (${FHVIS_ENGINE_PATH})")
else()
    message(STATUS "FH Viewer: ohne FH Visuals Engine")
endif()

# Schriften für Titel/Künstler (SIL OFL 1.1, Permanent Marker Apache 2.0; Lizenzen daneben in Resources/fonts)
juce_add_binary_data(PbViewerFonts NAMESPACE ViewerFonts HEADER_NAME ViewerFonts.h SOURCES
    Resources/fonts/Manrope-wght.ttf Resources/fonts/Montserrat-wght.ttf Resources/fonts/BebasNeue-Regular.ttf
    Resources/fonts/PlayfairDisplay-wght.ttf Resources/fonts/SpaceGrotesk-wght.ttf Resources/fonts/Oswald-wght.ttf
    Resources/fonts/PermanentMarker-Regular.ttf)
set_target_properties(PbViewerFonts PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
target_link_libraries(PbViewer PRIVATE juce::juce_opengl PbViewerFonts)
target_include_directories(PbViewer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Shaders)
target_link_libraries(PbViewerTest PRIVATE juce::juce_graphics)
if(NOT WIN32)
    target_link_libraries(PbViewer PRIVATE EGL)
endif()

# Prüfung am ganzen Plugin (wie das Editor-Bild gegen den Plugin-Code gelinkt): Durchlauf bitgenau, später Video
add_executable(PbViewerPluginTest Tests/PluginTest.cpp)
target_link_libraries(PbViewerPluginTest PRIVATE PbViewer)
target_compile_definitions(PbViewerPluginTest PRIVATE $<TARGET_PROPERTY:PbViewer,COMPILE_DEFINITIONS>)
target_include_directories(PbViewerPluginTest PRIVATE $<TARGET_PROPERTY:PbViewer,INCLUDE_DIRECTORIES>)
target_compile_features(PbViewerPluginTest PRIVATE cxx_std_17)
if(MSVC)
    target_compile_options(PbViewerPluginTest PRIVATE /utf-8)
endif()
add_test(NAME PbViewerPluginTest COMMAND PbViewerPluginTest)

design_system_add_test()
