"""Prevent uploading the backend compile fixture to real hardware."""

Import("env")


def refuse_upload(source, target, env):
    raise RuntimeError("This environment has dummy credentials and is compile-only. Use es3c28p_backend.")


env.AddPreAction("upload", refuse_upload)
