# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

fission_add_library(fission_services
  SOURCES src/layer.cpp src/log.cpp src/startup_clock.cpp src/recent_files.cpp src/recovery_store.cpp src/autosave.cpp src/settings.cpp src/platform.cpp src/browser_files.cpp src/printer_profiles.cpp src/kit_combinations.cpp src/slicers.cpp
           src/part_store.cpp
    include/fission/services/slicers.h
    include/fission/services/printer_profiles.h
    include/fission/services/kit_combinations.h
    include/fission/services/browser_files.h
    include/fission/services/autosave.h
  PUBLIC fission_core Qt6::Core
  PRIVATE spdlog::spdlog nlohmann_json::nlohmann_json)

# The printers that come with the program (AP-3.1): the same files on every platform.
file(GLOB _fission_printer_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/resources/printers/*.json")
qt_add_resources(fission_services "printers"
  PREFIX "/fission/printers"
  BASE "${PROJECT_SOURCE_DIR}/resources/printers"
  FILES ${_fission_printer_files})
