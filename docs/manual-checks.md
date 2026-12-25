# Final checks needing a person

Run the [automated suite](../tests/README.md) first. Use this checklist afterwards;
no manual interaction is required during the saved network/stability scripts.
Record observations per physical unit and firmware hash in
[results](./results/), using the [template](./results/TEMPLATE.md).

## Network and controls

- [ ] Save a working network, power-cycle and check for automatic reconnection.
  Verify the restored password is masked and HTTPS can obtain a fresh clock.
- [ ] After the stability run, tap **Run again** on **Internet HTTPS**. Confirm
  readable PASS results and responsive touch, then use **Controls** to try the
  counter and brightness. Serial event/timing checks cannot establish feel.
- [ ] Close the serial monitor and confirm touch and BOOT brightness still work.
- [ ] On a test AP you can safely switch off, interrupt the AP for at least
  30 seconds, try local controls while offline, then restore it. Confirm the
  UI stays usable and association/IP return. Tap **Run again** after reconnection.
  The automated station-drop test leaves the AP available and covers a different
  recovery case. Do not interrupt a shared network without arranging it first.
- [ ] On the Wi-Fi page, try an incorrect password for your own test network,
  then restore the correct one. Confirm a bounded attempt, retry indication,
  responsive controls and successful recovery. Keep credentials out of logs;
  reboot after a failed attempt and confirm the last successfully saved network
  still connects. **Stop** must halt retries without erasing it. Finally verify
  **Forget** removes the saved network and restores flashed defaults; re-enter
  the desired network afterwards.
- [ ] If the LAN backend is needed, select a network that can reach the
  development computer. Internet access alone does not establish LAN reachability.
  Use the private local
  configuration for the desired default, following the [backend guide](../examples/backend/README.md).
  With the server reachable, confirm a stable ON/OFF caption during background
  polling and one confirmed state change per physical tap.
- [ ] During a manual backend outage, verify visible stale/error state and
  responsive local controls, then restore normal service. The
  [automated fault test](../tests/host/backend-recovery.sh) already covers server
  unavailability, invalid JSON, oversized responses and HTTP 503; visible feel
  and messages are the remaining human observation.

## RGB and audio

Use the [peripheral example](../examples/peripherals/README.md), environment
`es3c28p_av`. Finish the driver checks first; their serial result does not prove
emitted light or audible sound.

- [ ] Tap **RGB: red / green / blue**. Observe dim red → green → blue → white
  → off, approximately 0.8 seconds each. Confirm order and that it ends off.
- [ ] With the supplied speaker connected, tap **Speaker: 3 quiet tones**.
  Confirm three clean, quiet ascending beeps.
- [ ] Tap **Microphone: 10 s level**, speak or clap near the microphone, and
  confirm RMS/peak respond to sound.

## Additional checks for every new board/display

- [ ] Match the PCB, MCU, flash/PSRAM, panel and touch controller to its profile.
  Save a factory backup before replacing firmware where needed.
- [ ] Run display colors/pattern: red/green/blue/white/black, readable text,
  unmirrored orientation, all borders and corner labels, smooth moving dot.
- [ ] Check the full brightness cycle with BOOT, including restoring a dark screen.
- [ ] Tap all five touch targets, drag across the grid, release and check edges.
  Repeat separately for each supported orientation. Larger physical panels
  require their own validation; host geometry tests cover layout only.
- [ ] Check keyboard finger accuracy, spaces/symbols, cursor, Show/Hide and
  Done/Cancel on the actual panel. Do not put credentials in screenshots or logs.
- [ ] Repeat local controls, network recovery and HTTPS observation on that unit.

Rotation, touch IRQ/multitouch, SD and battery/power behavior do not yet
have complete implemented hardware diagnostics here. They are separate future
work, rather than items that can be passed by the current automation.
