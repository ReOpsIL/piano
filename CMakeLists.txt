# Hammerklavier — engine library, offline tools and tests.
# (The macOS app itself is built with SwiftPM: see Package.swift.)
cmake_minimum_required(VERSION 3.21)
project(Hammerklavier VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_subdirectory(engine)
