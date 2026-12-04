set(output "${CMAKE_CURRENT_LIST_DIR}/../dist")
set(artefacts "${CMAKE_CURRENT_LIST_DIR}/../build/RegiaBinaurale_artefacts/Release")
set(stage "${output}/${PLATFORM}")
file(MAKE_DIRECTORY "${stage}")
file(COPY "${artefacts}/VST3/Regia Binaurale.vst3" DESTINATION "${stage}")
if(PLATFORM STREQUAL "macos-universal")
    file(COPY "${artefacts}/AU/Regia Binaurale.component" DESTINATION "${stage}")
endif()
file(COPY
    "${CMAKE_CURRENT_LIST_DIR}/../README.md"
    "${CMAKE_CURRENT_LIST_DIR}/../LICENSE"
    "${CMAKE_CURRENT_LIST_DIR}/../NOTICE.md"
    DESTINATION "${stage}")

if(PLATFORM STREQUAL "windows-x64")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf
        "${output}/regia-binaurale-${PLATFORM}.zip" --format=zip .
        WORKING_DIRECTORY "${stage}" COMMAND_ERROR_IS_FATAL ANY)
else()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E tar czf
        "${output}/regia-binaurale-${PLATFORM}.tar.gz" .
        WORKING_DIRECTORY "${stage}" COMMAND_ERROR_IS_FATAL ANY)
endif()
