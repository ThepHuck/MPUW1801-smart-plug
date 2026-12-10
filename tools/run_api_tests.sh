#!/bin/sh
set -eu
ulimit -c 0
cd "$(dirname "$0")/.."
bearssl_root="${BEARSSL_ROOT:-/mnt/c/Users/luke/.platformio/packages/framework-arduinoespressif8266/tools/sdk/ssl/bearssl}"
json_root="${ARDUINOJSON_ROOT:-.pio/libdeps/mpuw1801/ArduinoJson/src}"
g++ -std=c++17 -Wall -Wextra -Werror -g -fsanitize=address,undefined -Itest/api_support -Itest/clock_support -Itest/support -Iinclude -I"$json_root" -I"$bearssl_root/inc" -I"$bearssl_root/../../include" test/test_api.cpp src/api.cpp src/api_keys.cpp src/config_auth.cpp src/device_services.cpp src/portal.cpp src/schedule_web.cpp src/schedule_clock.cpp src/schedules.cpp src/storage.cpp src/power.cpp src/network.cpp src/time_zone.cpp .tests/sha2small.o .tests/hmac.o .tests/dec32be.o .tests/enc32be.o -o .tests/test_api
.tests/test_api
g++ -std=c++17 -Iinclude -fsyntax-only test/test_api_policy.cpp
