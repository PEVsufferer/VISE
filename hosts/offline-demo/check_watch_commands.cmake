# Runs watch mode from the build tree and types "quit" with a UTF-8 byte order
# mark and stray spaces, the way some shells pipe it in.
if(NOT DEFINED DEMO_EXE OR NOT DEFINED WORK_DIR)
    message(FATAL_ERROR "DEMO_EXE and WORK_DIR are required")
endif()

file(MAKE_DIRECTORY "${WORK_DIR}/scripts")
string(ASCII 239 187 191 bom)
file(WRITE "${WORK_DIR}/input.txt" "${bom}quit  \n")

execute_process(
    COMMAND "${DEMO_EXE}" --watch "${WORK_DIR}/scripts"
    INPUT_FILE "${WORK_DIR}/input.txt"
    RESULT_VARIABLE exit_code
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output_error
)

if(NOT exit_code STREQUAL "0")
    message(FATAL_ERROR "Watch mode exited with ${exit_code}\n${output}\n${output_error}")
endif()
if(output MATCHES "Press Enter to advance host time")
    message(FATAL_ERROR "'quit' was not recognised\n${output}")
endif()
