# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# What is built of the unchanged Abuse (abuse/, a submodule), for the badge
# (CMakeLists.txt) and for a PC (host/CMakeLists.txt). Some files are copied
# into the build folder with a change; the submodule stays as it is.
#
# Not built: sdlport/ but hmi.cpp, and imlib/event.cpp. port/ has our own in
# their place. That also keeps the upstream files under the GPL out of the
# program (NOTES.md, "Licences").

set(AB_BASE ${CMAKE_CURRENT_LIST_DIR})
set(AB_SRC ${AB_BASE}/abuse/src)

file(GLOB AB_SRCS
    ${AB_SRC}/*.cpp ${AB_SRC}/imlib/*.cpp ${AB_SRC}/lisp/*.cpp ${AB_SRC}/lol/*.cpp
    ${AB_SRC}/net/*.cpp ${AB_SRC}/ui/*.cpp ${AB_SRC}/sdlport/hmi.cpp)

# lisp/trig.cpp is not built upstream either, if it is not in its list.
file(READ ${AB_SRC}/lisp/CMakeLists.txt lisp_list)
if(NOT lisp_list MATCHES "trig\\.cpp")
    list(FILTER AB_SRCS EXCLUDE REGEX "/lisp/trig\\.cpp$")
endif()
list(FILTER AB_SRCS EXCLUDE REGEX "/imlib/event\\.cpp$")

set(AB_CHANGED_NAMES game.cpp loadgame.cpp menu.cpp imlib/specs.cpp)
foreach(name ${AB_CHANGED_NAMES})
    list(REMOVE_ITEM AB_SRCS ${AB_SRC}/${name})
endforeach()

# Replaces text in a copy of an engine file, and stops when the text is not
# there: an update of the engine must not lose a change without a word.
function(ab_change file old new)
    file(READ ${file} text)
    string(FIND "${text}" "${old}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "Not found in ${file}: ${old}")
    endif()
    string(REPLACE "${old}" "${new}" text "${text}")
    file(WRITE ${file} "${text}")
endfunction()

# ab_make_changed_sources(<folder>): sets AB_CHANGED_SRCS.
function(ab_make_changed_sources folder)
    set(result)
    foreach(name ${AB_CHANGED_NAMES})
        configure_file(${AB_SRC}/${name} ${folder}/new/${name} COPYONLY)
        execute_process(COMMAND ${CMAKE_COMMAND} -E copy ${AB_SRC}/${name} ${folder}/new/${name})
        list(APPEND result ${folder}/${name})
    endforeach()

    # A space between the folder and the name: hardness.lsp was written to a
    # file that nothing reads, and the difficulty was "hard" at each start.
    ab_change(${folder}/new/game.cpp "sprintf(tmp_name, \"%s %s\"," "snprintf(tmp_name, sizeof(tmp_name), \"%s%s\",")
    # Pictures larger than 320x200 had no light effects: a limit of 1996.
    ab_change(${folder}/new/game.cpp "if(xres * yres <= 64000)" "if(xres * yres <= 800 * 480)")
    # The folder of the saved games did not fit in the name, and a file that
    # is not there was closed.
    ab_change(${folder}/new/loadgame.cpp "char name[20];" "char name[255];")
    ab_change(${folder}/new/loadgame.cpp "    fclose(fp);\n  }\n\n  if (last_free)" "    if (fp) fclose(fp);\n  }\n\n  if (last_free)")
    # The arrow keys jump from button to button (ab_event.cpp).
    ab_change(${folder}/new/menu.cpp "    inm->clear_current();\n" "    inm->clear_current();\n    extern InputManager *ab_menu_fields;\n    ab_menu_fields = inm;\n")
    ab_change(${folder}/new/menu.cpp "    delete inm;\n" "    ab_menu_fields = NULL;\n    delete inm;\n")
    # Its files through the port (ab_files.cpp).
    ab_change(${folder}/new/imlib/specs.cpp "fd=open(" "fd=ab_open(")
    ab_change(${folder}/new/imlib/specs.cpp "fd = open(" "fd = ab_open(")

    # Only a real change touches the file that the compiler reads.
    foreach(name ${AB_CHANGED_NAMES})
        execute_process(COMMAND ${CMAKE_COMMAND} -E copy_if_different ${folder}/new/${name} ${folder}/${name})
    endforeach()
    set(AB_CHANGED_SRCS ${result} PARENT_SCOPE)
endfunction()

# These see the engine's headers and are built as engine files.
set(AB_ENGINE_PORT_SRCS
    ${AB_BASE}/port/ab_event.cpp
    ${AB_BASE}/port/ab_setup.cpp
    ${AB_BASE}/port/ab_sound.cpp
    ${AB_BASE}/port/ab_video.cpp
)
set(AB_PORT_SRCS
    ${AB_BASE}/port/ab_files.cpp
    ${AB_BASE}/port/ab_script.c
)

set(AB_INCS ${AB_BASE}/shim ${AB_BASE}/port ${AB_SRC} ${AB_SRC}/imlib ${AB_SRC}/lisp ${AB_SRC}/net)

# -fsigned-char: the engine was written for x86. No delete-null-pointer-checks:
# its Lisp calls methods on a NULL object and asks for that inside them.
# No strict aliasing: it reads files and packets through casts.
set(AB_ENGINE_OPTIONS
    -w -fsigned-char -fno-delete-null-pointer-checks -fno-strict-aliasing -fwrapv
    -DHAVE_CONFIG_H -DNO_CHECK
    -include ${AB_BASE}/port/ab_prefix.h
)
