# Compile headless copies from pinned upstream sources; preserve the encoding and
# MagLS convolution. Fail at configure time if an upstream integration point moves.
set(iem_generated "${CMAKE_CURRENT_BINARY_DIR}/iem-engines")

macro(iem_replace before after)
    string(FIND "${source}" "${before}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "IEM integration point missing in ${engine}: ${before}")
    endif()
    string(REPLACE "${before}" "${after}" source "${source}")
endmacro()

foreach(engine IN ITEMS RoomEncoder BinauralDecoder)
    set(engine_dir "${iem_SOURCE_DIR}/${engine}/Source")
    if(engine STREQUAL "RoomEncoder")
        set(stem RoomIem)
    else()
        set(stem BinauralIem)
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${engine_dir}/PluginProcessor.h" "${engine_dir}/PluginProcessor.cpp")

    file(READ "${engine_dir}/PluginProcessor.h" source)
    iem_replace("#include \"../../resources/" "#include \"")
    if(engine STREQUAL "RoomEncoder")
        iem_replace("#define JUCE_USE_VDSP_FRAMEWORK 1\n\n" "")
        iem_replace("#include \"../JuceLibraryCode/JuceHeader.h\"" "#include <JuceHeader.h>")
        iem_replace("#include \"customComponents/FilterVisualizer.h\"" "")
        iem_replace("float powReflCoeff[maxOrderImgSrc + 1];"
            "float powReflCoeff[maxOrderImgSrc + 1] {};")
        iem_replace("    void releaseResources() override;" [=[
    void releaseResources() override;
    void reset() override
    {
        delayBuffer.clear();
        for (auto* filters : lowShelfArray)
            for (auto* filter : *filters)
                filter->reset (IIRfloat (0.0f));
        for (auto* filters : highShelfArray)
            for (auto* filter : *filters)
                filter->reset (IIRfloat (0.0f));
    }]=])
    else()
        iem_replace("    void releaseResources() override;"
            "    void releaseResources() override;\n    void reset() override { overlapBuffer.clear(); }")
    endif()
    file(CONFIGURE OUTPUT "${iem_generated}/${stem}.h" CONTENT "${source}" @ONLY)

    file(READ "${engine_dir}/PluginProcessor.cpp" source)
    iem_replace("#include \"PluginProcessor.h\"" "#include \"${stem}.h\"")
    iem_replace("#include \"PluginEditor.h\"" "")
    iem_replace("return true; // (change this to false if you choose to not supply an editor)" "return false;")
    if(engine STREQUAL "RoomEncoder")
        # The number of interleaved channel pointers is bounded; do not allocate
        # an array per reflection inside the host audio callback.
        iem_replace("juce::Array<IIRfloat*> interleavedDataPtr;\n        interleavedDataPtr.resize (nSIMDFilters);\n        IIRfloat** intrlvdDataArrayPtr = interleavedDataPtr.getRawDataPointer();"
            "IIRfloat* intrlvdDataArrayPtr[maxNumSIMDFilters];")
        # The parent sets these controls before preparation. Reset the gain ramps
        # on re-prepare so no coefficients leak from the previous stream.
        iem_replace("oldDelay[q] = mRadius[q] * dist2smpls;\n\n    updateFilterCoefficients"
            "{\n        oldDelay[q] = mRadius[q] * dist2smpls;\n        juce::FloatVectorOperations::clear (SHcoeffsOld[q], 64);\n        juce::FloatVectorOperations::clear (reinterpret_cast<float*> (SHsampleOld[q]), 64);\n    }\n    _numRefl = 0;\n\n    updateFilterCoefficients")
    else()
        # This build has a fixed order (3) and no headphone compensation.
        iem_replace("#include <EQData.h>" "")
        string(FIND "${source}" "    juce::MemoryInputStream* mis[7];" ir_start)
        string(FIND "${source}" "\n}\n\nBinauralDecoderAudioProcessor::~" ir_end)
        if(ir_start EQUAL -1 OR ir_end LESS ir_start)
            message(FATAL_ERROR "IEM IR loader integration point missing")
        endif()
        math(EXPR ir_length "${ir_end} - ${ir_start}")
        string(SUBSTRING "${source}" ${ir_start} ${ir_length} ir_loader)
        iem_replace("${ir_loader}" [=[
    auto* stream = new juce::MemoryInputStream (IRData::irsOrd3_wav, IRData::irsOrd3_wavSize, false);
    std::unique_ptr<juce::AudioFormatReader> reader (wavFormat.createReaderFor (stream, true));
    irs[2].setSize (16, irLength);
    irs[2].clear();
    if (reader != nullptr)
        reader->read (&irs[2], 0, irLength, 0, true, true);
    irs[2].applyGain (0.3f);]=])
        string(FIND "${source}" "    else if (parameterID == \"applyHeadphoneEq\")" eq_start)
        string(FIND "${source}" "\n}\n\nvoid BinauralDecoderAudioProcessor::updateBuffers" eq_end)
        if(eq_start EQUAL -1 OR eq_end LESS eq_start)
            message(FATAL_ERROR "IEM EQ loader integration point missing")
        endif()
        math(EXPR eq_length "${eq_end} - ${eq_start}")
        string(SUBSTRING "${source}" ${eq_start} ${eq_length} eq_loader)
        iem_replace("${eq_loader}" "")
        # A short host buffer shifts the tail within the same allocation.
        foreach(channel RANGE 0 1)
            iem_replace("juce::FloatVectorOperations::copy (overlapBuffer.getWritePointer (${channel}),\n                                           overlapBuffer.getReadPointer (${channel}, L),\n                                           howManyAreLeft);"
                "std::memmove (overlapBuffer.getWritePointer (${channel}),\n                      overlapBuffer.getReadPointer (${channel}, L),\n                      sizeof(float) * static_cast<size_t> (howManyAreLeft));")
        endforeach()
    endif()

    string(REGEX REPLACE "return new ${engine}AudioProcessorEditor[^;]*;" "return nullptr;" source "${source}")
    string(FIND "${source}" "// This creates new instances of the plugin.." factory)
    if(factory EQUAL -1)
        message(FATAL_ERROR "IEM factory integration point missing in ${engine}")
    endif()
    string(SUBSTRING "${source}" 0 ${factory} source)
    file(CONFIGURE OUTPUT "${iem_generated}/${stem}.cpp" CONTENT "${source}" @ONLY)
endforeach()

juce_add_binary_data(IemIr HEADER_NAME IRData.h NAMESPACE IRData
    SOURCES "${iem_SOURCE_DIR}/BinauralDecoder/Source/IRs/irsOrd3.wav")
