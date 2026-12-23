# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

# AP-4.2: where the time goes when a distance field becomes a mesh. Not part of the program.
add_executable(fission_spike_smooth_combine extraction.cpp)
target_link_libraries(fission_spike_smooth_combine PRIVATE fission_geometry manifold::manifold)
