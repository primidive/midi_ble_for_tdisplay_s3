cmake_minimum_required(VERSION 3.16)

# Firmware version - shown on the Info screen and the OTA web page. Bump it for each OTA release.
set(PROJECT_VER "1.15.13")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(midi_controller)
