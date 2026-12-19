# Fails if a file includes a directory its own directory must not depend on
#
# Usage: cmake -DSOURCE_DIR=<project root> -P check_includes.cmake

# Fails if a file below one of the directories FROM includes a file of one of the directories TO, each named as it
# appears in an include line
function(forbid_includes)
  cmake_parse_arguments(RULE "" "" "FROM;TO" ${ARGN})
  foreach(FROM_DIR IN LISTS RULE_FROM)
    file(GLOB_RECURSE FILES ${SOURCE_DIR}/${FROM_DIR}/*.hpp ${SOURCE_DIR}/${FROM_DIR}/*.cpp)
    if(NOT FILES)
      message(FATAL_ERROR "No files to check under ${SOURCE_DIR}/${FROM_DIR}")
    endif()
    foreach(FILE IN LISTS FILES)
      foreach(TO_DIR IN LISTS RULE_TO)
        file(STRINGS ${FILE} FORBIDDEN_INCLUDES REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"]([^>\"]*/)?${TO_DIR}/")
        if(FORBIDDEN_INCLUDES)
          message(FATAL_ERROR "${FILE}: ${FROM_DIR} must not depend on ${TO_DIR}: ${FORBIDDEN_INCLUDES}")
        endif()
      endforeach()
    endforeach()
  endforeach()
endfunction()

# Domain artifacts depend on no platform artifact
forbid_includes(FROM semantic_artifacts/include/domain semantic_artifacts/src/domain TO platform)

# The parts the realizations share depend on no realization, and the placements not on the conformance tooling either.
# Every other directory of realizations/ counts as a realization, so a new one is covered as soon as it exists.
file(GLOB REALIZATIONS RELATIVE ${SOURCE_DIR}/realizations ${SOURCE_DIR}/realizations/*)
list(REMOVE_ITEM REALIZATIONS orbital_placements orbital_conformance)
forbid_includes(FROM realizations/orbital_placements TO orbital_conformance ${REALIZATIONS})
forbid_includes(FROM realizations/orbital_conformance TO ${REALIZATIONS})
