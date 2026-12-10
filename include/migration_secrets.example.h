#pragma once
// Copy to migration_secrets.h and supply a private, device-specific password.
// Accept 12-63 printable ASCII characters; recommend 16 random letters/digits.
// Or run: py tools/create_migration_key.py
// Never use this example value on a device.
constexpr const char* MIGRATION_RECOVERY_AP_KEY = "REPLACE_WITH_PRIVATE_RANDOM_KEY";
