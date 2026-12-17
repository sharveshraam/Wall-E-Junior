# ESP-IDF project file for Wall-E Junior firmware.
# Build (requires ESP-IDF v5.x with esp32s3 target):
#   . $IDF_PATH/export.sh
#   idf.py set-target esp32s3
#   idf.py build
cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(wall_e_junior)
