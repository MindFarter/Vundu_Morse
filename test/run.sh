#!/bin/sh
# Runs the checks on your computer, no board needed.
# Ubuntu/Debian: sudo apt install g++ libmbedtls-dev
set -e
cd "$(dirname "$0")/.."
mkdir -p test/build
# CXXFLAGS and LDFLAGS let you point at Mbed TLS if it is somewhere unusual.
build() { g++ -std=c++17 -Wall -Wextra -Imodule $CXXFLAGS "$@" $LDFLAGS -lmbedcrypto; }
build test/test_message.cpp module/message.cpp -o test/build/test_message
build -Itest/fake test/test_storage.cpp module/storage.cpp module/message.cpp -o test/build/test_storage
test/build/test_message
test/build/test_storage
