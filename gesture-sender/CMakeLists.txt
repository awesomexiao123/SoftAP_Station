# Gesture Sender - ESP-IDF Project
# Hand gesture recognition device that sends commands via HTTP

cmake_minimum_required(VERSION 3.5)

# Enable colored compiler output for easier debugging
add_compile_options(-fdiagnostics-color=always)

# Include ESP-IDF build system
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Project name
project(gesture_sender)
