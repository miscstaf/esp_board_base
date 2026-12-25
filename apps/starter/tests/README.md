# Starter acceptance checks

Build independently using `.venv/bin/pio run -e starter_es3c28p`.
The repository build-isolation check verifies no bring-up or provisioning
entry point was compiled into this environment.

Physical checks for a newly flashed starter:

- [ ] Tap +1 repeatedly and verify the counter responds.
- [ ] Cycle BOOT brightness, including recovering a dark screen.
- [ ] With existing provisioned Wi-Fi, verify association/IP without entry.
- [ ] With the AP unavailable, verify local controls remain responsive.
- [ ] Switch back to bring-up and verify saved Wi-Fi. Reflash provisioning to check that test
  secrets remain present using the provisioning `has` command.
