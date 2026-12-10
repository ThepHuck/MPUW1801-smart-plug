"""Generate a local bootstrap key without displaying it. Never overwrite an existing key."""
from pathlib import Path
import secrets
import string

def generate_password():
    """Recommended 16 uniformly random ASCII letters/digits; never display it."""
    alphabet=string.ascii_letters+string.digits
    return "".join(secrets.choice(alphabet) for _ in range(16))


def create_key_file(target):
    with target.open("x", encoding="ascii") as output:
        output.write('#pragma once\nconstexpr const char* MIGRATION_RECOVERY_AP_KEY = "')
        output.write(generate_password())
        output.write('";\n')


if __name__ == "__main__":
    target = Path(__file__).resolve().parents[1] / "include" / "migration_secrets.h"
    try:
        create_key_file(target)
    except FileExistsError:
        raise SystemExit("Existing private recovery key was preserved. Use the protected portal to change the device password.")
    print("Created ignored include/migration_secrets.h with a 16-character random alphanumeric password. Record it privately before deployment.")
