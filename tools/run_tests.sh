#!/bin/sh
set -eu
ulimit -c 0
cd "$(dirname "$0")/.."
mkdir -p .tests
g++ -std=c++17 -Wall -Wextra -Werror -g -fsanitize=address,undefined -Itest/support -Iinclude test/test_core.cpp src/storage.cpp src/network.cpp src/power.cpp src/schedules.cpp src/time_zone.cpp -o .tests/test_core
.tests/test_core
g++ -std=c++17 -Wall -Wextra -Werror -g -fsanitize=address,undefined -Itest/support -Iinclude test/test_schedules.cpp src/schedules.cpp src/storage.cpp src/power.cpp src/time_zone.cpp -o .tests/test_schedules
.tests/test_schedules
g++ -std=c++17 -Wall -Wextra -Werror -g -fsanitize=address,undefined -Itest/clock_support -Itest/support -Iinclude test/test_schedule_clock.cpp src/schedule_clock.cpp src/schedules.cpp src/storage.cpp src/power.cpp src/time_zone.cpp -o .tests/test_schedule_clock
.tests/test_schedule_clock
g++ -std=c++17 -Iinclude -fsyntax-only test/test_reboot_schedule.cpp
g++ -std=c++17 -Wall -Wextra -Werror -g -fsanitize=address,undefined -Itest/portal_support -Itest/support -Iinclude test/test_portal.cpp src/portal.cpp src/schedule_web.cpp src/time_zone.cpp -o .tests/test_portal
.tests/test_portal
g++ -std=c++17 -Wall -Wextra -Werror -g -fsanitize=address,undefined -Itest/http_support -Iinclude test/test_http_server.cpp -o .tests/test_http_server
.tests/test_http_server
bearssl_root="${BEARSSL_ROOT:-/mnt/c/Users/luke/.platformio/packages/framework-arduinoespressif8266/tools/sdk/ssl/bearssl}"
python3 -c 'import hashlib; h=hashlib.pbkdf2_hmac("sha256",b"fixture-password",bytes(range(16)),10000); print("static const unsigned char expected[32]={"+",".join(str(x) for x in h)+"};")' > .tests/expected_pbkdf2.h
gcc -I"$bearssl_root/inc" -I"$bearssl_root/src" -c "$bearssl_root/src/hash/sha2small.c" -o .tests/sha2small.o
gcc -I"$bearssl_root/inc" -I"$bearssl_root/src" -c "$bearssl_root/src/mac/hmac.c" -o .tests/hmac.o
gcc -I"$bearssl_root/inc" -I"$bearssl_root/src" -c "$bearssl_root/src/codec/dec32be.c" -o .tests/dec32be.o
gcc -I"$bearssl_root/inc" -I"$bearssl_root/src" -c "$bearssl_root/src/codec/enc32be.c" -o .tests/enc32be.o
g++ -std=c++17 -Wall -Wextra -Werror -Iinclude -I.tests -I"$bearssl_root/inc" -I"$bearssl_root/../../include" test/test_config_crypto.cpp src/config_auth.cpp .tests/sha2small.o .tests/hmac.o .tests/dec32be.o .tests/enc32be.o -o .tests/test_config_crypto
.tests/test_config_crypto
sh tools/run_api_tests.sh
