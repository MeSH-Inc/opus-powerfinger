# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(powerfinger LANGUAGES C)

target_include_directories(app PRIVATE ../core)
target_sources(app PRIVATE
  ../core/powerfinger.c
  src/main.c
  src/reports.c
  src/sensor.c
  src/usb.c
)
