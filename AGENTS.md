# Working on esp_board_base

- For a 4.0-inch ESP32-S3, start with the [porting guide](docs/bringup-4inch.md).
  Identify the PCB model and revision first. ES3C40P is a candidate, not an
  alias for the existing ES3C28P. If identification is missing, ask for a
  photo of the markings or a vendor link before selecting pins or flashing.
- Preserve the ES3C28P profile. Keep hardware differences in board profiles
  and adapters, not app-specific pin tables. Check every source filter and
  inherited build flag; the default environment targets the 2.8-inch board.
- Run the [offline tests and builds](docs/architecture.md#validation).
  Report compile checks separately from observations on the actual device.
  Keep credentials, serial captures and completed hardware reports private.
