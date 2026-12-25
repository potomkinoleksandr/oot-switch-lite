# Builds Ounce2NX's notification manager into borealis in place of its own:
# borealis's lib/core/notification_manager.cpp and the header beside it
# carry a GPL-3.0 header, and the apps are MIT. Include this right after
# add_subdirectory() of borealis. It drops that file from the borealis
# target, adds ours, and puts our header folder first, so that every
# #include <borealis/core/notification_manager.hpp> gets ours.
get_target_property(_o2n_brls_src borealis SOURCES)
set(_o2n_brls_kept ${_o2n_brls_src})
list(FILTER _o2n_brls_kept EXCLUDE REGEX "/lib/core/notification_manager\\.cpp$")
list(LENGTH _o2n_brls_src _o2n_brls_all)
list(LENGTH _o2n_brls_kept _o2n_brls_left)
math(EXPR _o2n_brls_dropped "${_o2n_brls_all} - ${_o2n_brls_left}")
if(NOT _o2n_brls_dropped EQUAL 1)
    message(FATAL_ERROR "borealis's lib/core/notification_manager.cpp is not in its sources "
        "(${_o2n_brls_dropped} matches): src/borealis_notify/notification_manager.cmake needs a look")
endif()
set_property(TARGET borealis PROPERTY SOURCES ${_o2n_brls_kept})
target_sources(borealis PRIVATE "${CMAKE_CURRENT_LIST_DIR}/notification_manager.cpp")
target_include_directories(borealis BEFORE PUBLIC "${CMAKE_CURRENT_LIST_DIR}/include")
