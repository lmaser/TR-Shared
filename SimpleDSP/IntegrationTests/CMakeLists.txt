cmake_minimum_required(VERSION 3.22)
project(TRPluginIntegrationTests VERSION 1.0.0 LANGUAGES CXX)

add_subdirectory("C:/Program Files/JUCE" JUCE)

juce_add_console_app(TRPluginLatencyProbe PRODUCT_NAME "TR Plugin Latency Probe")
juce_generate_juce_header(TRPluginLatencyProbe)
target_sources(TRPluginLatencyProbe PRIVATE TRPluginLatencyProbe.cpp)
target_compile_features(TRPluginLatencyProbe PRIVATE cxx_std_17)
target_compile_definitions(TRPluginLatencyProbe PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_VST=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0)
target_link_libraries(TRPluginLatencyProbe PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

juce_add_console_app(TRPdcAlignmentAuditProbe PRODUCT_NAME "TR PDC Alignment Audit Probe")
juce_generate_juce_header(TRPdcAlignmentAuditProbe)
target_sources(TRPdcAlignmentAuditProbe PRIVATE TRPdcAlignmentAuditProbe.cpp)
target_compile_features(TRPdcAlignmentAuditProbe PRIVATE cxx_std_17)
target_compile_definitions(TRPdcAlignmentAuditProbe PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_VST=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0)
target_link_libraries(TRPdcAlignmentAuditProbe PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

juce_add_console_app(TRSatRouteLatencyProbe PRODUCT_NAME "TR SAT Route Latency Probe")
juce_generate_juce_header(TRSatRouteLatencyProbe)
target_sources(TRSatRouteLatencyProbe PRIVATE TRSatRouteLatencyProbe.cpp)
target_compile_features(TRSatRouteLatencyProbe PRIVATE cxx_std_17)
target_compile_definitions(TRSatRouteLatencyProbe PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_VST=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0)
target_link_libraries(TRSatRouteLatencyProbe PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

juce_add_console_app(TRCabConvolverProbe PRODUCT_NAME "TR CAB Convolver Probe")
juce_generate_juce_header(TRCabConvolverProbe)
target_sources(TRCabConvolverProbe PRIVATE
    TRCabConvolverProbe.cpp
    ../../../CAB-TR/ThirdParty/FFTConvolver/AudioFFT.cpp
    ../../../CAB-TR/ThirdParty/FFTConvolver/FFTConvolver.cpp
    ../../../CAB-TR/ThirdParty/FFTConvolver/TwoStageFFTConvolver.cpp
    ../../../CAB-TR/ThirdParty/FFTConvolver/Utilities.cpp)
target_compile_features(TRCabConvolverProbe PRIVATE cxx_std_17)
target_compile_definitions(TRCabConvolverProbe PRIVATE
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0)
target_link_libraries(TRCabConvolverProbe PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

juce_add_console_app(TRStreFftProbe PRODUCT_NAME "TR STRE FFT Probe")
juce_generate_juce_header(TRStreFftProbe)
target_sources(TRStreFftProbe PRIVATE TRStreFftProbe.cpp)
target_compile_features(TRStreFftProbe PRIVATE cxx_std_17)
target_compile_definitions(TRStreFftProbe PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_VST=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0)
target_link_libraries(TRStreFftProbe PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

juce_add_console_app(TRC3QualificationProbe PRODUCT_NAME "TR C3 Qualification Probe")
juce_generate_juce_header(TRC3QualificationProbe)
target_sources(TRC3QualificationProbe PRIVATE
    TRC3QualificationProbe.cpp
    ../../../CAB-TR/ThirdParty/FFTConvolver/AudioFFT.cpp
    ../../../CAB-TR/ThirdParty/FFTConvolver/FFTConvolver.cpp
    ../../../CAB-TR/ThirdParty/FFTConvolver/TwoStageFFTConvolver.cpp
    ../../../CAB-TR/ThirdParty/FFTConvolver/Utilities.cpp)
target_compile_features(TRC3QualificationProbe PRIVATE cxx_std_17)
target_compile_definitions(TRC3QualificationProbe PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_VST=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0)
target_link_libraries(TRC3QualificationProbe PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

juce_add_console_app(TRDQCommonProbe PRODUCT_NAME "TR DQ Common Probe")
juce_generate_juce_header(TRDQCommonProbe)
target_sources(TRDQCommonProbe PRIVATE TRDQCommonProbe.cpp)
target_compile_features(TRDQCommonProbe PRIVATE cxx_std_17)
target_compile_definitions(TRDQCommonProbe PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_VST=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0)
target_link_libraries(TRDQCommonProbe PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

juce_add_console_app(TRDQPhaseSpectralProbe PRODUCT_NAME "TR DQ Phase Spectral Probe")
juce_generate_juce_header(TRDQPhaseSpectralProbe)
target_sources(TRDQPhaseSpectralProbe PRIVATE TRDQPhaseSpectralProbe.cpp)
target_compile_features(TRDQPhaseSpectralProbe PRIVATE cxx_std_17)
target_compile_definitions(TRDQPhaseSpectralProbe PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_VST=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0)
target_link_libraries(TRDQPhaseSpectralProbe PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

juce_add_console_app(TRReleaseQualificationProbe PRODUCT_NAME "TR Release Qualification Probe")
juce_generate_juce_header(TRReleaseQualificationProbe)
target_sources(TRReleaseQualificationProbe PRIVATE TRReleaseQualificationProbe.cpp)
target_compile_features(TRReleaseQualificationProbe PRIVATE cxx_std_17)
target_compile_definitions(TRReleaseQualificationProbe PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_VST=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0)
target_link_libraries(TRReleaseQualificationProbe PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

juce_add_console_app(TRStateContractProbe PRODUCT_NAME "TR State Contract Probe")
juce_generate_juce_header(TRStateContractProbe)
target_sources(TRStateContractProbe PRIVATE TRStateContractProbe.cpp)
target_compile_features(TRStateContractProbe PRIVATE cxx_std_17)
target_compile_definitions(TRStateContractProbe PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_VST=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0)
target_link_libraries(TRStateContractProbe PRIVATE
    juce::juce_audio_utils
    juce::juce_cryptography
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

juce_add_console_app(TRRingModReferenceProbe PRODUCT_NAME "TR Ring Mod Reference Probe")
juce_generate_juce_header(TRRingModReferenceProbe)
target_sources(TRRingModReferenceProbe PRIVATE TRRingModReferenceProbe.cpp)
target_compile_features(TRRingModReferenceProbe PRIVATE cxx_std_17)
target_compile_definitions(TRRingModReferenceProbe PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_VST=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0)
target_link_libraries(TRRingModReferenceProbe PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
