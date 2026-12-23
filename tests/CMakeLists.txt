# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Catch2 3 REQUIRED)
include(Catch)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# AP-6.7a: in the WebAssembly build the Catch2 test listing runs at test time through the
# Node emulator (CROSSCOMPILING_EMULATOR), so the discovery mode there is PRE_TEST.
set(_fission_discovery "")
if(FISSION_WEB_CORE)
  set(_fission_discovery "DISCOVERY_MODE;PRE_TEST")
endif()

add_subdirectory(unit)
add_subdirectory(geometry)
add_subdirectory(naming)
add_subdirectory(layering)
if(NOT FISSION_WEB_CORE)
  # smoke and ui need Qt and the app, which the web core build does not have.
  add_subdirectory(smoke)
  add_subdirectory(ui)
endif()

# Source-level checks (license headers, kernel types and Qt only where allowed).
add_test(NAME license_headers
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/tools/check_spdx.py"
          "${CMAKE_SOURCE_DIR}")
add_test(NAME layer_includes
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/tools/check_layers.py"
          "${CMAKE_SOURCE_DIR}")

# License inventory of all third-party libraries (resolved from vcpkg.json without building).
get_filename_component(FISSION_VCPKG_ROOT "${CMAKE_TOOLCHAIN_FILE}/../../.." ABSOLUTE)
set(_licenses_py "${CMAKE_SOURCE_DIR}/scripts/tools/licenses.py")
add_test(NAME third_party_licenses
  COMMAND ${Python3_EXECUTABLE} "${_licenses_py}" check --vcpkg-root "${FISSION_VCPKG_ROOT}")
add_test(NAME third_party_notices_current
  COMMAND ${Python3_EXECUTABLE} "${_licenses_py}" notices --verify
          --vcpkg-root "${FISSION_VCPKG_ROOT}")
# Control: a GPL-2.0-only license in the inventory must be rejected.
add_test(NAME third_party_rejects_forbidden_license
  COMMAND ${Python3_EXECUTABLE} "${_licenses_py}" check --vcpkg-root "${FISSION_VCPKG_ROOT}"
          --inventory "${CMAKE_CURRENT_SOURCE_DIR}/licenses/forbidden-inventory.json"
          --expect-problem stb)

# The tests of the built app need the fission359 target and mostly Qt; the web core build
# (FISSION_WEB_CORE) has neither.
if(NOT FISSION_WEB_CORE)

# --version needs no window system and loads OpenCASCADE (proves the library setup).
add_test(NAME app_prints_version COMMAND fission359 --version)
set_tests_properties(app_prints_version PROPERTIES
  PASS_REGULAR_EXPRESSION "Fission359 [0-9]+\\.[0-9]+\\.[0-9]+ \\(OpenCASCADE [0-9]+\\.[0-9]+\\.[0-9]+\\)"
  TIMEOUT 30)

# Start the real app headless, render one frame and keep it as proof. On macOS with vcpkg's
# Qt (CI) the build tree's executable carries a private copy of the Qt libraries and cannot load
# Qt's QML plugins; there the same start is done on the finished package (CI job "Package").
set(_fission_run_app_in_tree ON)
# Sanitizer builds: fontconfig's own leak is ignored (tests/lsan.supp), and the program is much
# slower, so the start-time budget is relaxed there (the 3 s of the milestone are for release builds).
set(_fission_lsan_env "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/lsan.supp")
set(_fission_budget_env "")
if(FISSION_SANITIZE)
  set(_fission_budget_env "FISSION_STARTUP_BUDGET_MS=20000")
endif()
if(APPLE AND FISSION_QT_FROM_VCPKG)
  set(_fission_run_app_in_tree OFF)
endif()
if(_fission_run_app_in_tree)
  # The QML modules of Qt (QtQuick.Controls ...) live next to the Qt libraries; an application
  # that is not deployed yet has to be told where.
  set(_fission_qml_path "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_QML}")
  add_test(NAME app_opens_window
    COMMAND fission359 --smoke-test "${CMAKE_BINARY_DIR}/smoke-test.png")
  set_tests_properties(app_opens_window PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${_fission_qml_path};${_fission_lsan_env}"
    TIMEOUT 60)
endif()

endif()

# Rule 10 (AP-1.12): every tool and command has a hint, a tooltip sentence and synonyms.
add_test(NAME commands_complete
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/tools/check_commands.py"
          "${CMAKE_SOURCE_DIR}")

# Rule 5 (AP-1.12): every problem code of the core has a message in the catalogue.
add_test(NAME messages_complete
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/tools/check_messages.py"
          "${CMAKE_SOURCE_DIR}")

# AP-5.1: every mission speaks both languages, its conditions can be read, what it points at exists.
add_test(NAME missions_complete
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/tools/check_missions.py"
          "${CMAKE_SOURCE_DIR}")

# AP-5.4: the tiles of the start page and the gallery speak both languages, and what they lead to is
# there (or there is something instead).
add_test(NAME start_page_complete
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/tools/check_start.py"
          "${CMAKE_SOURCE_DIR}")

# AP-5.9: every motif says who made it and under which license, and is made of plain areas.
add_test(NAME motifs_complete
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/tools/check_motifs.py"
          "${CMAKE_SOURCE_DIR}")

# Pflege P15: every kind of step has a sentence in the recipe.
add_test(NAME recipe_sentences_complete
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/tools/check_sentences.py"
          "${CMAKE_SOURCE_DIR}")

# Texts: English in the source, German translation complete, nothing hard-coded (AP-0.8).
add_test(NAME translations_complete
  COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/tools/check_translations.py"
          "${CMAKE_SOURCE_DIR}")

# Everything from here on runs fission359 in a real window (Qt, display, packaged app).
if(NOT FISSION_WEB_CORE)

# The real window with a graphics device: needs a display, so on Linux it runs inside Xvfb with
# software OpenGL; on macOS the window system of the machine is used. Skipped without either.
set(_fission_gui_env "QSG_RHI_BACKEND=opengl;QT_QPA_PLATFORM=xcb;LIBGL_ALWAYS_SOFTWARE=1")
find_program(FISSION_XVFB_RUN xvfb-run)
set(_fission_gui_runner "")
if(APPLE)
  set(_fission_gui_env "FISSION_GUI_TEST=1")
elseif(FISSION_XVFB_RUN)
  set(_fission_gui_runner ${FISSION_XVFB_RUN} -a -s "-screen 0 1280x800x24")
endif()
set(_fission_native_menu_flag "")
if(APPLE)
  set(_fission_native_menu_flag --native-menu-bar)
endif()
# P22: the window tests also run on macOS in the CI, against the finished package (it carries the
# QML plugins that the build tree lacks). FISSION_APP_UNDER_TEST is the path of the executable
# inside the .app; only the CI sets it, so a local run on a Mac never opens a window.
set(FISSION_APP_UNDER_TEST "" CACHE FILEPATH
  "Executable inside a packaged .app: registers the window tests (app_*) on macOS against it")
set(_fission_app_exe "$<TARGET_FILE:fission359>")
set(_fission_run_window_tests OFF)
if(APPLE AND FISSION_APP_UNDER_TEST)
  if(NOT EXISTS "${FISSION_APP_UNDER_TEST}")
    message(FATAL_ERROR "FISSION_APP_UNDER_TEST does not exist: ${FISSION_APP_UNDER_TEST}")
  endif()
  set(_fission_app_exe "${FISSION_APP_UNDER_TEST}")
  set(_fission_run_window_tests ON)
elseif(_fission_run_app_in_tree AND (APPLE OR FISSION_XVFB_RUN))
  set(_fission_run_window_tests ON)
