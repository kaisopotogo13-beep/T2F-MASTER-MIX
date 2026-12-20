cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Version minimale de macOS")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

project(T2FMasterMix VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# JUCE : dossier local (-DJUCE_DIR=...) ou téléchargement automatique
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# --- RNNoise (débruitage par réseau de neurones, licence BSD) ---------------
add_library(rnnoise STATIC
    ThirdParty/rnnoise/denoise.c
    ThirdParty/rnnoise/rnn.c
    ThirdParty/rnnoise/rnn_data.c
    ThirdParty/rnnoise/pitch.c
    ThirdParty/rnnoise/kiss_fft.c
    ThirdParty/rnnoise/celt_lpc.c)
target_include_directories(rnnoise PUBLIC ThirdParty/rnnoise/include PRIVATE ThirdParty/rnnoise)
target_compile_definitions(rnnoise PUBLIC RNNOISE_EXPORT= PRIVATE _USE_MATH_DEFINES)
set_target_properties(rnnoise PROPERTIES C_VISIBILITY_PRESET hidden)
if(MSVC)
    target_compile_options(rnnoise PRIVATE /W0)
else()
    target_compile_options(rnnoise PRIVATE -w -O3)
    target_link_libraries(rnnoise PRIVATE m)
endif()

# --- Ressources graphiques et polices ---------------------------------------
# Boutique (Gumroad) : identifiant du produit et lien d'achat
set(T2F_GUMROAD_PRODUCT_ID "" CACHE STRING "Identifiant produit Gumroad pour verifier les cles")
set(T2F_STORE_URL "" CACHE STRING "Lien de la page d'achat")
# Version gratuite : tout est débloqué, pas d'essai ni de clé (mettre OFF pour la version payante)
option(T2F_FREE_EDITION "Plugin gratuit, sans licence" ON)

juce_add_binary_data(T2FAssets SOURCES
    Assets/knob_silver.png
    Assets/knob_small.png
    Assets/knob_gold.png
    Assets/tubes.png
    Assets/logo.png
    Assets/slider.png
    Assets/toggle_on.png
    Assets/toggle_off.png
    Assets/power.png
    Assets/fonts/Barlow-Regular.ttf
    Assets/fonts/Barlow-Medium.ttf
    Assets/fonts/Barlow-SemiBold.ttf
    Assets/fonts/Barlow-Bold.ttf
    Assets/fonts/BarlowSemiCondensed-Medium.ttf)

# --- Plugin ------------------------------------------------------------------
juce_add_plugin(T2FMasterMix
    COMPANY_NAME "T2F Master Mix"
    BUNDLE_ID com.t2faudio.mastermix
    PLUGIN_MANUFACTURER_CODE T2Fa
    PLUGIN_CODE T2Mm
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "T2F Master Mix"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Restoration Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect)

file(GLOB_RECURSE T2F_SOURCES CONFIGURE_DEPENDS Source/*.cpp)
target_sources(T2FMasterMix PRIVATE ${T2F_SOURCES})
target_include_directories(T2FMasterMix PRIVATE Source)
target_include_directories(T2FMasterMix SYSTEM PRIVATE ThirdParty/r8brain)

target_compile_definitions(T2FMasterMix PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_USE_MP3AUDIOFORMAT=1
    R8B_PFFFT=0
    T2F_GUMROAD_PRODUCT_ID="${T2F_GUMROAD_PRODUCT_ID}"
    T2F_STORE_URL="${T2F_STORE_URL}"
    T2F_FREE_EDITION=$<BOOL:${T2F_FREE_EDITION}>)

target_link_libraries(T2FMasterMix
    PRIVATE
        T2FAssets
        rnnoise
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_opengl
        juce::juce_cryptography
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# MSVC : sources en UTF-8 (accents des textes) et gros fichiers objets
if(MSVC)
    target_compile_options(T2FMasterMix PRIVATE /utf-8 /bigobj)
    target_compile_definitions(T2FMasterMix PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(rnnoise PRIVATE /utf-8)
endif()

# Banc d'essai hors-ligne (tests du son), facultatif
option(T2F_BUILD_TESTS "Construire les tests" OFF)
if(T2F_BUILD_TESTS)
    add_subdirectory(Tests)
endif()
