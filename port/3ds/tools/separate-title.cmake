# Names the title of a build with its own card folder and refuses values that would touch the standard title:
# - CMakeLists.txt includes it after the standard title's values, which it replaces
# - alone, "cmake -DGTASA_3DS_ROOT=... -P separate-title.cmake" checks the values and prints them
if("${GTASA_3DS_ROOT}" STREQUAL "")
  if(NOT "${GTASA_3DS_TITLE_ID}${GTASA_3DS_TITLE_NAME}" STREQUAL "")
    message(FATAL_ERROR "GTASA_3DS_TITLE_ID and GTASA_3DS_TITLE_NAME belong to a build with its own GTASA_3DS_ROOT")
  elseif(DEFINED GTASA_3DS_OLD_MODEL_TEST AND GTASA_3DS_OLD_MODEL_TEST)
    # Its saved games and its package would take the place of the standard ones.
    message(FATAL_ERROR "GTASA_3DS_OLD_MODEL_TEST needs its own GTASA_3DS_ROOT, GTASA_3DS_TITLE_ID and GTASA_3DS_TITLE_NAME")
  endif()
  return()
endif()

file(STRINGS ${CMAKE_CURRENT_LIST_DIR}/../include/data_root_3ds.h GTASA_STANDARD_ROOT REGEX "define GTASA_3DS_ROOT \"")
string(REGEX REPLACE ".*\"(.*)\".*" "\\1" GTASA_STANDARD_ROOT "${GTASA_STANDARD_ROOT}")
string(LENGTH "${GTASA_3DS_ROOT}" GTASA_ROOT_LENGTH)
# Cap root length so sdmc:<root>/texcache/textures.cache fits inside CStreamingFile::m_name.
set(GTASA_MAX_ROOT_LENGTH 24)
if(NOT GTASA_3DS_ROOT MATCHES "^/3ds/[a-z0-9][a-z0-9-]*$")
  message(FATAL_ERROR "GTASA_3DS_ROOT must be a folder like /3ds/satwo in lower case, got '${GTASA_3DS_ROOT}'")
elseif(GTASA_3DS_ROOT STREQUAL GTASA_STANDARD_ROOT)
  message(FATAL_ERROR "GTASA_3DS_ROOT names the standard folder; leave it empty")
elseif(GTASA_ROOT_LENGTH GREATER GTASA_MAX_ROOT_LENGTH)
  # The texture cache path has to fit the name of a streaming file.
  message(FATAL_ERROR "GTASA_3DS_ROOT must be at most ${GTASA_MAX_ROOT_LENGTH} characters, got '${GTASA_3DS_ROOT}'")
endif()

set(GTASA_HEX "[0-9A-F]")
if(NOT GTASA_3DS_TITLE_ID MATCHES "^000400000(${GTASA_HEX}${GTASA_HEX}${GTASA_HEX}${GTASA_HEX}${GTASA_HEX})00$")
  message(FATAL_ERROR "GTASA_3DS_TITLE_ID must be a title id like 000400000F8A5B00, got '${GTASA_3DS_TITLE_ID}'")
endif()
set(GTASA_SEPARATE_UNIQUE_ID ${CMAKE_MATCH_1})
if("0x${GTASA_SEPARATE_UNIQUE_ID}" STREQUAL "${GTASA_CIA_UNIQUE_ID}")
  message(FATAL_ERROR "GTASA_3DS_TITLE_ID is the standard title's; a build with its own folder needs its own id")
elseif("${GTASA_3DS_TITLE_NAME}" STREQUAL "" OR GTASA_3DS_TITLE_NAME STREQUAL "${GTASA_CIA_NAME}")
  message(FATAL_ERROR "GTASA_3DS_TITLE_NAME must tell the title apart in the HOME Menu, got '${GTASA_3DS_TITLE_NAME}'")
endif()
set(GTASA_CIA_UNIQUE_ID "0x${GTASA_SEPARATE_UNIQUE_ID}")
set(GTASA_CIA_NAME "${GTASA_3DS_TITLE_NAME}")
set(GTASA_CIA_LONG_NAME "${GTASA_3DS_TITLE_NAME}")
# The process name of a fault dump and the product code follow the id, so each names one title.
string(SUBSTRING "${GTASA_SEPARATE_UNIQUE_ID}" 1 4 GTASA_SEPARATE_CODE)
set(GTASA_CIA_PRODUCT_CODE "CTR-P-${GTASA_SEPARATE_CODE}")
set(GTASA_CIA_PROCESS_NAME "GTA${GTASA_SEPARATE_UNIQUE_ID}")
message(STATUS "3DS title: ${GTASA_3DS_TITLE_ID} '${GTASA_CIA_NAME}' in ${GTASA_3DS_ROOT}")
