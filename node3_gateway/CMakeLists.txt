# MedChain Node 3 – Gateway (ESP-IDF)
cmake_minimum_required(VERSION 3.22)

# Ortak basliklar (can_protocol.h, espnow_protocol.h)
set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/../components)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(node3_gateway)
