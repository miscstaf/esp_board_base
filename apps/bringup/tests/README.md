# Bring-up validation

The existing [serial runners](../../../tests/host/) remain at their stable
paths so editor tasks and established commands keep working. They exercise
this application, not the starter or provisioning firmware. Common transport,
report parsing and fixture tests are shared there.

```sh
.venv/bin/pio run -e es3c28p_av_buildcheck
bash tests/native/run.sh
bash tests/host/self-test.sh
bash tests/host/session-self-test.sh
# After uploading bringup_es3c28p:
bash tests/host/run.sh /dev/ttyACM0 es3c28p report
bash tests/host/run.sh /dev/ttyACM0 es3c28p ui
bash tests/host/peripherals.sh /dev/ttyACM0 es3c28p all
```

Use the remaining network suites from the [test guide](../../../tests/README.md)
with reachable services. Record a new hardware result for a changed firmware;
old manual passes remain evidence for their original images.
