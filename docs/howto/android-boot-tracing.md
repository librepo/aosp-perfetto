# Recording traces on Android boot

Since Android 13 (T), perfetto can be configured to automatically start
recording traces on boot. This can be useful to profile the boot process.

## Steps

* Create a file with the desired [trace configuration](/docs/concepts/config.md)
  in Text format (not binary).
* Put the file on the device at `/data/misc/perfetto-configs/boottrace.pbtxt`:
  ```
  adb push <yourfile> /data/misc/perfetto-configs/boottrace.pbtxt
  ```
* Enable the perfetto\_boottrace service:
  ```
  adb setprop persist.debug.perfetto.boottrace 1
  ```
* Reboot the device.
* The output trace will be written at
  `/data/misc/perfetto-traces/boottrace.perfetto-trace`
  ```
  adb pull /data/misc/perfetto-traces/boottrace.perfetto-trace
  ```
  **N.B.:**
  * The file will appear after the recording has stopped (be sure to set
    `duration_ms` to a reasonable value in the config) or after the first
    `flush_period_ms`
  * perfetto overwrites `/data/misc/perfetto-traces/boottrace.perfetto-trace`,
    but it might not be able to do so if the file has a different owner.
* `boottrace.perfetto-trace` can now be opened in
  [ui.perfetto.dev](https://ui.perfetto.dev/)

## Caveats
* The trace will start only after persistent properties are loaded, which
  (depending on the use case) might not be early enough in the boot process.
* The command to start the trace is implemented as oneshot init service.
