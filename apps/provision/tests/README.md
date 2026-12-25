# Provisioning validation

```sh
bash tests/native/run.sh
bash tests/host/provisioning-self-test.sh
.venv/bin/pio run -e provision_es3c28p
```

Native tests cover bounded decoding, binary values, malformed frames, separate
app namespaces and the absence of an export/read command. The pseudo-terminal
host fixtures run the real client against a simulated store and cover writes,
status, deletion, namespace isolation, wrong firmware, serial locking and no
secret output. They do not validate physical NVS or USB hardware.

Physical acceptance (use disposable test tokens):

- [ ] Upload provisioning firmware and provision a test Wi-Fi pair.
- [ ] Store distinct test tokens under two app IDs; `has` reports both present.
- [ ] Remove the source token files from the workspace. Upload starter, reboot,
  and verify Wi-Fi reconnects without a local header or credential entry.
- [ ] Upload bring-up, reboot and verify the same saved connection works.
- [ ] Return to provisioning; `has` reports both app keys still present.
- [ ] Replace/delete one app key and confirm the other remains present.

No destructive flash erase is required for these checks. Preserve the existing
working Wi-Fi unless a replacement network is intended. On-device write/read
correctness and retention across app uploads remain separate from host fixtures.
