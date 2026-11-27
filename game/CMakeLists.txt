# B owns this entry point. A owns Alkkagi.cmake and the game sources.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Alkkagi.cmake")
    include("${CMAKE_CURRENT_SOURCE_DIR}/Alkkagi.cmake")
endif()
