"""Use a private uploader wrapper: no password in command lines or debug logs."""
Import("env")
from os.path import join

if env.GetProjectOption("upload_protocol") == "espota":
    framework = env.PioPlatform().get_package_dir("framework-arduinoespressif8266")
    env.Replace(
        UPLOADER=join(env.subst("$PROJECT_DIR"), "tools", "private_espota.py"),
        UPLOADERFLAGS=["--tool", '"' + join(framework, "tools", "espota.py") + '"',
                       "--project", '"$PROJECT_DIR"', "--ip", "$UPLOAD_PORT"],
    )
