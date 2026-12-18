# UniCube physical AirCube test

IP addresses shown below are documentation examples.

December 7, 2026. AirCube AC at `192.0.2.240`, OpenWrt 25.12.6, kernel 6.12.112. Ran the shipped standalone ELF from a temporary directory, using an isolated inform peer on the Ubuntu builder. Both radios and all five BSS remained configured and visible at the same channels before and after. A separate SSH session succeeded during the run. The kernel OOM event count was unchanged.

## Inform and recovery

CBC enrollment succeeded and stored the controller key in the temporary session file. The device switched to GCM, received a 59,419-byte JSON configuration, and skipped applying it. The test peer closed the third connection without a reply. UniCube reported the failure and resumed authenticated informs when the peer answered again. This test used a fixture controller. The AirCube lacked the stat utility used by the final audit command, so it did not independently record the file mode or copy the fixture log before cleanup. UniFi Network 10.4.57 compatibility was verified separately in emulation.

## Memory

All measurements are in KiB. Samples were collected approximately once per second. Peak agent RSS was **1,484 KiB**, maximum sampled current RSS was **1,364 KiB**, and maximum sampled anonymous RSS was **172 KiB**.

| Phase | Samples | Lowest MemAvailable | Median MemAvailable | Highest MemAvailable |
| --- | ---: | ---: | ---: | ---: |
| Before | 12 | 10,044 | 11,108 | 12,292 |
| Active | 52 | 8,368 | 9,548 | 10,880 |
| After | 10 | 10,476 | 11,452 | 11,888 |

Process RSS includes shared mappings. It was below 2 MiB during this run. MemAvailable varied with system activity, and the kernel did not expose smaps_rollup, so the run does not directly establish incremental system RAM under peak wireless load. This was an observation of the existing WLAN workload without injected traffic.

The agent and fixture were stopped, and the temporary test files were removed. No package installation, LED writes, network provisioning, or firmware flashing was part of this test.
