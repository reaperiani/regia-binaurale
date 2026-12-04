cmake_minimum_required(VERSION 3.22)
project(RegiaBinaurale VERSION 0.2.0 LANGUAGES C CXX)

include(FetchContent)
FetchContent_Declare(iem
    GIT_REPOSITORY https://git.iem.at/audioplugins/IEMPluginSuite.git
    GIT_TAG 6e861ea3c3378ac9c97862991644a99e953f60ee
    GIT_SUBMODULES JUCE
    SOURCE_SUBDIR JUCE)
FetchContent_MakeAvailable(iem)
include(cmake/IemEngines.cmake)

juce_add_plugin(RegiaBinaurale
    COMPANY_NAME "Regia Binaurale"
    BUNDLE_ID org.reaperiani.regiabinaurale
    PLUGIN_MANUFACTURER_CODE Rpia
    PLUGIN_CODE Rbia
    AU_MAIN_TYPE kAudioUnitType_Effect
    FORMATS VST3 AU
    VST3_CATEGORIES Fx Spatial
    PRODUCT_NAME "Regia Binaurale")
juce_generate_juce_header(RegiaBinaurale)

target_sources(RegiaBinaurale PRIVATE
    Source/Processor.cpp
    Source/Editor.cpp
    "${iem_generated}/RoomIem.cpp"
    "${iem_generated}/BinauralIem.cpp"
    "${iem_SOURCE_DIR}/resources/efficientSHvanilla.cpp"
    "${iem_SOURCE_DIR}/resources/OSC/OSCParameterInterface.cpp")
target_include_directories(RegiaBinaurale PRIVATE
    "${iem_generated}"
    "${iem_SOURCE_DIR}/RoomEncoder/Source"
    "${iem_SOURCE_DIR}/resources")
target_compile_features(RegiaBinaurale PRIVATE cxx_std_20)
target_compile_definitions(RegiaBinaurale PUBLIC
    DONT_SET_USING_JUCE_NAMESPACE=1
    JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_JACK=0 JUCE_PLUGINHOST_LADSPA=0)
if(APPLE)
    # JUCE's audio_basics and dsp already select vDSP on macOS. Set it
    # consistently in their consumers too: it changes SIMD type layouts on ARM.
    target_compile_definitions(RegiaBinaurale PUBLIC JUCE_USE_VDSP_FRAMEWORK=1)
endif()
target_link_libraries(RegiaBinaurale PRIVATE
    IemIr
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_osc
    juce::juce_opengl
    juce::juce_recommended_config_flags)

include(CTest)
if(BUILD_TESTING)
    add_executable(RegiaSmoke Tests/Smoke.cpp)
    target_include_directories(RegiaSmoke PRIVATE $<TARGET_PROPERTY:RegiaBinaurale,INCLUDE_DIRECTORIES>)
    target_compile_definitions(RegiaSmoke PRIVATE $<TARGET_PROPERTY:RegiaBinaurale,COMPILE_DEFINITIONS>)
    target_compile_features(RegiaSmoke PRIVATE cxx_std_20)
    target_link_libraries(RegiaSmoke PRIVATE RegiaBinaurale)
    add_test(NAME RegiaSmoke COMMAND RegiaSmoke)
endif()
