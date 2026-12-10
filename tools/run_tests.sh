#!/bin/sh
set -eu
ulimit -c 0
cd "$(dirname "$0")/.."
mkdir -p .tests
g++ -std=c++17 -Wall -Wextra -Werror -g -fsanitize=address,undefined -Itest/support -Iinclude test/test_core.cpp src/storage.cpp src/network.cpp -o .tests/test_core
.tests/test_core
g++ -std=c++17 -Wall -Wextra -Werror -g -fsanitize=address,undefined -Itest/portal_support -Iinclude test/test_portal.cpp src/portal.cpp -o .tests/test_portal
.tests/test_portal