endif()
if(_fission_run_window_tests)
  foreach(_theme dark light)
    add_test(NAME app_window_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-${_theme}.png" --theme ${_theme}
              --language de --size 1280x800)
    set_tests_properties(app_window_${_theme} PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 FIXTURES_SETUP window_${_theme})
    add_test(NAME app_window_${_theme}_matches_design
      COMMAND fission_screenshot_check "${CMAKE_BINARY_DIR}/window-${_theme}.png" ${_theme} --expect-3d
              ${_fission_native_menu_flag}
              --reference "${CMAKE_CURRENT_SOURCE_DIR}/reference/mockup-${_theme}.png")
    set_tests_properties(app_window_${_theme}_matches_design PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen" FIXTURES_REQUIRED window_${_theme} TIMEOUT 60)
  endforeach()
  # AP-1.5: the shape gallery opens, shapes are put down (also as hole, also lettering) through
  # the calls the tiles make, and the window still draws.
  add_test(NAME app_shape_gallery
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-gallery.png" --language en --size 1280x800
            --show-shapes --simulate "put:sphere;drop:box,640,420;puthole:cylinder;put:text;put:star;put:box;type:50,tab,20,tab,4,enter")
  set_tests_properties(app_shape_gallery PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90)
  # A handle can be held and pulled: the real mouse path of the window, in small moves. These two
  # run alone: on a shared screen (macOS) a window of another test that opens meanwhile takes the
  # focus, and a drag whose grab is taken away ends where it is (as it should). Before the
  # fix the dot was rebuilt after every millimetre, the pointer lost it and the width stopped at 23.
  add_test(NAME app_handle_drag
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-handle-drag.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "tool:size;put:box;grab:width,120,0,12;expect:width,45")
  set_tests_properties(app_handle_drag PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-1.11f: the same drag with the classic style of handles (squares); same values, same commands.
  add_test(NAME app_handle_drag_classic
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-handle-drag-classic.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "setpref:handleStyle,classic;tool:size;put:box;grab:width,120,0,12;expect:width,45")
  set_tests_properties(app_handle_drag_classic PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # Pulled far beyond the edge of the view the handle must stay with the pointer: it once vanished
  # under it, the drag was thrown away and the handles were gone.
  add_test(NAME app_handle_drag_far
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-handle-far.png" --language en --size 1280x800
            --camera=-30,36,300 --simulate "tool:size;put:box;grab:width,900,0,30;expect:width,100")
  set_tests_properties(app_handle_drag_far PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-1.6a: the gizmo of the tool "Move" is pulled along X and across the bed with the real mouse
  # path of the window. The new box lands at (-30, -30); both pulls go towards plus.
  add_test(NAME app_gizmo_move
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-gizmo-move.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "put:box;gizmo:x,100,0,10;expect:x,-20;gizmo:free,0,-60,8;expect:y,-20")
  set_tests_properties(app_gizmo_move PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # Feedback 2026-10-18: the depth could not be dragged when looking at the front, and a size
  # pulled smaller than possible stayed big. Seen nearly from the front, the depth handle points
  # at the viewer and is dragged on the screen; pulled far below zero, the width stops at the
  # smallest it can be.
  add_test(NAME app_handle_drag_front
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-handle-front.png" --language en --size 1280x800
            --camera=0,8,220 --simulate "tool:size;put:box;grab:depth,0,60,10;expect:depth,30;grab:width,-400,0,10;near:width,1")
  set_tests_properties(app_handle_drag_front PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-1.6b: a ring of the tool "Rotate" is taken and turned with the real mouse path of the
  # window, in steps of 15 degrees: once round Z and then round X seen from the side (a body that
  # was spun 90 degrees round Z and is then tipped about the X axis of the bed ends with the tip
  # in its Y value), once round X seen from straight above, where the ring is edge on and goes by
  # the pointer along it on screen.
  add_test(NAME app_ring_turn
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-ring-turn.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "tool:rotate;put:box;ring:z,90,12;near:rotZ,90;ring:x,-45,12;least:rotY,45")
  set_tests_properties(app_ring_turn PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # P2: a click on empty ground closes the open shape gallery.
  add_test(NAME app_gallery_closes_on_empty_click
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-gallery-closes.png" --language en
            --size 1280x800 --simulate "flyout:shapes;expectflyout:shapes;click:900,650;expectflyout:")
  set_tests_properties(app_gallery_closes_on_empty_click PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  add_test(NAME app_ring_turn_edge_on
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-ring-edge.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "tool:rotate;put:box;ring:x,60,10;least:rotX,15")
  set_tests_properties(app_ring_turn_edge_on PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # The size handles of a turned body go with it and still change their value.
  add_test(NAME app_turned_body_handles
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-turned-handles.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "tool:size;put:box;type:20,tab,20,tab,50,enter;tool:rotate;ring:y,45,8;ring:z,30,8;tool:size;grab:height,0,-60,8;least:height,56")
  set_tests_properties(app_turned_body_handles PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # The corner squares of the tool Size (AP-1.6b2) make a body larger in all directions alike:
  # pulled with a real mouse, then pulled again and 200 typed instead.
  add_test(NAME app_corner_scale
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-corner-scale.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "tool:size;put:box;corner:1,60,40,10;least:width,22;least:height,22;corner:1,30,20,6,hold;type:200,enter;least:height,44")
  set_tests_properties(app_corner_scale PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # A sphere (the corner floats beside it), a turned box, and a box seen from the front and from
  # straight above: the corner nearest the viewer points almost at the eye, it still pulls.
  add_test(NAME app_corner_scale_round_turned
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-corner-round.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "tool:size;put:sphere;corner:1,50,30,10;least:radius,11;tool:rotate;put:box;ring:z,30,8;tool:size;corner:1,40,25,8;least:width,22;near:rotZ,30")
  set_tests_properties(app_corner_scale_round_turned PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # Pflege T7: two tabs; the keys for the next and the previous tab change the tab shown. (The
  # keys Cmd+Shift+] and [ cannot be played back reliably as synthetic key events.)
  if(APPLE)
    set(_fission_next_tab_key "Meta+Tab")
    set(_fission_prev_tab_key "Meta+Shift+Tab")
  else()
    set(_fission_next_tab_key "Ctrl+PgDown")
    set(_fission_prev_tab_key "Ctrl+PgUp")
  endif()
  add_test(NAME app_tab_keys
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-tab-keys.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "put:box;menu:new;expecttab:1,2;key:${_fission_prev_tab_key};expecttab:0,2;key:${_fission_next_tab_key};expecttab:1,2;menu:prevtab;expecttab:0,2")
  set_tests_properties(app_tab_keys PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # Pflege P19: "Change value" under the problem of a step puts the cursor into the field the
  # problem is about (a box with width 0).
  add_test(NAME app_problem_change_value
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-problem-change-value.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "put:box;value:width,0;clickitem:recipeRow_0;clickitem:problemBadge;clickitem:problemAction_editValue;expectfocus:width;key:7;key:Return;near:width,7")
  set_tests_properties(app_problem_change_value PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-2.11c: the section view comes from the menu, cuts away the +X side, swaps its side and goes
  # off again (a view setting only: no undo step).
  add_test(NAME app_section
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-section.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "expectsection:off;menu:section;expectsection:x;clickitem:sectionFlip;expectsection:-x;menu:section;expectsection:off")
  set_tests_properties(app_section PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-2.3h: a rectangle is drawn and chosen as an area; its arrow is pressed and pulled: the area
  # becomes a body at once and the pull goes on at the arrow of the new step (no tool chosen).
  add_test(NAME app_region_arrow_pull
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-region-arrow-pull.png" --language en --size 1280x800
            --camera=35,35,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchtool.rectangle;sketchclickmm:-40,-20;sketchclickmm:40,20;key:Escape;sketchclickmm:0,0;expectsketchregions:1,selected;pullitem:regionGripKnob,0,-60,6;expectsketch:idle;recipe:box,sketch,extrude;least:distance,12")
  set_tests_properties(app_region_arrow_pull PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-3.2b: the print check opens from the menu, checks the box in the background (the traffic
  # light is there) and closes again.
  add_test(NAME app_printcheck
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-printcheck.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "put:box;menu:printcheck;wait:2500;clickitem:printCheckLight;clickitem:printCheckAgain;wait:1500;clickitem:printCheckClose")
  set_tests_properties(app_printcheck PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-3.2b2: hollowed with 0.4 mm the box is not ready to print, and the heat map shows its wall in
  # red; the colours go with the card.
  foreach(_theme dark light)
    add_test(NAME app_printcheck_heat_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-printcheck-heat-${_theme}.png" --language de --size 1280x800
              --theme ${_theme} --camera=-35,35,120
              --simulate "menu:selectnone;menu:shell;clickmm:0,0,20;recipe:box,shell;type:0.4,enter;near:thickness,0.4;menu:printcheck;wait:2500;expecttext:printCheckSummary,nicht druckbereit;expectheat:off;clickitem:segment_wall;expectheat:0,-10,10,#b3261e;clickitem:segment_overhang;expectheat:0,-10,10,#2b66b8;clickitem:printCheckClose;expectheat:off;menu:printcheck;wait:2500;expectheat:off;clickitem:segment_wall;expectheat:0,-10,10,#b3261e")
    set_tests_properties(app_printcheck_heat_${_theme} PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  endforeach()
  # AP-3.2d: hollowed with 0.4 mm: red. The solution sets the wall to that of the printer: green, with
  # the heat map of the new shape. One undo brings the thin wall back.
  foreach(_theme dark light)
    add_test(NAME app_printcheck_solve_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-printcheck-solve-${_theme}.png" --language de --size 1280x800
              --theme ${_theme} --camera=-35,35,120
              --simulate "menu:selectnone;menu:shell;clickmm:0,0,20;recipe:box,shell;type:0.4,enter;near:thickness,0.4;menu:printcheck;wait:2500;clickitem:segment_wall;expectheat:0,-10,10,#b3261e;clickitem:printCheckSolve0;wait:2500;near:thickness,0.8;expecttext:printCheckSummary,Druckbereit;expectheat:0,-10,10,#7db8ee;menu:undo;wait:2500;near:thickness,0.4;expecttext:printCheckSummary,nicht druckbereit;menu:redo;wait:2500;near:thickness,0.8;expecttext:printCheckSummary,Druckbereit;expectheat:0,-10,10,#7db8ee")
    set_tests_properties(app_printcheck_solve_${_theme} PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  endforeach()
  # AP-3.2, AP-3.6c, AP-3.7: from a finding to the finished result, and back with one undo. A bowl on
  # its round side is laid on its flat one; a box longer than the bed is split.
  add_test(NAME app_printcheck_orient
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-printcheck-orient.png" --language de --size 1280x800
            --theme light --camera=35,30,220
            --simulate "put:hemisphere;value:rotX,180;menu:printcheck;wait:2500;expecttext:printCheckSummary,mit Warnungen;clickitem:printCheckSolve0;wait:2500;clickitem:orientationApply0;wait:3000;expectundo:orientBody;expecttext:printCheckSummary,Druckbereit;menu:undo;wait:2500;near:rotX,180;expecttext:printCheckSummary,mit Warnungen")
  add_test(NAME app_printcheck_split
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-printcheck-split.png" --language de --size 1280x800
            --theme dark --camera=35,30,600
            --simulate "recipestep:0;value:width,400;menu:printcheck;wait:2500;expecttext:printCheckSummary,nicht druckbereit;clickitem:printCheckSolve0;wait:3000;recipe:box,split,place,place;expectundo:splitForPrint;expecttext:printCheckSummary,mit Warnungen;menu:undo;wait:2500;recipe:box;expecttext:printCheckSummary,nicht druckbereit;menu:redo;wait:3000;recipe:box,split,place,place")
  set_tests_properties(app_printcheck_orient app_printcheck_split PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-3.6c: a load on the top face: the arrow stands there, is turned round, taken away and set
  # again; the suggestions carry a picture. Laid down by the first one, the arrow lies too.
  foreach(_theme dark light)
    add_test(NAME app_orientation_load_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-orientation-load-${_theme}.png" --language de --size 1280x800
              --theme ${_theme} --camera=-35,25,330
              --simulate "recipestep:0;value:height,60;menu:selectnone;clickmm:0,0,60;menu:printorientation;wait:2500;expecttext:orientationLoadText,Hängt etwas;clickitem:orientationSetLoad;wait:2500;expecttext:orientationLoadText,Der Pfeil;clickitem:loadArrowRemove;expecttext:orientationLoadText,Hängt etwas;clickitem:orientationSetLoad;wait:2500;clickitem:loadArrowFlip;expecttext:orientationLoadText,Der Pfeil;clickitem:orientationApply0;wait:3000;expectundo:orientBody;expecttext:orientationLoadText,Der Pfeil;menu:undo;wait:3000;expecttext:orientationLoadText,Der Pfeil")
    set_tests_properties(app_orientation_load_${_theme} PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  endforeach()
  # AP-3.6: a drilled and a combined body have no turn of their own; laid down, they get a step.
  add_test(NAME app_orientation_drilled
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-orientation-drilled.png" --language de --size 1280x800
            --theme dark --camera=-35,25,330
            --simulate "recipestep:0;value:height,60;value:depth,10;puthole:cylinder;value:x,0;value:y,0;value:z,-5;value:radius,3;value:height,80;wait:500;menu:selectnone;recipe:box,cylinder,combine;menu:printorientation;wait:2500;clickitem:orientationApply0;wait:3000;expectundo:orientBody;recipe:box,cylinder,combine,place;menu:undo;wait:1500;recipe:box,cylinder,combine;menu:redo;wait:2500;recipe:box,cylinder,combine,place")
  add_test(NAME app_orientation_combined
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-orientation-combined.png" --language de --size 1280x800
            --theme light --camera=-35,25,330
            --simulate "recipestep:0;value:height,60;value:depth,10;put:cylinder;value:x,0;value:y,0;value:z,60;value:radius,4;value:height,15;selectall;menu:merge;recipe:box,cylinder,combine;menu:printorientation;wait:2500;clickitem:orientationApply0;wait:3000;expectundo:orientBody;recipe:box,cylinder,combine,place;expecttext:orientationFine,Er liegt schon gut")
  # AP-3.6e: the hole of the body that was laid down lies with it; its arrow moves it as seen.
  add_test(NAME app_orientation_hole
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-orientation-hole.png" --language de --size 1280x800
            --theme light --camera=-35,25,200
            --simulate "recipestep:0;value:height,60;value:depth,10;puthole:cylinder;value:x,0;value:y,0;value:z,-5;value:radius,3;value:height,80;wait:500;menu:selectnone;menu:printorientation;wait:2500;clickitem:orientationApply0;wait:3000;clickitem:orientationClose;recipestep:1;expect:x,0;gizmo:x,40,0,10;wait:500;expectundo:moveBody;recipe:box,cylinder,combine,place")
  set_tests_properties(app_orientation_hole app_orientation_drilled app_orientation_combined PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-3.6b: the print orientation card opens from the menu for a tall box and closes again.
  add_test(NAME app_orientation
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-orientation.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "put:box;menu:printorientation;wait:2500;clickitem:orientationClose")
  set_tests_properties(app_orientation PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-2.11b: the grip of the section view is pulled along the plane's axis: the plane leaves
  # the middle of the cube.
  add_test(NAME app_section_grip
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-section-grip.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "expectsection:off;menu:section;expectsection:x;dragitem:sectionGripKnob,40;expectplanemoved;expectsection:x")
  set_tests_properties(app_section_grip PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # pflege P24: the side columns are dragged wider, the right one is folded away and brought back
  # (button in its head, button on the strip, menu entry); all of it lands in the settings.
  add_test(NAME app_side_columns
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-side-columns.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "setpref:leftPanelWidth,0;setpref:rightPanelWidth,0;setpref:rightPanelOpen,true;dragitem:leftPanelGrip,80;expectpref:leftPanelWidth,328;dragitem:rightPanelGrip,-60;expectpref:rightPanelWidth,360;clickitem:rightPanelCollapse;expectpref:rightPanelOpen,false;clickitem:rightPanelExpand;expectpref:rightPanelOpen,true;menu:rightpanel;expectpref:rightPanelOpen,false;menu:rightpanel;expectpref:rightPanelOpen,true")
  set_tests_properties(app_side_columns PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-2.12c: a sketch on a helper plane. The helper plane (a step after the box) is chosen for a
  # new sketch (the plane is first put on the bed, so that the drawing clicks by millimetres land
  # on it), a rectangle is drawn; then the distance of the helper plane is typed (one undo step
  # "setValue"): the sketch holds the plane as a reference, so it follows.
  add_test(NAME app_sketch_on_helper_plane
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-on-helper-plane.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "menu:helperPlane;recipe:box,helperPlane;value:distance,0;menu:sketch;expectsketch:picking;expecthint:helper plane;sketchpickplane:2;expectsketch:active;expectsketchplane:helper;menu:sketchtool.rectangle;sketchclickmm:-10,-10;sketchclickmm:10,10;key:Escape;expectsketchregions:1,none;menu:sketchdone;expectsketch:idle;recipe:box,helperPlane,sketch;recipestep:1;value:distance,25;expectundo:setValue")
  set_tests_properties(app_sketch_on_helper_plane PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.6b: the tool "Hollow out" with nothing chosen: a click on the box hollows it with the
  # top open, a click on the front face moves the opening there, Shift+click opens the right face
  # too (one undo step each), the wall is typed, and after Esc a click changes nothing.
  add_test(NAME app_shell_tool
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-shell-tool.png" --language en --size 1280x800
            --camera=-35,35,120 --simulate "menu:selectnone;menu:shell;expecthint:Click the body to hollow;clickmm:0,0,20;recipe:box,shell;expectundo:shellBody;near:thickness,2;clickmm:0,-10,10;expecthint:left open now;expectundo:editOpenFaces;shiftclickmm:10,0,10;expecthint:opened too;expectundo:editOpenFaces;type:3,enter;near:thickness,3;expectundo:setValue;key:Escape;clickmm:10,0,2;expectundo:setValue")
  set_tests_properties(app_shell_tool PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.6b: the front face of a box is drafted; the arc grip is pulled, a typed angle takes its
  # place, and the top face becomes the neutral plane (chosen in the panel, then in the view).
  add_test(NAME app_draft_angle_grip
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-draft-angle-grip.png" --language en --size 1280x800
            --camera=0,50,120 --simulate "menu:selectnone;clickmm:0,-10,10;menu:draft;recipe:box,draft;near:angle,3;grab:angle,0,-40;least:angle,5;expectundo:setValue;type:7,enter;near:angle,7;clickitem:neutralPick;expecthint:Click a flat face;clickmm:0,0,20;expecthint:tilt about this face;expectundo:setDatum;near:angle,7")
  set_tests_properties(app_draft_angle_grip PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.5d: the pointer rests on the left top edge (filter "edge"), the round grip is pressed and
  # pulled into the body: one move makes the rounding and makes it larger than the 2 mm it starts
  # with.
  add_test(NAME app_edge_grip_drag
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-edge-grip-drag.png" --language en --size 1280x800
            --camera=0,90,120 --simulate "menu:selectnone;filter:edge;hovermm:-10,0,20;knob:30,30,6;least:radius,3;expectundo:setValue")
  set_tests_properties(app_edge_grip_drag PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-2.5b: an upright view of a box; its left top edge is chosen and rounded, then, with the
  # step chosen in the recipe, Shift+click on the right top edge takes that one in (one undo
  # step "editEdges"), and undo takes it out again.
  add_test(NAME app_fillet_edit_edges
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-fillet-edit-edges.png" --language en --size 1280x800
            --camera=0,90,120 --simulate "clickmm:-10,0,20;menu:round;recipe:box,fillet;recipestep:1;shiftclickmm:10,0,20;expecthint:Edge added;expectundo:editEdges;menu:undo;expectundo:roundEdges")
  set_tests_properties(app_fillet_edit_edges PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.12c: a helper plane is made from the menu (a step without a body); its switch hides the
  # square in the view (one undo step).
  add_test(NAME app_helper_plane
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-helper-plane.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "menu:helperPlane;recipe:box,helperPlane;clickitem:helperPlaneShown;expectundo:setText")
  set_tests_properties(app_helper_plane PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-2.8b: a row and a circle of the chosen body from the menu: one step each, one undo step.
  add_test(NAME app_pattern
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-pattern.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "selectall;menu:patternLinear;recipe:box,pattern;expectundo:pattern;menu:undo;recipe:box;selectall;menu:patternCircular;recipe:box,pattern;expectundo:pattern")
  set_tests_properties(app_pattern PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-4.7: the gallery "Decorate": a pattern waits for its face, the dice, bars too thin are put
  # right with one click in the recipe.
  add_test(NAME app_hole_pattern
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-hole-pattern.png" --language de --size 1280x800
            --camera=20,55,190 --simulate "search:waben,menu.perforate;search:knurl,menu.knurl;menu:selectnone;flyout:decorate;clickitem:decor_voronoi;clickmm:3,3,20;recipe:box,perforate;expectundo:perforateFace;clickitem:rollSeed;expectundo:setValue;clickitem:decorWay_honeycomb;tool:size;grab:cellSize,8,16;least:cellSize,9;expectundo:setValue;recipe:box,perforate")
  set_tests_properties(app_hole_pattern PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # macOS has these menus at the top of the screen, not in the window.
  if(NOT APPLE)
    # The menu "Body" with real clicks in a small window: into a submenu, down to its last entry.
    add_test(NAME app_body_menu
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-body-menu.png" --language de --size 1000x700
              --camera=35,35,200 --simulate "clickitem:menubar_3;expectbelow:menuentry_hole,menuentry_dropToBed,menuentry_seatOnFace,menuentry_combine,menuentry_modify,menuentry_repeat,menuentry_deform,menuentry_helpers;clickitem:menuentry_helpers;clickitem:menuentry_helperPoint;recipe:box,helperPoint;menu:undo;selectall;clickitem:menubar_3;clickitem:menuentry_dropToBed;clickitem:menubar_3;clickitem:menuentry_modify")
    # ... and a submenu longer than the window scrolls. The entries for exact bodies say why they
    # are greyed on a free-form one.
    add_test(NAME app_body_menu_small
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-body-menu-small.png" --language de --size 640x480
              --camera=35,35,200 --simulate "selectall;menu:deform.twist;recipe:box,deform;clickitem:menubar_3;clickitem:menuentry_modify;clickitem:menuentry_shell;expecthint:frei geformt;clickitem:menubar_3;clickitem:menuentry_modify;clickitem:menuentry_fitTest;wait:800;clickitem:menubar_3;clickitem:menuentry_modify")
    set_tests_properties(app_body_menu app_body_menu_small PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  endif()
  # A greyed tile of the gallery says why: nothing is chosen, then a free-form body.
  add_test(NAME app_decorate_reasons
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-decorate-reasons.png" --language de --size 1000x700
            --camera=20,55,110 --simulate "menu:selectnone;flyout:decorate;clickitem:decorate_deform.twist;expecthint:Wähle zuerst;recipe:box;selectall;clickitem:decorate_deform.twist;recipe:box,deform;expectflyout:;flyout:decorate;clickitem:decor_circles;expecthint:frei geformt;recipe:box,deform")
  set_tests_properties(app_decorate_reasons PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  add_test(NAME app_decorate_gallery
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-decorate-gallery.png" --language de --size 1280x800
            --camera=20,55,110 --simulate "menu:selectnone;flyout:decorate;clickitem:decor_diamonds")
  set_tests_properties(app_decorate_gallery PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-3.1: a body close to the build height shows the frame of the build volume; a low one does not.
  add_test(NAME app_build_height
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-build-height.png" --language de --size 1280x800
            --camera=30,20,900 --simulate "selectall;set:height,240;expect:height,240;menu:selectnone;wait:1500")
  set_tests_properties(app_build_height PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-4.7d: a surface structure waits for its face; the body is free-form then, another structure
  # is one click, and too deep a one is put right with one click. A ball cannot take one.
  add_test(NAME app_surface_structure
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-surface-structure.png" --language de --size 1280x800
            --camera=20,55,90 --simulate "search:maserung,menu.texture;menu:selectnone;flyout:decorate;clickitem:decor_textureWood;clickmm:3,3,20;recipe:box,texture;expectundo:textureFace;expecthint:frei geformt;clickitem:rollSeed;expectundo:setValue;clickitem:decorWay_leather;wait:600;clickitem:decorWay_hammered;tool:size;wait:1500;grab:structureSize,6,12;least:structureSize,5;expectundo:setValue;recipe:box,texture")
  add_test(NAME app_surface_structure_round
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-surface-structure-round.png" --language en --size 1280x800
            --camera=20,30,90 --simulate "selectall;menu:delete;put:cylinder;wait:300;menu:selectnone;clickmm:0,-10,10;menu:texture;recipe:cylinder,texture;expectundo:textureFace;near:depth,0.6")
  add_test(NAME app_surface_structure_gallery
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-surface-structure-gallery.png" --language de --size 1280x800
            --camera=20,30,110 --simulate "selectall;menu:delete;put:sphere;wait:300;menu:selectnone;clickmm:0,-10,10;flyout:decorate;clickitem:decor_textureWaves;expecthint:verzerrt;recipe:sphere")
  set_tests_properties(app_surface_structure app_surface_structure_round app_surface_structure_gallery PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-4.4b: text on a face. Raised: the tile, then the face, words typed over "Text", the grips.
  # Engraved on a wall: over the menu.
  add_test(NAME app_emboss_text
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-emboss-text.png" --language de --size 1280x800
            --camera=20,55,120 --simulate "search:namensschild,kit.nameSign;search:prägen,menu.embossText;search:gravieren,menu.engraveText;menu:selectnone;flyout:decorate;clickitem:decor_textEmboss;clickmm:3,3,20;recipe:box,emboss;expectundo:embossText;near:height,0.8;typetext:LENA;clickitem:textAlign;tool:size;value:size,5;grab:u,12,0;least:u,0.5;expectundo:setValue;grab:height,0,-30,6;least:height,1;recipe:box,emboss")
  add_test(NAME app_engrave_text
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-engrave-text.png" --language en --size 1280x800
            --camera=15,20,90 --simulate "search:engraving,menu.engraveText;menu:selectnone;clickmm:3,-10,14;menu:engraveText;recipe:box,emboss;expectundo:engraveText;near:height,0.4;value:height,25;value:height,1;value:textBend,60;tool:size;near:height,1;recipe:box,emboss")
  # Pulled down, the height only grows once the letters are through the face: engraved then.
  add_test(NAME app_emboss_pull_through
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-emboss-pull-through.png" --language de --size 1280x800
            --camera=20,55,120 --simulate "menu:selectnone;flyout:decorate;clickitem:decor_textEmboss;clickmm:3,3,20;near:height,0.8;tool:size;grab:height,0,45,8;least:height,1.5;expectundo:setValue;recipe:box,emboss")
  # AP-4.4c, "2026 on the cup": the tile, then the outside of a tube; the words go round.
  add_test(NAME app_emboss_cup
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-emboss-cup.png" --language de --size 1280x800
            --camera=20,20,230 --simulate "selectall;menu:delete;put:tube;wait:300;value:radius,30;value:height,60;value:wall,4;menu:selectnone;flyout:decorate;clickitem:decor_textEmboss;clickmm:0,-30,30;recipe:tube,emboss;expectundo:embossText;near:height,0.8;typetext:2026;tool:size;value:size,14;value:height,2;menu:selectnone;expectundo:setText;step:1;grab:u,40,0;least:u,1;recipe:tube,emboss")
  # AP-4.4e: the tile, the face, then the file; round a cylinder through the menu.
  add_test(NAME app_emboss_logo
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-emboss-logo.png" --language de --size 1280x800
            --camera=20,55,120 --simulate "search:firmenlogo,menu.embossLogo;menu:selectnone;flyout:decorate;clickitem:decor_logoEmboss;clickmm:3,3,20;import:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/drawings/badge.svg;recipe:box,emboss;expectundo:embossLogo;near:height,0.8;expecthint:Logo;value:size,12;grab:u,12,0;least:u,0.5;clickitem:otherLogo;import:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/drawings/crown.svg;expecthint:Logo;expectundo:replaceFile;recipe:box,emboss")
  add_test(NAME app_emboss_logo_round
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-emboss-logo-round.png" --language en --size 1280x800
            --camera=20,20,230 --simulate "selectall;menu:delete;put:tube;wait:300;value:radius,30;value:height,60;value:wall,4;menu:selectnone;clickmm:0,-30,30;menu:embossLogo;import:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/drawings/badge.svg;recipe:tube,emboss;expectundo:embossLogo;value:size,36;value:height,2;near:height,2;recipe:tube,emboss")
  set_tests_properties(app_emboss_logo app_emboss_logo_round PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  set_tests_properties(app_emboss_text app_engrave_text app_emboss_pull_through app_emboss_cup PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-4.4d, flow C step 4: "2026" engraved in a ball.
  add_test(NAME app_engrave_ball
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-engrave-ball.png" --language de --size 1280x800
            --camera=0,15,130 --simulate "selectall;menu:delete;put:sphere;wait:300;value:radius,20;menu:selectnone;flyout:decorate;clickitem:decor_textEngrave;clickmm:0,-20,20;recipe:sphere,emboss;expectundo:engraveText;expecthint:frei geformt;typetext:2026;tool:size;value:size,9;value:height,1;near:height,1;menu:selectnone;expectundo:setText;recipe:sphere,emboss")
  set_tests_properties(app_engrave_ball PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-4.7: grip grooves on a cylinder: the face first, then the tile.
  add_test(NAME app_grip_grooves
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-grip-grooves.png" --language en --size 1280x800
            --camera=20,30,110 --simulate "selectall;menu:delete;put:cylinder;wait:300;menu:selectnone;clickmm:0,-10,10;flyout:decorate;clickitem:decor_knurlDiamond;recipe:cylinder,knurl;expectundo:knurlFace;near:depth,0.6")
  set_tests_properties(app_grip_grooves PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-4.9: the kaleidoscope for bodies: one step, one undo step, the grip changes the number.
  add_test(NAME app_kaleidoscope
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-kaleidoscope.png" --language en --size 1280x800
            --camera=35,35,300 --simulate "search:mandala,menu.kaleidoscope;search:rosette,menu.kaleidoscope;selectall;menu:kaleidoscope;recipe:box,kaleidoscope;expectundo:kaleidoscope;grab:count,0,-40,6;least:count,7;clickitem:kaleidoscopeMirrored;recipe:box,kaleidoscope")
  set_tests_properties(app_kaleidoscope PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-4.9: the menu of the kaleidoscope fits into a small window, down to the last number field.
  add_test(NAME app_sketch_kaleidoscope_menu
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-kaleidoscope-menu.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;clickitem:sketchWays_kaleidoscope;clickitem:sketchWay_kaleidoscope_4;expectundo:setSketchKaleidoscope;clickitem:sketchWays_kaleidoscope;clickitem:kaleidoNumber;clickitem:kaleidoCentreV")
  set_tests_properties(app_sketch_kaleidoscope_menu PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-4.9: a snowflake: six mirrored segments, three lines from border to border, the closed area
  # is chosen and pulled into a body; undo takes the body away, redo brings it back.
  add_test(NAME app_sketch_snowflake
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-snowflake.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchtool.kaleidoscope;clickitem:sketchWays_kaleidoscope;clickitem:sketchWay_kaleidoscope_6;expectundo:setSketchKaleidoscope;menu:sketchtool.line;sketchclickmm:45,0;sketchclickmm:25,5;sketchclickmm:34,12;sketchclickmm:17.32,10;key:Escape;key:Escape;expectsketchtool:;expectsketchelements:line=3;expectsketchregions:1,none;sketchclickmm:0,0;expectsketchregions:1,selected;key:Return;expectsketch:idle;recipe:box,sketch,extrude;expectundo:extrude;menu:undo;recipe:box,sketch;menu:redo;recipe:box,sketch,extrude")
  set_tests_properties(app_sketch_snowflake PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.8c: a mirror image of the chosen body from the menu: one step with its bodies, one undo.
  add_test(NAME app_mirror
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-mirror.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "selectall;menu:mirror;recipe:box,mirror,place,place;expectundo:mirror;menu:undo;recipe:box")
  set_tests_properties(app_mirror PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # Pflege P10: the keys + and - zoom the 3D view towards its centre by 20 % each (the camera
  # distance gets smaller, then larger again).
  add_test(NAME app_keyboard_zoom
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-keyboard-zoom.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "markcamera;key:+;expectcamera:closer;markcamera;key:-;key:-;expectcamera:farther")
  set_tests_properties(app_keyboard_zoom PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-1.8 criterion 1, rule 2: a wrong text in the value bubble is not taken, the bubble stays
  # open and says why; Esc takes everything back: the value stays and no new step appears.
  add_test(NAME app_bubble_wrong_input
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-bubble-wrong-input.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "put:box;tool:size;expectundo:addFeature;type:Breitee,enter;expectbubble:Breitee;type:esc;near:width,20;expectundo:addFeature")
  set_tests_properties(app_bubble_wrong_input PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # pflege.md P1: pull the radius of a sphere, do other work, undo twice (the menu entry Undo):
  # the radius is 10 again. A wrong value in `near` must turn this red.
  add_test(NAME app_sphere_radius_undo
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sphere-radius-undo.png" --language en --size 1280x800
            --camera=35,35,200 --simulate "tool:size;put:sphere;grab:radius,60,0,30;least:radius,11;put:box;menu:undo;menu:undo;step:1;near:radius,10")
  set_tests_properties(app_sphere_radius_undo PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  add_test(NAME app_corner_scale_front
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-corner-front.png" --language en --size 1280x800
            --camera=0,5,200 --simulate "tool:size;put:box;corner:1,40,-20,8;least:width,21")
  set_tests_properties(app_corner_scale_front PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  add_test(NAME app_corner_scale_top
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-corner-top.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "tool:size;put:box;corner:1,40,30,8;least:width,21")
  set_tests_properties(app_corner_scale_top PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-1.7b, Ablauf D step 2 (rule 13): a cylinder "as hole" put down on a box cuts it at once,
  # without anything being grouped: the recipe has exactly box, cylinder and the cut.
  add_test(NAME app_flow_d_hole
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-flow-d-hole.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "hover:10,10;hover:10,10;drophole:cylinder,366,341;recipe:box,cylinder,combine")
  set_tests_properties(app_flow_d_hole PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-1.7b, Ablauf D step 3: the ghost of the hole is pulled along X with the real mouse path;
  # the cut stays (the hole is still in the box), and it is no new step "group".
  add_test(NAME app_flow_d_hole_move
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-flow-d-hole-move.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "hover:10,10;hover:10,10;drophole:cylinder,366,341;step:1;gizmo:x,12,0,8;recipe:box,cylinder,combine")
  set_tests_properties(app_flow_d_hole_move PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-1.7d: two chosen bodies are merged through the menu Body; the recipe gets one step.
  add_test(NAME app_combine_menu
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-combine-menu.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "put:cylinder;selectall;menu:merge;recipe:box,cylinder,combine")
  set_tests_properties(app_combine_menu PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-4.1b2/b3: a free-form body from a project file. Each test works on a copy of its own:
  # the program saves an opened project into its file when it quits.
  # A tool that needs exact edges says why it cannot (after merging: before which step it could), and
  # a hole cuts the body live.
  add_test(NAME app_free_body
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-free-body.png" --language en --size 1280x800
            --camera=35,30,160 --simulate "open:${CMAKE_BINARY_DIR}/app_free_body.fission;recipe:importMesh,cylinder;clickitem:bodyRow_0;menu:shell;expecthint:Hollowing out needs exact faces;clickitem:context_round;expecthint:Rounding needs exact edges;recipe:importMesh,cylinder;selectall;menu:merge;recipe:importMesh,cylinder,combine;menu:drillHole;expecthint:As hole;menu:round;expecthint:step 3;menu:undo;recipe:importMesh,cylinder;clickitem:bodyRow_1;menu:hole;recipe:importMesh,cylinder,combine;clickitem:bodyRow_2")
  # It is moved by its handles, and back with undo.
  add_test(NAME app_free_body_move
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-free-body-move.png" --language en --size 1280x800
            --camera=35,30,160 --simulate "open:${CMAKE_BINARY_DIR}/app_free_body_move.fission;clickitem:bodyRow_0;gizmo:x,12,0,8;expectundo:moveBody;menu:undo;near:x,-10")
  # It is turned and made larger by its handles.
  add_test(NAME app_free_body_turn_size
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-free-body-turn-size.png" --language en --size 1280x800
            --camera=35,30,160 --simulate "open:${CMAKE_BINARY_DIR}/app_free_body_turn_size.fission;clickitem:bodyRow_0;tool:rotate;ring:z,45,12;tool:size;corner:1,40,30,8;least:scale,1.05;near:rotZ,45")
  foreach(_test IN ITEMS app_free_body app_free_body_move app_free_body_turn_size)
    add_test(NAME ${_test}_file
      COMMAND ${CMAKE_COMMAND} -E copy
              "${CMAKE_SOURCE_DIR}/tests/fixtures/files/v8/free_body.fission"
              "${CMAKE_BINARY_DIR}/${_test}.fission")
    set_tests_properties(${_test}_file PROPERTIES FIXTURES_SETUP ${_test}_file)
    set_tests_properties(${_test} PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE
      FIXTURES_REQUIRED ${_test}_file)
  endforeach()
  # AP-4.1c: an STL with flaws comes in repaired, with a card that says so; one that cannot be
  # repaired changes nothing. A tiny model is made larger with one click on the card.
  add_test(NAME app_import_mesh_repaired
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-import-mesh.png" --language en --size 1280x800
            --camera=35,30,160 --simulate "import:${CMAKE_SOURCE_DIR}/tests/fixtures/stl/18_cube_with_fin.stl,meshTangled;clickitem:notice_cancel;recipe:box;import:${CMAKE_SOURCE_DIR}/tests/fixtures/stl/13_gear_with_gaps.stl;recipe:box,importMesh;expectundo:importFile")
  file(WRITE "${CMAKE_BINARY_DIR}/tiny_model.obj"
    "v 0 0 0\nv 0.8 0 0\nv 0 0.8 0\nv 0 0 0.8\nf 1 3 2\nf 1 2 4\nf 2 3 4\nf 3 1 4\n")
  add_test(NAME app_import_mesh_inches
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-import-inches.png" --language de --size 1280x800
            --camera=35,30,160 --simulate "import:${CMAKE_BINARY_DIR}/tiny_model.obj;recipe:box,importMesh;clickitem:notice_inches;expectundo:importUnit;menu:undo;expectundo:importFile")
  set_tests_properties(app_import_mesh_repaired app_import_mesh_inches PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-4.1d, the remix flow: a gear from an STL (8132.7 mm³, 8 mm high) gets a hole of 10 mm
  # through its middle, undo and redo take it away and bring it back; the exported files, read
  # again into new projects, have the volume the program showed (up to the 0.01 mm of rule 12).
  add_test(NAME app_remix
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-remix.png" --language en --size 1280x800
            --camera=35,40,120 --simulate "clickitem:bodyRow_0;menu:delete;import:${CMAKE_SOURCE_DIR}/tests/fixtures/stl/04_gear.stl;recipe:importMesh;samevolume:0,=8132.68,0.05;puthole:cylinder;value:radius,5;value:height,30;value:z,-5;value:y,0;value:x,0;recipe:importMesh,cylinder,combine;samevolume:2,=7504.36,1.3;menu:undo;samevolume:0,=8132.68,0.05;menu:redo;samevolume:2,=7504.36,1.3;export:${CMAKE_BINARY_DIR}/remix.stl;export:${CMAKE_BINARY_DIR}/remix.3mf;export:${CMAKE_BINARY_DIR}/remix.obj;menu:new;import:${CMAKE_BINARY_DIR}/remix.stl;samevolume:0,=7504.36,1.3;menu:new;import:${CMAKE_BINARY_DIR}/remix.3mf;samevolume:0,=7504.36,1.3;menu:new;import:${CMAKE_BINARY_DIR}/remix.obj;samevolume:0,=7504.36,1.3")
  # The export page says before which bodies STEP leaves out, and offers 3MF; the picture shows it.
  add_test(NAME app_export_step_free_form
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-export-step-free-form.png" --language de --size 1280x800
            --camera=35,30,160 --simulate "import:${CMAKE_SOURCE_DIR}/tests/fixtures/stl/04_gear.stl;menu:export;clickitem:segment_other;clickitem:exportLeftOut")
  # Measure, section view and print check beside a drilled free-form body: the cut face is filled,
  # the measure card says why nothing exact can be measured.
  add_test(NAME app_free_body_views
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-free-body-views.png" --language en --size 1280x800
            --camera=35,30,120 --simulate "clickitem:bodyRow_0;menu:delete;import:${CMAKE_SOURCE_DIR}/tests/fixtures/stl/10_hollow_cube.stl;menu:printcheck;wait:2500;clickitem:printCheckLight;clickitem:printCheckClose;menu:section;expectsection:x;clickitem:sectionFlip;expectsection:-x;menu:measure;clickmm:5,-5,20;clickitem:measureHint")
  set_tests_properties(app_remix app_export_step_free_form app_free_body_views PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.1b: the command search finds the sketch ("zeichnen", "2D", "outline"), "Sketch" waits for
  # the click on a plane, a click on the ground makes a sketch step that is the active one, "Done"
  # takes an empty sketch away again (one undo step), and Esc does the same.
  add_test(NAME app_sketch_ground
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-ground.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "search:zeichnen,menu.sketch;search:2D,menu.sketch;search:outline,menu.sketch;runcommand:menu.sketch;expectsketch:picking;expecthint:flat face;click:60,60;expectsketch:active;expectsketchplane:ground;recipe:box,sketch;menu:sketchdone;expectsketch:idle;recipe:box;expectundo:removeFeature;menu:undo;recipe:box,sketch;menu:redo;recipe:box")
  set_tests_properties(app_sketch_ground PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # Esc ends the sketch like Done does (an empty sketch goes).
  add_test(NAME app_sketch_escape
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-escape.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;expectsketch:picking;click:60,60;expectsketch:active;key:Escape;expectsketch:idle;recipe:box")
  set_tests_properties(app_sketch_escape PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # The ground again after Done, undo and redo.
  add_test(NAME app_sketch_ground_again
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-again.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchdone;menu:undo;menu:redo;recipe:box;menu:sketch;expectsketch:picking;click:60,60;expectsketch:active;recipe:box,sketch")
  set_tests_properties(app_sketch_ground_again PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-2.1b: a click on the top of the box makes a sketch on that face (it reads the box).
  add_test(NAME app_sketch_face
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-face.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;expectsketch:picking;click:366,341;expectsketch:active;expectsketchplane:face;recipe:box,sketch;menu:sketchdone;expectsketch:idle;recipe:box")
  set_tests_properties(app_sketch_face PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-2.1c1: a rectangle in a sketch on the ground: tool chosen by a word of the command search,
  # first corner clicked, width and height typed, Enter sets four lines (one undo step); Done keeps
  # the sketch with its lines in the recipe.
  add_test(NAME app_sketch_rectangle
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-rectangle.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;search:Viereck,sketch.rectangle;search:Strich,sketch.line;search:Hilfslinie,sketch.helper;search:Markierung,sketch.point;menu:sketchtool.rectangle;expectsketchtool:rectangle;sketchmove:520,330;sketchclick:520,330;sketchmove:700,420;type:40,tab,25,enter;expectsketchelements:line=4;expectsketchsize:40,25;expectundo:addSketchElement;menu:undo;expectsketchelements:;menu:redo;expectsketchelements:line=4;menu:sketchdone;expectsketch:idle;recipe:box,sketch;menu:undo;expectsketchelements:")
  set_tests_properties(app_sketch_rectangle PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-2.1c1: a chain of lines ended by a double click, a circle with a typed radius, and Esc ends
  # the tool first and the sketch second.
  add_test(NAME app_sketch_line_circle
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-line-circle.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchtool.line;expectsketchtool:line;sketchmove:400,300;sketchclick:400,300;sketchclick:600,300;sketchdouble:600,450;expectsketchelements:line=2;menu:sketchtool.circle;sketchmove:800,350;sketchclick:800,350;sketchmove:850,350;type:12.5,enter;expectsketchelements:line=2,circle=1;expectsketchtool:circle;key:Escape;expectsketchtool:;expectsketch:active;key:Escape;expectsketch:idle;recipe:box,sketch")
  set_tests_properties(app_sketch_line_circle PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-2.1c1: the helper line switch makes dashed aids, the next line is a normal one again.
  add_test(NAME app_sketch_helper_line
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-helper.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchtool.helper;menu:sketchtool.line;sketchmove:400,300;sketchclick:400,300;sketchclick:600,300;expectsketchelements:line=1,helper=1;menu:sketchtool.helper;sketchclick:600,450;expectsketchelements:line=2,helper=1;menu:sketchtool.point;sketchclick:300,200;expectsketchelements:line=2,point=1,helper=1")
  set_tests_properties(app_sketch_helper_line PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-2.1c1 decision 17: with a drawing tool on, a digit opens the number field (it is not the
  # view "front" of the key 1); Esc closes the field, the element goes on.
  add_test(NAME app_sketch_digits
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-digits.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchtool.line;sketchmove:400,300;sketchclick:400,300;sketchmove:500,300;key:1;expectsketchtyping:yes;key:Escape;expectsketchtyping:no;expectsketchtool:line;expectsketchelements:")
  set_tests_properties(app_sketch_digits PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-2.1c2: slot and polygon with typed numbers. The keys S and G choose the tools, the command
  # search knows their words (Schlitz, Sechseck, Kreisbogen); the slot takes its length (Enter sets
  # the second middle) and its width, the polygon its radius and number of sides (a wrong number is
  # refused, the last good one stays); one undo step takes a whole slot.
  add_test(NAME app_sketch_slot_polygon
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-slot-polygon.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;search:Schlitz,sketch.slot;search:Sechseck,sketch.polygon;search:Kreisbogen,sketch.arc;key:A;expectsketchtool:arc;key:S;expectsketchtool:slot;sketchmove:400,300;sketchclick:400,300;sketchmove:600,300;type:40,enter;sketchmove:500,330;type:10,enter;expectsketchelements:line=2,arc=2;expectundo:addSketchElement;menu:undo;expectsketchelements:;menu:redo;expectsketchelements:line=2,arc=2;key:G;expectsketchtool:polygon;sketchmove:800,500;sketchclick:800,500;sketchmove:900,500;type:15,tab,8,enter;expectsketchelements:line=10,arc=2;sketchmove:800,500;sketchclick:800,500;sketchmove:900,500;type:15,tab,2,enter;expectsketchelements:line=18,arc=2;menu:sketchdone;expectsketch:idle;recipe:box,sketch")
  set_tests_properties(app_sketch_slot_polygon PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.1c2: pulling on the end of a line makes an arc that joins it (the chain goes on from its
  # end); a second pull with the button held takes a typed radius.
  add_test(NAME app_sketch_tangent_arc
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-tangent-arc.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchtool.line;sketchmove:400,300;sketchclick:400,300;sketchclick:600,300;expectsketchelements:line=1;sketchdrag:600,300,700,200;expectsketchelements:line=1,arc=1;sketchclick:700,100;expectsketchelements:line=2,arc=1;sketchdrag:700,100,800,50,hold;type:20,enter;expectsketchelements:line=2,arc=2;expectundo:addSketchElement;key:Escape;expectsketchtool:line;key:Escape;expectsketchtool:;menu:sketchtool.arc;sketchmove:300,500;sketchclick:300,500;sketchclick:500,500;sketchmove:400,430;sketchclick:400,430;expectsketchelements:line=2,arc=3;menu:sketchdone;expectsketch:idle;recipe:box,sketch")
  set_tests_properties(app_sketch_tangent_arc PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.1d: a curve through clicked points. The key K and the words Kurve / Freiform choose the tool;
  # Backspace takes the last point back; a click on the first point closes the curve (one element);
  # a double click sets an open one; Esc throws an unfinished curve away; one undo step per curve.
  add_test(NAME app_sketch_curve_close
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-curve-close.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;search:Kurve,sketch.spline;search:Freiform,sketch.spline;key:K;expectsketchtool:spline;sketchmove:300,300;sketchclick:300,300;sketchmove:400,200;sketchclick:400,200;sketchmove:500,300;sketchclick:500,300;sketchmove:450,420;sketchclick:450,420;key:Backspace;sketchmove:400,400;sketchclick:400,400;sketchmove:300,300;sketchclick:300,300;expectsketchelements:spline=1;expectundo:addSketchElement;menu:undo;expectsketchelements:;menu:redo;expectsketchelements:spline=1;sketchmove:600,250;sketchclick:600,250;sketchmove:700,350;sketchclick:700,350;sketchmove:800,250;sketchdouble:800,250;expectsketchelements:spline=2;sketchmove:600,500;sketchclick:600,500;sketchmove:700,550;sketchclick:700,550;key:Escape;expectsketchelements:spline=2;expectsketchtool:spline;key:Escape;expectsketchtool:;menu:sketchdone;expectsketch:idle;recipe:box,sketch")
  set_tests_properties(app_sketch_curve_close PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.1e1: trimming. The keys T and E choose the tools (no other shortcut has them), the command
  # search knows their words. A rectangle with a circle on its right edge: trimming the circle's
  # outer half leaves an arc (the box round everything gets smaller), trimming the piece of the
  # edge inside the circle gives two lines; each is one undo step. A stroke over the three pieces of
  # the edge takes them all in one step. Places are given in millimetres on the ground plane, on
  # whole tens: clicks snap to the grid.
  add_test(NAME app_sketch_trim
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-trim.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;search:abschneiden,sketch.trim;search:trim,sketch.trim;search:anschließen,sketch.extend;search:extend,sketch.extend;menu:sketchtool.rectangle;sketchclickmm:-40,-30;sketchclickmm:40,30;menu:sketchtool.circle;sketchclickmm:40,0;sketchclickmm:60,0;expectsketchelements:line=4,circle=1;expectsketchsize:100,60;key:T;expectsketchtool:trim;sketchmovemm:60,0;sketchclickmm:60,0;expectsketchelements:line=4,arc=1;expectsketchsize:80,60;expectundo:trimSketch;sketchclickmm:40,0;expectsketchelements:line=5,arc=1;expectundo:trimSketch;menu:undo;expectsketchelements:line=4,arc=1;menu:undo;expectsketchelements:line=4,circle=1;menu:redo;expectsketchelements:line=4,arc=1;sketchdragmm:40,-28,40,28;expectsketchelements:line=3,arc=1;expectundo:trimSketch;menu:undo;expectsketchelements:line=4,arc=1;key:Escape;expectsketchtool:;menu:sketchdone;expectsketch:idle;recipe:box,sketch")
  set_tests_properties(app_sketch_trim PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.1e1: extending. A line goes on up to a wall (one undo step); at the wall there is
  # nothing further, so a second click changes nothing.
  add_test(NAME app_sketch_extend
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-extend.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;key:L;sketchclickmm:-40,0;sketchclickmm:0,0;key:Escape;sketchclickmm:30,-20;sketchclickmm:30,20;key:Escape;expectsketchelements:line=2;key:E;expectsketchtool:extend;sketchmovemm:-3,0;sketchclickmm:-3,0;expectundo:extendSketch;expectsketchelements:line=2;sketchclickmm:-3,0;expectundo:extendSketch;menu:undo;expectundo:addSketchElement;menu:redo;expectundo:extendSketch;key:Escape;expectsketchtool:;menu:sketchdone;expectsketch:idle;recipe:box,sketch")
  set_tests_properties(app_sketch_extend PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.1e2: offsetting and rounding a corner. A rectangle 80 x 40 is offset outwards by a typed
  # 10 mm (a second rectangle, 100 x 60, one undo step), then a corner of the outer one is rounded
  # with a typed 5 mm. The keys O and F choose the tools (F is "frame" outside the sketch).
  add_test(NAME app_sketch_offset_round
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-offset-round.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;search:wandstärke,sketch.offset;search:verrunden,sketch.fillet;search:bevel corner,sketch.chamfer;menu:sketchtool.rectangle;sketchclickmm:-40,-20;sketchclickmm:40,20;expectsketchelements:line=4;expectsketchsize:80,40;key:O;expectsketchtool:offset;sketchclickmm:0,-20;sketchmovemm:0,-30;type:10,enter;expectsketchelements:line=8;expectsketchsize:100,60;expectundo:offsetSketch;key:F;expectsketchtool:fillet;sketchmovemm:50,30;type:5,enter;expectsketchelements:line=8,arc=1;expectundo:roundCorner;menu:undo;expectsketchelements:line=8;menu:undo;expectsketchelements:line=4;menu:redo;menu:redo;expectsketchelements:line=8,arc=1;key:Escape;expectsketchtool:;menu:sketchdone;expectsketch:idle;recipe:box,sketch")
  set_tests_properties(app_sketch_offset_round PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.1 acceptance criterion 1: an L profile with a rounded corner is drawn with lines (the
  # last click closes it), the inner corner is rounded with a typed 3 mm, one area is found. The
  # whole run has a timeout of one minute: it stands for "in under a minute without knowing rules".
  add_test(NAME app_sketch_l_profile
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-l-profile.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchtool.line;sketchclickmm:-30,-20;sketchclickmm:30,-20;sketchclickmm:30,-10;sketchclickmm:-20,-10;sketchclickmm:-20,20;sketchclickmm:-30,20;sketchclickmm:-30,-20;expectsketchelements:line=6;menu:sketchtool.fillet;sketchmovemm:-20,-10;type:3,enter;expectsketchelements:line=6,arc=1;expectsketchregions:1,none;menu:sketchdone;expectsketch:idle;recipe:box,sketch")
  set_tests_properties(app_sketch_l_profile PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 60 RUN_SERIAL TRUE)
  # AP-2.1e3: mirror and pattern. A circle is mirrored at a helper line (the keys M and W choose the
  # tools, Enter goes on from choosing), then the circle is repeated in a row of three with a typed
  # distance. Each is one undo step. Points sit on whole tens: clicks catch on the grid.
  add_test(NAME app_sketch_mirror_pattern
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-mirror-pattern.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;search:umklappen,sketch.mirror;search:mirror image,sketch.mirror;search:kreismuster,sketch.pattern;search:circular pattern,sketch.pattern;menu:sketchtool.helper;menu:sketchtool.line;sketchclickmm:0,-40;sketchclickmm:0,40;key:Escape;menu:sketchtool.helper;menu:sketchtool.circle;sketchclickmm:30,0;sketchclickmm:40,0;expectsketchelements:line=1,circle=1,helper=1;key:M;expectsketchtool:mirror;sketchclickmm:40,0;key:Return;sketchmovemm:0,10;sketchclickmm:0,10;expectsketchelements:line=1,circle=2,helper=1;expectundo:mirrorSketch;key:W;expectsketchtool:pattern;sketchclickmm:40,0;key:Return;sketchclickmm:60,20;sketchmovemm:60,50;type:3,tab,30,enter;expectsketchelements:line=1,circle=4,helper=1;expectundo:patternSketch;menu:undo;expectsketchelements:line=1,circle=2,helper=1;menu:undo;expectsketchelements:line=1,circle=1,helper=1;menu:redo;menu:redo;expectsketchelements:line=1,circle=4,helper=1;key:Escape;expectsketchtool:;menu:sketchdone;expectsketch:idle;recipe:box,sketch")
  set_tests_properties(app_sketch_mirror_pattern PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.1g: a rectangle 80 x 40 and a circle of radius 10 over the middle of its right side: three
  # closed areas (the hint line counts them), a click chooses one, Esc lets it go; undoing the
  # circle leaves one area, redoing it brings three back. The areas are worked out in the
  # background: the check waits for them. Points sit on whole tens (clicks catch on the grid).
  add_test(NAME app_sketch_regions
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-regions.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchtool.rectangle;sketchclickmm:-40,-20;sketchclickmm:40,20;expectsketchregions:1,none;menu:sketchtool.circle;sketchclickmm:40,0;sketchclickmm:50,0;key:Escape;expectsketchtool:;expectsketchregions:3,none;expecthint:3 closed areas;sketchclickmm:-20,0;expectsketchregions:3,selected;expecthint:One is chosen;key:Escape;expectsketch:active;expectsketchregions:3,none;menu:undo;expectsketchregions:1,none;menu:redo;expectsketchregions:3,none;menu:sketchdone;expectsketch:idle;recipe:box,sketch")
  set_tests_properties(app_sketch_regions PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.2b: a measure by typing. A line 40 mm long, the tool off, a click on the line chooses it,
  # the digits 3 and 0 open the measure field, Enter sets it: the line is 30 mm long (one undo
  # step, the solver keeps it level); undo makes it 40 mm again.
  add_test(NAME app_sketch_measure_typed
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-measure.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchtool.line;sketchclickmm:-20,0;sketchclickmm:20,0;key:Escape;key:Escape;expectsketchtool:;expectsketchelements:line=1;expectsketchsize:40,0;sketchclickmm:0,0;key:3;key:0;key:Return;expectundo:addSketchMeasure;expectsketchsize:30,0;menu:undo;expectsketchsize:40,0")
  set_tests_properties(app_sketch_measure_typed PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.2c4: live dragging. A level line 40 mm long, the tool off, its end pulled 10 mm further
  # with the mouse: the line is 50 mm long and still level (one undo step); undo makes it 40 mm.
  add_test(NAME app_sketch_point_drag
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-point-drag.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchtool.line;sketchclickmm:-20,0;sketchclickmm:20,0;key:Escape;key:Escape;expectsketchtool:;expectsketchsize:40,0;sketchdragmm:20,0,30,0;expectundo:moveSketchPoints;expectsketchsize:50,0;menu:undo;expectsketchsize:40,0")
  set_tests_properties(app_sketch_point_drag PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.2d: a contradiction is explained, nothing jumps. A level line 40 mm, a length of 30 typed,
  # then a length of 40 typed on the same line: the two measures contradict each other, the line
  # keeps its last shape (30 mm) and the card at the top lists both (see the picture).
  add_test(NAME app_sketch_conflict
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-conflict.png" --language de --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchtool.line;sketchclickmm:-20,0;sketchclickmm:20,0;key:Escape;key:Escape;expectsketchtool:;sketchclickmm:0,0;key:3;key:0;key:Return;expectsketchsize:30,0;sketchclickmm:8,0;key:4;key:0;key:Return;expectundo:addSketchMeasure;expectsketchsize:30,0")
  set_tests_properties(app_sketch_conflict PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.3b2: a closed area of the sketch is chosen with a click (the hint says what Enter does),
  # Enter pulls it out of the sketch into a body: an "extrude" step, one undo step, the new body
  # chosen and the size tool on (its arrow grip can be dragged or typed to).
  add_test(NAME app_sketch_pull
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-pull.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;menu:sketchtool.rectangle;sketchclickmm:-40,-20;sketchclickmm:40,20;key:Escape;expectsketchregions:1,none;sketchclickmm:0,0;expectsketchregions:1,selected;expecthint:Enter;key:Return;expectsketch:idle;recipe:box,sketch,extrude;expectundo:extrude")
  set_tests_properties(app_sketch_pull PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.3: a pull of a sketch on the box has a chip beside its arrow that shows the mode; a click
  # changes it (one undo step "setText").
  add_test(NAME app_sketch_pull_mode
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-pull-mode.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;expectsketch:picking;click:366,341;expectsketch:active;expectsketchplane:face;menu:sketchtool.rectangle;sketchclickmm:-5,-5;sketchclickmm:5,5;key:Escape;expectsketchregions:1,none;sketchclickmm:0,0;expectsketchregions:1,selected;key:Return;expectsketch:idle;recipe:box,sketch,extrude;clickitem:pullModeChip;expectundo:setText")
  set_tests_properties(app_sketch_pull_mode PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.3f: a path on the ground that leaves the right side of the starting box (x = 10), a
  # circle on that side;
  # "Along Path" sweeps the circle along the line. The panel has the path and the mode (one undo
  # step "setText"); undo takes the sweep away again.
  add_test(NAME app_sketch_sweep
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-sweep.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;expectsketchplane:ground;grid:1;menu:sketchtool.line;sketchclickmm:10,0;sketchclickmm:40,0;key:Escape;key:Escape;expectsketchelements:line=1;expectsketchsize:30,0;menu:sketchdone;expectsketch:idle;menu:sketch;expectsketch:picking;sketchpick:F1/box/right;expectsketch:active;expectsketchplane:face;menu:sketchtool.circle;sketchclick:400,300;sketchclick:480,300;key:Escape;expectsketchregions:1,none;sketchclick:400,300;expectsketchregions:1,selected;clickitem:sketchSweep;expecthint:Swept along a path;expectsketch:idle;recipe:box,sketch,sketch,sweep;expectundo:sweep;clickitem:sweepPath0;clickitem:sweepModeButton;expectundo:setText;menu:undo;expectundo:sweep;menu:undo;recipe:box,sketch,sketch")
  set_tests_properties(app_sketch_sweep PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.3g: next to the starting box, a circle in a sketch moved 30 mm up, a square on the ground below it. "Blend Between"
  # on the first sketch alone only gives a hint; on the second it joins both. The panel switches the
  # straight edges (one undo step "setText"); undo takes the loft away again.
  add_test(NAME app_sketch_loft
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-loft.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;click:60,60;expectsketch:active;expectsketchplane:ground;menu:sketchtool.circle;sketchclickmm:0,0;sketchclickmm:8,0;key:Escape;expectsketchregions:1,none;sketchclickmm:0,0;expectsketchregions:1,selected;clickitem:sketchLoft;expectsketch:active;expecthint:second closed shape;menu:sketchdone;expectsketch:idle;recipestep:1;value:z,30;menu:sketch;expectsketch:picking;click:60,60;expectsketch:active;expectsketchplane:ground;menu:sketchtool.rectangle;sketchclickmm:-10,-10;sketchclickmm:10,10;key:Escape;expectsketchregions:1,none;sketchclickmm:0,0;expectsketchregions:1,selected;clickitem:sketchLoft;expectsketch:idle;recipe:box,sketch,sketch,loft;expectundo:loft;recipestep:3;clickitem:loftRuled;expectundo:setText;menu:undo;expectundo:loft;menu:undo;recipe:box,sketch,sketch")
  set_tests_properties(app_sketch_loft PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-2.1f: a sketch on the top of the box, the border taken over with the tool U (found by words
  # only this tool carries), one undo step; the box is made wider by a typed value and the border
  # follows (20 x 20 becomes 30 x 20). Nothing is clicked on a grid: the edges come by name.
  add_test(NAME app_sketch_take_over
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-sketch-take-over.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "menu:sketch;expectsketch:picking;click:366,341;expectsketch:active;expectsketchplane:face;search:körperkante,sketch.takeover;search:include edge,sketch.takeover;key:U;expectsketchtool:takeover;sketchtake:F1/box/top;expectsketchlinked:4;expectundo:takeOverEdges;menu:undo;expectsketchlinked:0;menu:redo;expectsketchlinked:4;key:Escape;expectsketchtool:;menu:sketchdone;expectsketch:idle;step:0;value:width,30;expectsketchfollow:30,20;recipe:box,sketch")
  set_tests_properties(app_sketch_take_over PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-3.7: a body of 700 mm is cut twice in one undo step; a peg is left out with a click on its
  # number on the cut, brought back in the panel, and undone.
  foreach(_theme dark light)
    add_test(NAME app_split_print_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-split-print-${_theme}.png" --language de --size 1280x800
              --theme ${_theme} --camera=35,30,1300
              --simulate "recipestep:0;value:width,700;value:depth,120;value:height,60;selectall;menu:splitForPrint;wait:800;recipe:box,split,split,place,place,place;expecthint:3 Teile;menu:undo;recipe:box;menu:redo;recipe:box,split,split,place,place,place;recipestep:1;wait:500;clickitem:connectorKnob1;wait:500;expectundo:setText;clickitem:connectorOn1;wait:500;clickitem:connectorKnob2;wait:800")
    set_tests_properties(app_split_print_${_theme} PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  endforeach()
  # AP-3.7: in an angle the connectors go where the material is; too thick for it, they are left
  # out and the panel says so.
  add_test(NAME app_split_angle
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-split-angle.png" --language de --size 1280x800
            --theme dark --camera=35,30,330
            --simulate "recipestep:0;value:width,80;value:depth,16;value:height,60;put:box;value:x,-32;value:y,32;value:z,0;value:width,16;value:depth,80;value:height,60;selectall;menu:merge;wait:500;selectall;menu:split;recipe:box,box,combine,split,place,place;recipestep:3;clickitem:connectorpegs;wait:1500;value:pegDiameter,14;wait:1500;expecttext:connectorHint,2 Verbinder fehlen;value:pegDiameter,6;wait:1500")
  add_test(NAME app_split_angle_hint
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-split-angle-hint.png" --language de --size 1280x800
            --theme light --camera=35,30,330
            --simulate "recipestep:0;value:width,80;value:depth,16;value:height,60;put:box;value:x,-32;value:y,32;value:z,0;value:width,16;value:depth,80;value:height,60;selectall;menu:merge;wait:500;selectall;menu:split;recipestep:3;clickitem:connectorpegs;wait:1000;value:pegDiameter,14;wait:1500;expecttext:connectorHint,2 Verbinder fehlen")
  set_tests_properties(app_split_angle app_split_angle_hint PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # AP-1.7e: one body is split through the menu Body: the cut, and one placing step per part.
  add_test(NAME app_split_menu
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-split-menu.png" --language en --size 1280x800
            --camera=20,35,160 --simulate "selectall;menu:split;recipe:box,split,place,place")
  set_tests_properties(app_split_menu PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-1.8a: the arrow keys in the field "width": +1, with Shift +10 (a new box is 20 mm wide).
  # On macOS in a German environment, as started from a German terminal: numbers must not
  # follow its decimal comma (20 - 0,1 once came out as 19).
  set(_fission_german_env "")
  if(APPLE)
    set(_fission_german_env "LANG=de_DE.UTF-8;LC_ALL=de_DE.UTF-8")
  endif()
  add_test(NAME app_number_field_arrows
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-number-field-arrows.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "put:box;focus:width;key:Up;near:width,21;key:Shift+Up;near:width,31;key:Alt+Down;near:width,30.9;key:Ctrl+Down;near:width,30.8")
  set_tests_properties(app_number_field_arrows PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env};${_fission_german_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-1.6b3: a shape dropped on a wall lies on it (a quarter turn about X); with Alt it stays up.
  add_test(NAME app_wall_drop
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-wall-drop.png" --language en --size 1280x800
            --camera=20,25,160 --simulate "drop:cylinder,382,274;near:rotX,90;near:rotY,0;near:rotZ,0")
  set_tests_properties(app_wall_drop PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  add_test(NAME app_wall_drop_upright
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-wall-upright.png" --language en --size 1280x800
            --camera=20,25,160 --simulate "drop:cylinder,382,274,1;near:rotX,0")
  set_tests_properties(app_wall_drop_upright PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-1.6c: the arrow pulled up to 1.6 mm short of another body goes all the way: the side of
  # the 23.3 mm wide box (-18.35 + 8.35) touches the other, at a place no grid has (x = -21.65).
  # With snapping off (as with Shift held) it stays where the pointer put it, so the same check
  # must fail.
  add_test(NAME app_snap_catch
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-snap-catch.png" --language en --size 1280x800
            --camera=0,30,160 --simulate "put:box;type:23.3,enter;gizmo:x,48,0,8;near:x,-21.65")
  set_tests_properties(app_snap_catch PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  add_test(NAME app_snap_off_does_not_catch
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-snap-off.png" --language en --size 1280x800
            --camera=0,30,160 --simulate "put:box;type:23.3,enter;snap:off;gizmo:x,48,0,8;near:x,-21.65")
  set_tests_properties(app_snap_off_does_not_catch PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE WILL_FAIL TRUE)
  # AP-1.6c2: the same for the size handle of a box that is pulled towards another one: with a grid
  # of 3 mm the width would be 39 or 42, the sides touch at 40. The pull ends 0.4 mm short of it.
  add_test(NAME app_snap_size_handle
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-snap-size-handle.png" --language en --size 1280x800
            --camera=0,30,160 --simulate "put:box;tool:size;grid:3;grab:width,57,0,8;near:width,40")
  set_tests_properties(app_snap_size_handle PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  add_test(NAME app_snap_size_handle_off
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-snap-size-handle-off.png" --language en --size 1280x800
            --camera=0,30,160 --simulate "put:box;tool:size;grid:3;snap:off;grab:width,57,0,8;near:width,40")
  set_tests_properties(app_snap_size_handle_off PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE WILL_FAIL TRUE)
  # The corner of a 7 mm cube pulled until its top is level with the 20 mm box: 285.7 %, no whole
  # percent (the pull alone ends at about 276 %).
  add_test(NAME app_snap_corner_handle
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-snap-corner.png" --language en --size 1280x800
            --camera=0,30,160 --simulate "put:box;type:20,tab,20,tab,7,enter;tool:size;corner:1,220,220,8;near:height,20")
  set_tests_properties(app_snap_corner_handle PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  add_test(NAME app_snap_corner_handle_off
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-snap-corner-off.png" --language en --size 1280x800
            --camera=0,30,160 --simulate "put:box;type:20,tab,20,tab,7,enter;tool:size;snap:off;corner:1,220,220,8;near:height,20")
  set_tests_properties(app_snap_corner_handle_off PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE WILL_FAIL TRUE)
  # A box dropped from the gallery 0.4 mm beside the first one: with a grid of 3 mm its middle would
  # be at 21, the sides touch at 20.
  add_test(NAME app_snap_drop
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-snap-drop.png" --language en --size 1280x800
            --camera=0,30,160 --simulate "grid:3;drop:box,462,312;near:x,20")
  set_tests_properties(app_snap_drop PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  add_test(NAME app_snap_drop_off
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-snap-drop-off.png" --language en --size 1280x800
            --camera=0,30,160 --simulate "grid:3;snap:off;drop:box,462,312;near:x,20")
  set_tests_properties(app_snap_drop_off PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE WILL_FAIL TRUE)
  # AP-1.6d, acceptance criterion 1 of AP-1.6: a shape stands exactly 5 mm from the edge of the bed
  # by its distance measure. The box put down stands at x = -30 (20 mm wide): its left side is
  # then 5 mm from the edge at x = -128 + 5 + 10 = -113.
  add_test(NAME app_distance_five_from_edge
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-distance.png" --language en --size 1280x800
            --camera=20,35,170 --simulate "put:box;tool:move;distance:left,5;near:x,-113")
  set_tests_properties(app_distance_five_from_edge PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # The same from the other side: 5 mm from the right edge, the middle at x = 128 - 5 - 10 = 113.
  # (The box put down is beside the first one, not in line with it: no body is in the way.)
  add_test(NAME app_distance_other_side
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-distance-right.png" --language en --size 1280x800
            --camera=20,35,170 --simulate "put:box;tool:move;distance:right,5;near:x,113")
  set_tests_properties(app_distance_other_side PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-1.6e: three boxes lined up on the left along X. The demo box is at x = 0, the first box put
  # down at x = -30 (its left side at -40), the second at x = 0: all three end at x = -30.
  add_test(NAME app_align_left
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-align.png" --language en --size 1280x800
            --camera=20,35,200 --simulate "put:box;put:box;selectall;align:x,min;step:0;near:x,-30;step:2;near:x,-30")
  set_tests_properties(app_align_left PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # A box lifted with the Z arrow falls back on the bed with "Drop to bed" (the key D).
  add_test(NAME app_drop_to_bed
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-drop.png" --language en --size 1280x800
            --camera=20,35,200 --simulate "put:box;gizmo:z,0,-60,8;least:z,5;menu:dropToBed;near:z,0")
  set_tests_properties(app_drop_to_bed PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # Duplicate: the copy lies 10 mm to the side and to the back of the box put down at (-30, -30),
  # and is the chosen one.
  add_test(NAME app_duplicate
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-duplicate.png" --language en --size 1280x800
            --camera=20,35,200 --simulate "put:box;menu:duplicate;near:x,-20;near:y,-20")
  set_tests_properties(app_duplicate PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # Delete: the chosen shape goes (its step with it); Undo brings the same step back.
  add_test(NAME app_delete_step
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-delete.png" --language en --size 1280x800
            --camera=20,35,200 --simulate "put:cylinder;menu:delete;recipe:box;menu:undo;recipe:box,cylinder")
  set_tests_properties(app_delete_step PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # Time marker: pulled back behind two steps, a new step goes in at it; put back, nothing is lost.
  add_test(NAME app_time_marker
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-marker.png" --language de --size 1280x800
            --camera=20,35,200
            --simulate "put:cylinder;put:sphere;marker:2;put:cone;recipe:box,cylinder,cone,sphere;marker:-1;recipe:box,cylinder,cone,sphere")
  set_tests_properties(app_time_marker PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # The time marker is pulled up with the mouse (real mouse events through the window).
  add_test(NAME app_time_marker_drag
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-marker-drag.png" --language de --size 1280x800
            --camera=20,35,200
            --simulate "put:cylinder;put:sphere;markerdrag:-150,8;markerset;recipe:box,cylinder,sphere")
  set_tests_properties(app_time_marker_drag PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # A double click on a row of the recipe renames the step (real mouse events).
  add_test(NAME app_recipe_rename
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-recipe-rename.png" --language de --size 1280x800
            --camera=20,35,200 --simulate "put:cylinder;rowdouble:1;rowediting:1")
  set_tests_properties(app_recipe_rename PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # The same for a row of the body list.
  add_test(NAME app_body_rename
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-body-rename.png" --language de --size 1280x800
            --camera=20,35,200 --simulate "put:cylinder;rowdouble:b1;rowediting:b1")
  set_tests_properties(app_body_rename PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # Right click on a row of the recipe, "Rename" in its menu: the row is being renamed.
  add_test(NAME app_recipe_menu_rename
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-recipe-menu.png" --language de --size 1280x800
            --camera=20,35,200
            --simulate "put:cylinder;rightclickitem:recipeRow_1;clickitem:menu_rename;rowediting:1")
  set_tests_properties(app_recipe_menu_rename PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # ... and "Hide" in the same menu hides the step (the body list loses the body).
  add_test(NAME app_recipe_menu_hide
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-recipe-hide.png" --language de --size 1280x800
            --camera=20,35,200
            --simulate "put:cylinder;rightclickitem:recipeRow_1;clickitem:menu_hide;recipe:box,cylinder")
  set_tests_properties(app_recipe_menu_hide PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-1.10: save and open, a crash (kill -9) and the rescue card, quitting without saving, and the
  # export files, all through the real program (the steps the person would try by hand).
  add_test(NAME app_files_end_to_end
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/ui/e2e_files.py"
            ${_fission_app_exe} ${_fission_gui_runner})
  set_tests_properties(app_files_end_to_end PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 600 RUN_SERIAL TRUE)
  # AP-5.7a: versions kept by saving, restored, opened as a copy and removed through the card.
  add_test(NAME app_versions
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/ui/e2e_versions.py"
            ${_fission_app_exe} "${CMAKE_BINARY_DIR}" ${_fission_gui_runner})
  set_tests_properties(app_versions PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 400 RUN_SERIAL TRUE)
  # AP-5.7b: variants added, named, switched, undone and saved through the table of measures.
  add_test(NAME app_variants
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/ui/e2e_variants.py"
            ${_fission_app_exe} "${CMAKE_BINARY_DIR}" ${_fission_gui_runner})
  set_tests_properties(app_variants PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 400 RUN_SERIAL TRUE)
  # AP-3.4/AP-5.5: a coloured face and the materials in the view, pictures and the turntable.
  add_test(NAME app_share
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/ui/e2e_share.py"
            ${_fission_app_exe} "${CMAKE_BINARY_DIR}" ${_fission_gui_runner})
  set_tests_properties(app_share PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 900 RUN_SERIAL TRUE)
  # AP-4.8: the generators of the group "Decorate": star (flow C, step 1) and gear, gallery, dice.
  add_test(NAME app_generators
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/ui/e2e_generators.py"
            ${_fission_app_exe} "${CMAKE_BINARY_DIR}" ${_fission_gui_runner})
  set_tests_properties(app_generators PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 600 RUN_SERIAL TRUE)
  # AP-5.1: every mission is played to its end, each with a wrong way; overview, guide off, first run.
  add_test(NAME app_missions
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/ui/e2e_missions.py"
            ${_fission_app_exe} "${CMAKE_BINARY_DIR}"
            "${CMAKE_SOURCE_DIR}/apps/fission359/resources/missions"
            "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/missions" ${_fission_gui_runner})
  set_tests_properties(app_missions PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 1500 RUN_SERIAL TRUE)
  # AP-5.4: every tile of the start page leads to its goal in two clicks at most, mouse and keys.
  add_test(NAME app_start_page
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/ui/e2e_start.py"
            ${_fission_app_exe} "${CMAKE_BINARY_DIR}" "${CMAKE_SOURCE_DIR}" ${_fission_gui_runner})
  set_tests_properties(app_start_page PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 1200 RUN_SERIAL TRUE)
  # AP-3.8: the triangles of the export in the view, and the picture with a typed width.
  add_test(NAME app_export_view
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/ui/e2e_export_view.py"
            ${_fission_app_exe} "${CMAKE_BINARY_DIR}" ${_fission_gui_runner})
  set_tests_properties(app_export_view PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 600 RUN_SERIAL TRUE)
  # The tooltip cards (rule 10) show their title and their sentence, of a tile and of a tool: once
  # they had shrunk to a dot.
  add_test(NAME app_tooltip_cards
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-tooltip-card.png" --language de --size 1280x800
            --simulate "expectcard:group_combine;flyout:decorate;expectcard:generator_starGenerator")
  set_tests_properties(app_tooltip_cards PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # Meilenstein M1, flow A (the keychain): plate, text, hole with a distance, red text, 3MF.
  add_test(NAME app_flow_a_keychain
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/ui/e2e_keychain.py"
            ${_fission_app_exe} ${_fission_gui_runner})
  set_tests_properties(app_flow_a_keychain PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
  # AP-4.6: a picture is brought in, "Lithophane" and "Curved" are chosen in the card, and the new
  # body has the thicknesses of a lithophane. Its width is pulled at the handle, then it becomes a
  # dome in the right column (with a radius that works), with more contrast; undo takes back one
  # change at a time (the arrow key changed the slider only, it did not move the body as well).
  # The points are set 1 mm apart, which keeps the test quick on a slow machine.
  add_test(NAME app_lithophane_from_picture
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-lithophane.png" --language en --size 1280x800
            --camera=20,15,260
            --simulate "import:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/pictures/hill.png;clickitem:segment_lithophane;clickitem:segment_curved;clickitem:pictureImport;wait:1500;expect:width,100;near:minThickness,0.8;near:maxThickness,3.2;near:pointSpacing,0.2;set:pointSpacing,1;near:pointSpacing,1;grab:width,-30,0,6;expect:width,101;clickitem:reliefShape_sphere;expect:radius,41;clickitem:slider_contrast;key:Right;near:contrast,1.2;menu:undo;near:contrast,1.1;menu:undo;near:contrast,1;menu:undo;near:radius,40;expect:width,101;clickitem:reliefShape_sphere;expect:radius,41")
  set_tests_properties(app_lithophane_from_picture PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 180 RUN_SERIAL TRUE)
  # AP-4.6c: against the light, the three grey bands of a picture let 10 %, 30 % and 85 % of the light
  # through (3.2, 2.0 and 0.8 mm), from the front and from the back. The switch is there only with a
  # lithophane, and neither the recipe nor the thickness changes.
  add_test(NAME app_lithophane_against_light
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-against-light.png" --language de --size 1280x800
            --camera=0,89,200
            --simulate "menu:selectall;menu:delete;import:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/pictures/bands.png;clickitem:segment_lithophane;clickitem:pictureImport;wait:4000;set:pointSpacing,0.5;near:width,100;recipe:heightmap;wait:8000;menu:selectnone;light:0,6,2,off;wait:1000;clickitem:againstLight;light:-31,6,3.2,0.10,0.02;light:0,6,2,0.292,0.03;light:31,6,0.8,0.85,0.04;recipe:heightmap;menu:bed;menu:view.bottom;wait:900;light:-31,6,0,0.10,0.02;light:5,6,0,0.292,0.03;light:31,6,0,0.85,0.04;clickitem:againstLight;light:31,6,0,off;clickitem:againstLight;menu:view.top;wait:900;light:31,6,0.8,0.85,0.04")
  set_tests_properties(app_lithophane_against_light PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 180 RUN_SERIAL TRUE)
  # ... the same with a lampshade: only the wall in front counts, not the far one behind it.
  add_test(NAME app_lampshade_against_light
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-lampshade-light.png" --language en --size 1280x800
            --camera=0,8,260
            --simulate "menu:selectall;menu:delete;import:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/pictures/hill.png;clickitem:segment_lithophane;clickitem:segment_cylinder;clickitem:pictureImport;wait:1500;set:pointSpacing,0.5;recipe:heightmap;menu:selectnone;clickitem:againstLight")
  set_tests_properties(app_lampshade_against_light PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 180 RUN_SERIAL TRUE)
  # AP-4.6d: a picture on the top of the box. The command starts without a face (it says what to do),
  # then the card offers the face; the relief is pulled wider at its dot, moved and sunk in.
  add_test(NAME app_face_relief
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-face-relief.png" --language de --size 1280x800
            --camera=20,40,120
            --simulate "menu:selectnone;menu:facerelief;expecthint:ebene Fläche;clickmm:0,0,20;import:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/pictures/hill.png;clickitem:segment_relief;clickitem:segment_face;clickitem:pictureImport;wait:1500;recipe:box,heightmap;near:u,0;near:maxThickness,1;value:width,14;near:width,14;value:u,2;near:u,2;clickitem:reliefSide_engraved;clickitem:reliefSide_raised;grab:maxThickness,0,-20;least:maxThickness,1.5")
  set_tests_properties(app_face_relief PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 180 RUN_SERIAL TRUE)
  # ... and its card, with the face offered.
  add_test(NAME app_face_relief_card
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-face-relief-card.png" --language de --size 1280x800
            --camera=20,40,120
            --simulate "menu:selectnone;menu:colorface;clickmm:0,0,20;import:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/pictures/hill.png;clickitem:segment_relief;clickitem:segment_face;clickitem:segment_engraved;wait:500;recipe:box")
  set_tests_properties(app_face_relief_card PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 120 RUN_SERIAL TRUE)
  # ... and the card with a relief chosen, before anything is imported (German, for its picture).
  add_test(NAME app_relief_card
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-relief-card.png" --language de --size 1280x800
            --camera=20,35,200
            --simulate "import:${CMAKE_CURRENT_SOURCE_DIR}/fixtures/pictures/hill.png;clickitem:segment_relief;wait:500;recipe:box")
  set_tests_properties(app_relief_card PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  # AP-4.3: a twisted vase from a polygon prism in three clicks at most: the prism is chosen, then
  # "Decorate" and "Twist". The ring turns it further, and one undo takes back one change.
  add_test(NAME app_twisted_vase
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-twisted-vase.png" --language de --size 1280x800
            --camera=20,35,260
            --simulate "put:prism;clickitem:group_decorate;expectflyout:decorate;clickitem:decorate_deform.twist;recipe:box,prism,deform;expect:twist,90;expectflyout:;wait:1500;grab:twist,-60,0,6;least:twist,95;menu:undo;expect:twist,90;menu:undo;recipe:box,prism;menu:redo;recipe:box,prism,deform")
  set_tests_properties(app_twisted_vase PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 180 RUN_SERIAL TRUE)
  # ... and the numbers of a bend with its axis in the right column (English, for its picture).
  add_test(NAME app_deform_bend
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-deform-bend.png" --language en --size 1280x800
            --camera=20,35,260
            --simulate "selectall;menu:deform.bend;recipe:box,deform;expect:bend,45;clickitem:segment_x;wait:500;set:bend,60;expect:bend,60")
  set_tests_properties(app_deform_bend PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 180 RUN_SERIAL TRUE)
  # Ablauf C, steps 1, 2 and 6 (AP-4.2): star and ball are melted together, the slider makes them
  # softer, and with 6 instead of 8 points everything is calculated again.
  add_test(NAME app_flow_c_melt
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-flow-c-melt.png" --language de --size 1280x800
            --camera=20,40,200
            --simulate "clickitem:bodyRow_0;menu:delete;put:star;value:points,8;value:radius,35;value:innerRadius,17.5;value:height,6;value:x,0;value:y,0;put:sphere;value:radius,10;value:x,0;value:y,0;value:z,-4;recipe:star,sphere;selectall;flyout:combine;clickitem:combine_melt;recipe:star,sphere,smoothCombine;expect:softness,2;wait:1500;pullitem:slider_softness,-20,0,5;least:softness,3;menu:undo;expect:softness,2;menu:redo;least:softness,3;step:0;value:points,6;expect:points,6;wait:2500;step:2;least:softness,3;recipe:star,sphere,smoothCombine;wait:1500")
  set_tests_properties(app_flow_c_melt PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
  # Ablauf C, step 3 (AP-5.3): the hanging loop is dragged out of the library onto a tip of the
  # star, where it catches (the tip lies 30 mm from the middle, the loop is 10 mm high beyond it).
  # A larger star takes it along; with 6 points its tip is still there.
  foreach(_theme light dark)
    add_test(NAME app_flow_c_loop_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-flow-c-loop-${_theme}.png" --language de
              --size 1280x800 --theme ${_theme} --camera=0,70,220
              --simulate "clickitem:bodyRow_0;menu:delete;put:star;value:points,8;value:radius,30;value:innerRadius,15;value:height,6;value:x,0;value:y,0;expectextent:maxy,30;clickitem:leftTab_library;wait:600;pullitem:part_eyelet,549,62,12;wait:1500;expectextent:maxy,40;step:0;value:radius,35;expectextent:maxy,45;value:points,6;expectextent:maxy,45;recipe:star,cylinder,box,combine,cylinder,combine,dock,combine;menu:selectnone;wait:1000")
    set_tests_properties(app_flow_c_loop_${_theme} PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
  endforeach()
  # A kit (AP-5.8): begun from the shapes, a few options, saved, opened again, and gone on with by
  # a double click on its group. Every option is one step to undo.
  foreach(_theme light dark)
    add_test(NAME app_kits_sign_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-kits-sign-${_theme}.png" --language de
              --size 1280x800 --theme ${_theme} --camera=0,60,220
              --simulate "clickitem:bodyRow_0;menu:delete;flyout:shapes;clickitem:kit_nameSign;expecttext:kitName,Namens- und Türschild;expectundo:startKit;clickitem:kitOption_shape_star;expectundo:kitOption;menu:undo;expectundo:startKit;clickitem:kitOption_shape_round;clickitem:kitNext;clickitem:kitNext;clickitem:kitText_0;typetext:Emma;save:${CMAKE_BINARY_DIR}/app_kits_${_theme}.fission;expectmodified:0;menu:close;wait:500;open:${CMAKE_BINARY_DIR}/app_kits_${_theme}.fission;wait:800;doubleclickitem:groupHead_0;expecttext:kitName,Namens- und Türschild;clickitem:kitOption_shape_star;expectundo:kitOption;expectmodified:1;clickitem:kitStep_3;clickitem:kitOption_mount_screws;clickitem:kitStep_0;clickitem:kitMore;wait:1500")
    # What the person changed: the pencil, and the question before it is replaced.
    add_test(NAME app_kits_question_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-kits-question-${_theme}.png" --language de
              --size 1280x800 --theme ${_theme} --camera=0,60,220
              --simulate "clickitem:bodyRow_0;menu:delete;search:türschild,kit.nameSign;runcommand:kit.nameSign;step:0;value:cornerRadius,2;clickitem:kitOption_shape_star;expecttext:kitQuestion,Das hast du selbst angepasst;expectundo:setValue;clickitem:kitKeep;expectundo:setValue;clickitem:kitOption_shape_star;clickitem:kitTakeOver;expectundo:kitOption;menu:undo;clickitem:kitOption_shape_hexagon;wait:1500")
    # Every tile shows the person's own model; the dice leave a kept step alone, and the same code
    # gives the same again.
    add_test(NAME app_kits_pictures_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-kits-pictures-${_theme}.png" --language de
              --size 1280x800 --theme ${_theme} --camera=0,60,220
              --simulate "clickitem:bodyRow_0;menu:delete;runcommand:kit.nameSign;kitpictures;clickitem:kitOption_shape_round;kitpictures;wait:500")
    add_test(NAME app_kits_dice_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-kits-dice-${_theme}.png" --language de
              --size 1280x900 --theme ${_theme} --camera=0,60,220
              --simulate "clickitem:bodyRow_0;menu:delete;runcommand:kit.nameSign;clickitem:kitStep_4;clickitem:kitLock;clickitem:kitSurprise;expectundo:kitThrow;menu:undo;expectundo:startKit;clickitem:kitMore;clickitem:kitSeed;typetext:7K3QX2;expectundo:kitThrow;clickitem:kitCombinations;clickitem:kitCombinationKeep;typetext:Nacht;clickitem:kitCombinationKeep;typetext:Flur;clickitem:kitCombinationRemove_1;expecttext:kitCombinationGone,Flur;kitpictures;wait:500")
    # The vases (AP-5.11): the safety note of the first step, the vase mode of the last one, and what
    # to do in the slicer when exporting.
    add_test(NAME app_kits_vases_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-kits-vases-${_theme}.png" --language de
              --size 1280x1000 --theme ${_theme} --camera=20,25,520
              --simulate "clickitem:bodyRow_0;menu:delete;runcommand:kit.vases;expecttext:kitStepNote,Nur mit LED-Teelicht;clickitem:kitStep_1;clickitem:kitOption_silhouette_amphora;expectundo:kitOption;clickitem:kitStep_2;clickitem:kitOption_section_star;clickitem:kitStep_3;clickitem:kitOption_twist_left;clickitem:kitStep_5;wait:2500;expecttext:kitVaseMode,Passt nicht;clickitem:kitOption_print_vaseMode;wait:2500;expecttext:kitVaseMode,Passt zum Vasenmodus;kitpictures;clickitem:kitStep_1;kitpictures;wait:500")
    add_test(NAME app_kits_vases_print_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-kits-vases-print-${_theme}.png" --language de
              --size 1280x1000 --theme ${_theme} --camera=20,25,520
              --simulate "clickitem:bodyRow_0;menu:delete;runcommand:kit.vases;clickitem:kitStep_5;clickitem:kitOption_print_vaseMode;menu:export;wait:2500;expecttext:exportVaseMode,Passt zum Vasenmodus;kitpictures;wait:500")
    # A small printer with a wide nozzle: greyed out, with the reason, and still there to take.
    set(_kit_data "${CMAKE_BINARY_DIR}/kit-printer-${_theme}")
    file(WRITE "${_kit_data}/settings.ini" "[General]\nprinterId=custom-1\nfirstRunDone=true\n")
    file(WRITE "${_kit_data}/printers/custom-1.json" [=[
{"id": "custom-1", "brand": "", "model": "Klein", "bed": {"x": 80, "y": 80, "z": 100}, "nozzle": 0.6,
 "layerHeight": 0.3, "minWall": 1.2, "holeCorrection": 0.2, "clearance": 0.2, "colours": 1, "slicer": "orca", "source": ""}
]=])
    add_test(NAME app_kits_printer_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-kits-printer-${_theme}.png" --language de
              --size 1280x900 --theme ${_theme} --camera=0,60,220
              --simulate "clickitem:bodyRow_0;menu:delete;runcommand:kit.nameSign;clickitem:kitStep_2;expecttext:kitTooLarge,80;clickitem:kitOption_font_plain;expecttext:kitDoubt,0;clickitem:kitTakeAnyway;expectundo:kitOption;clickitem:kitOption_font_italic;kitpictures;wait:500")
    add_test(NAME app_kits_printer_clean_${_theme} # no work of the last run to bring back
      COMMAND ${CMAKE_COMMAND} -E rm -rf "${_kit_data}/recovery")
    set_tests_properties(app_kits_printer_clean_${_theme} PROPERTIES FIXTURES_SETUP kit_printer_${_theme})
    set_tests_properties(app_kits_printer_${_theme} PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env};FISSION_DATA_DIR=${_kit_data}" TIMEOUT 240 RUN_SERIAL TRUE
      FIXTURES_REQUIRED kit_printer_${_theme})
    set_tests_properties(app_kits_pictures_${_theme} app_kits_dice_${_theme} PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
    set_tests_properties(app_kits_sign_${_theme} app_kits_question_${_theme}
                         app_kits_vases_${_theme} app_kits_vases_print_${_theme} PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
  endforeach()
  # The kits below the shapes, and every step of the bar in English.
  add_test(NAME app_kits_shapes
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-kits-shapes.png" --language de --size 1280x900
            --simulate "flyout:shapes;wait:1500")
  add_test(NAME app_kits_mount
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-kits-mount.png" --language en --size 1280x800
            --camera=0,60,220
            --simulate "clickitem:bodyRow_0;menu:delete;flyout:shapes;clickitem:kit_nameSign;clickitem:kitStep_2;clickitem:kitOption_lettering_engraved;clickitem:kitOption_font_typewriter;clickitem:kitStep_4;clickitem:kitOption_colours_wood;clickitem:kitStep_3;clickitem:kitOption_mount_hang;wait:1500")
  set_tests_properties(app_kits_shapes app_kits_mount PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
  # AP-5.3c: a block on a face is pushed along by its arrow and turned by its ring (rule 1).
  foreach(_theme light dark)
    add_test(NAME app_loop_handles_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-loop-handles-${_theme}.png" --language de
              --size 1280x800 --theme ${_theme} --camera=20,50,200
              --simulate "step:0;value:width,60;value:depth,60;value:height,10;value:x,0;value:y,0;filter:face;clickmm:0,0,10;clickitem:leftTab_library;wait:600;clickitem:part_eyelet;wait:1500;recipe:box,cylinder,box,combine,cylinder,combine,dock,combine;grab:along,40,0;least:along,3;grab:across,0,-70;least:across,4;grab:turn,40,0;least:turn,5;wait:1000")
    set_tests_properties(app_loop_handles_${_theme} PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
  endforeach()
  # AP-5.3d: a body is saved as a building block: the card with another side chosen in the view, and
  # the whole way from the card into the library and onto a face.
  foreach(_theme light dark)
    add_test(NAME app_own_part_card_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-own-part-card-${_theme}.png" --language de
              --size 1280x900 --theme ${_theme} --camera=20,50,200
              --simulate "step:0;value:width,40;value:depth,30;value:height,12;value:x,0;value:y,0;clickitem:bodyRow_0;menu:savepart;wait:800;clickitem:ownPartSize_1;clickitem:ownPartSide;expecthint:Klicke die ebene Fläche an;clickmm:0,0,12;wait:600;expecttext:ownPartSideText,Die angeklickte Fläche. Ihre Mitte kommt dahin, wo du den Baustein ansetzt.;wait:800")
    add_test(NAME app_own_part_flow_${_theme}
      COMMAND ${_fission_gui_runner} ${_fission_app_exe}
              --smoke-test "${CMAKE_BINARY_DIR}/window-own-part-flow-${_theme}.png" --language de
              --size 1280x800 --theme ${_theme} --camera=0,70,220
              --simulate "step:0;value:width,50;value:depth,50;value:height,10;value:x,0;value:y,0;clickitem:bodyRow_0;menu:savepart;wait:800;clickitem:ownPartSave;wait:6000;expectextent:maxz,10;pullitem:ownPart_0,560,120,12;wait:2000;expectextent:maxz,20;menu:selectnone;clickitem:leftTab_library;wait:1000")
    set_tests_properties(app_own_part_card_${_theme} app_own_part_flow_${_theme} PROPERTIES
      ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
  endforeach()
  # ... the menu on its tile: deleted, and brought back by the card.
  add_test(NAME app_own_part_menu
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-own-part-menu.png" --language en --size 1280x800
            --camera=0,70,220
            --simulate "clickitem:bodyRow_0;menu:savepart;wait:800;clickitem:ownPartSave;wait:6000;rightclickitem:ownPart_0;wait:400;clickitem:menu_partDelete;wait:600;clickitem:notice_undo;wait:600;rightclickitem:ownPart_0;wait:400;clickitem:menu_partRename;typetext:Stone;wait:800;rightclickitem:ownPart_0;wait:800")
  # ... a building block opened as a file is in the hand: the next click puts it down.
  add_test(NAME app_own_part_file
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-own-part-file.png" --language de --size 1280x800
            --camera=0,70,220
            --simulate "step:0;value:width,120;value:depth,60;value:height,10;value:x,0;value:y,0;open:${CMAKE_SOURCE_DIR}/resources/parts/eyelet.fissionpart;clickitem:viewport;expecthint:Der Baustein ist jetzt eine Gruppe;wait:1500;recipe:box,cylinder,box,combine,cylinder,combine,dock,combine;wait:500")
  set_tests_properties(app_own_part_menu app_own_part_file PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
  # ... the hook on an upright face, the hinge on the bed, and the library with all its blocks.
  add_test(NAME app_part_hook
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-part-hook.png" --language de --size 1280x1000
            --camera=30,25,220
            --simulate "step:0;value:width,60;value:depth,10;value:height,50;value:x,0;value:y,0;filter:face;clickmm:0,-5,25;clickitem:leftTab_library;wait:600;clickitem:part_wallHook;wait:1500;recipe:box,box,box,wedge,combine,dock,combine;clickitem:leftTab_library;wait:1000")
  add_test(NAME app_part_hinge
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-part-hinge.png" --language en --size 1280x1000
            --camera=30,35,160
            --simulate "clickitem:bodyRow_0;menu:delete;clickitem:leftTab_library;wait:600;clickitem:part_hinge;wait:2000;menu:selectnone;clickitem:leftTab_library;wait:1000")
  # ... a snap hook that is asked to catch further than PLA bends: the reason stands in its group.
  add_test(NAME app_part_snap
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-part-snap.png" --language de --size 1280x1400
            --camera=60,25,90
            --simulate "clickitem:bodyRow_0;menu:delete;clickitem:leftTab_library;wait:600;clickitem:part_snapHook;wait:2000;measure:Einhaken,3;wait:1500;expecttext:groupResult_0_4,= 1,11 mm;expecttext:groupLimit_0_4,So weit hakt die Nase wirklich ein. Mehr würde die Arme beim Einrasten zu stark biegen, und PLA bricht. Längere oder dünnere Arme erlauben mehr.;wait:1000")
  # ... the finger recess in an upright face.
  add_test(NAME app_part_grip
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-part-grip.png" --language en --size 1280x1000
            --camera=20,25,260
            --simulate "step:0;value:width,120;value:depth,30;value:height,60;value:x,0;value:y,0;filter:face;clickmm:0,-15,30;clickitem:leftTab_library;wait:600;clickitem:part_gripRecess;wait:2000;recipe:box,box,wedge,wedge,combine,dock,combine;menu:selectnone;clickitem:leftTab_library;wait:1000")
  set_tests_properties(app_part_snap app_part_grip PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
  set_tests_properties(app_part_hook app_part_hinge PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
  # ... with 6 points tip 8 is gone: nothing jumps, the step asks for help, one click puts the loop
  # on the nearest tip (the first picture shows the question, the second the answer).
  set(_loop_gone "clickitem:bodyRow_0;menu:delete;put:star;value:points,8;value:radius,30;value:innerRadius,15;value:height,6;value:x,0;value:y,0;clickitem:leftTab_library;wait:600;pullitem:part_eyelet,695,309,12;wait:1500;recipe:star,cylinder,box,combine,cylinder,combine,dock,combine;step:0;value:points,6;wait:1000;step:6;wait:800")
  add_test(NAME app_loop_tip_gone
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-loop-tip-gone.png" --language en --size 1280x1400
            --camera=0,70,220 --simulate "${_loop_gone};clickitem:problemBadge;wait:800")
  add_test(NAME app_loop_next_tip
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-loop-next-tip.png" --language de --size 1280x1400
            --camera=0,70,220
            --simulate "${_loop_gone};clickitem:problemBadge;wait:500;clickitem:problemAction_nextTip;wait:1500;expectextent:maxx,35.31;menu:selectnone;wait:500")
  set_tests_properties(app_loop_tip_gone app_loop_next_tip PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
  # ... a soft cut, in English, for its picture.
  add_test(NAME app_melt_subtract
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-melt-subtract.png" --language en --size 1280x800
            --camera=20,40,120
            --simulate "put:sphere;value:x,10;value:y,-10;value:z,10;selectall;menu:melt;recipe:box,sphere,smoothCombine;expect:softness,2;wait:1000;clickitem:segment_subtract;wait:1000;value:softness,4;expect:softness,4;wait:1500")
  set_tests_properties(app_melt_subtract PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 240 RUN_SERIAL TRUE)
  # Ablauf D step 7 (rule 11): "Distort" on a body with a hole asks first, and nothing has changed
  # until it is confirmed; "Stretch instead" changes nothing either and offers the faces to pull.
  add_test(NAME app_flow_d_distort
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-flow-d-distort.png" --language en --size 1280x800
            --camera=0,90,260 --simulate "hover:10,10;hover:10,10;drophole:cylinder,366,341;recipe:box,cylinder,combine;step:2;menu:deform.distort;wait:300;recipe:box,cylinder,combine;clickitem:notice_stretch;expecthint:Click a face and pull it;recipe:box,cylinder,combine;menu:deform.distort;wait:300;recipe:box,cylinder,combine;clickitem:notice_distort;recipe:box,cylinder,combine,deform;expect:stretchX,100;menu:undo;recipe:box,cylinder,combine")
  set_tests_properties(app_flow_d_distort PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 180 RUN_SERIAL TRUE)
  # ... the card itself, in German, for its picture.
  add_test(NAME app_distort_card
    COMMAND ${_fission_gui_runner} ${_fission_app_exe}
            --smoke-test "${CMAKE_BINARY_DIR}/window-distort-card.png" --language de --size 1280x800
            --camera=20,35,200 --simulate "selectall;menu:deform.distort;wait:300;recipe:box")
  set_tests_properties(app_distort_card PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env}" TIMEOUT 90 RUN_SERIAL TRUE)
  add_test(NAME app_start_time
    COMMAND ${_fission_gui_runner} ${Python3_EXECUTABLE}
            "${CMAKE_SOURCE_DIR}/scripts/tools/check_startup.py" ${_fission_app_exe})
  set_tests_properties(app_start_time PROPERTIES
    ENVIRONMENT "${_fission_gui_env};${_fission_lsan_env};${_fission_budget_env}" TIMEOUT 180)

  # Window tests that do not fit the packaged program on macOS, each with its reason. They are
  # switched off visibly ("Not Run (Disabled)" in the ctest list), never weakened. Empty so far:
  # the first CI runs show which ones need an entry (see docs/arbeitspakete/anleitungen/pflege.md, P22).
  set(_fission_app_tests_not_on_macos "")
  if(APPLE AND FISSION_APP_UNDER_TEST)
    foreach(_test IN LISTS _fission_app_tests_not_on_macos)
      set_tests_properties(${_test} PROPERTIES DISABLED TRUE)
    endforeach()
  endif()
endif()

endif()
