"""Embed the non-secret environment name before PlatformIO clones compiler environments."""
Import("env")
env.Append(CPPDEFINES=[("MPUW_BUILD_ENV", env.StringifyMacro(env.subst("$PIOENV")))])
