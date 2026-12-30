# Testing in this workspace

Run test commands through `tools/test-xvfb` from the repository root. Run one
suite at a time so the resource limits also bound the combined test load.
Keep build-only commands separate. For example,

```sh
tools/test-xvfb build64/wine build64/dlls/d2d1/tests/x86_64-windows/d2d1_test.exe d2d1 --outline-only
tools/test-xvfb make -C build64 -j2 dlls/d2d1/tests/check
```

The runner uses a temporary Wine prefix and home, Xvfb, software rendering
and a systemd user service. It requires Xvfb, xauth, xdpyinfo and a working
systemd user manager. The default deadline is 180 seconds. Set
`WINE_TEST_TIMEOUT` to a positive number of seconds for longer runs.

If isolation fails, diagnose the runner before retrying. Keep tests off the
user's desktop, hardware GPU and existing Wine prefixes. Never stop a shared
Wine server or display. Report tests that require hardware or desktop
integration separately.
