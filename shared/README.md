# Shared platform libraries

| Library | Public interface | Responsibility |
| --- | --- | --- |
| BoardSupport | [display](./board_support/include/board/display.h), [touch](./board_support/include/board/touch_input.h), [I²C](./board_support/include/board/shared_i2c.h), [codec](./board_support/include/board/es8311_audio.h) | Hardware transport, backlight/BOOT and guarded controller access. No application screens. |
| Connectivity | [Wi-Fi service](./connectivity/include/network/wifi_service.h) | Bounded worker, reconnection, scans and persistent successful credentials. |
| Secrets | [store](./secrets/include/secrets/store.h) | App-specific NVS secrets and compatible shared Wi-Fi provisioning. |
| UI | [runtime](./ui/include/ui/runtime.h), [configuration](./ui/include/lv_conf.h) | LVGL RGB565 partial buffer, input registration and single-task ownership. No business widgets. |
| Security resources | [verified client](./security/include/network/verified_client.h), [UTC validity](./security/include/network/certificate_time.h), [CA](./security/certs/isrg-root-x1.pem) | CA/hostname and explicit chain-date checks, with optional hostname-preserving IP routing; no credentials. |

Application-specific test behavior stays in bring-up. The display and LVGL
runtime were extracted from its existing transport, preserving the 48-row
internal draw buffer, synchronous RGB565 transfer and 10 ms input timer.
Touch polling and codec configuration retain their guarded shared I²C adapter.
The codec API currently supports the validated fixed 16 kHz format only.

To read an application secret, supply a buffer and use the returned byte length:

```cpp
#include "secrets/store.h"
unsigned char token[512];
size_t length = 0;
if (device_secrets::read("myapp", "api-key", token, sizeof(token), length)) {
    // Use token[0..length); do not print it. Clear the buffer after use.
}
```

Use a separate application ID for each app. Secret namespaces do not prevent
other firmware from reading the flash. See [architecture](../docs/architecture.md)
and [provisioning](../tools/provisioning/README.md).
