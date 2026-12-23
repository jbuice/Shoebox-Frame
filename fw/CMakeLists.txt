# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Only build what main/ asks for: no WiFi, no Bluetooth, no TCP/IP in the image.
idf_build_set_property(MINIMAL_BUILD ON)
file(STRINGS version.txt PROJECT_VER LIMIT_COUNT 1)
if(PICPAK_BENCH)
    string(APPEND PROJECT_VER "-bench${PICPAK_BENCH}")
endif()
project(picpak_family)
