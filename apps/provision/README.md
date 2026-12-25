# USB provisioning application

> **4.0-inch ESP32-S3:** Read the [board porting guide](../../docs/bringup-4inch.md) first. The ES3C28P upload examples target only the 2.8-inch board.

This firmware accepts bounded `SP1` protocol commands over native USB. It has
no Wi-Fi worker or UI. Backlight and amplifier remain off. It stores compatible
Wi-Fi credentials or app-specific secret blobs in NVS and never returns their
contents. Upload it only when provisioning/changing secrets, then upload the
desired normal application again. NVS is preserved by both uploads.

See the [tool guide](../../tools/provisioning/README.md) for all commands and
[tests](./tests/README.md) for automated and physical coverage.
