# Performance — Lumen 1.0.6

The launcher opens almost instantly on repeat launches in this test. These are
measurements of Lumen itself, not Minecraft performance or a cross-machine guarantee.

Windows 11 x64 · AMD Ryzen 5 5500 · 16 GB RAM · native C++/Qt build.

| Launch | Visible, responsive window | Idle working set | Private commit |
| --- | ---: | ---: | ---: |
| First launch of the new binary | 4.6196 s | 63.77 MiB | 56.48 MiB |
| 2 | 0.1870 s | 63.59 MiB | 56.36 MiB |
| 3 | 0.1823 s | 63.66 MiB | 56.59 MiB |
| 4 | 0.1835 s | 63.46 MiB | 56.43 MiB |
| 5 | 0.1862 s | 63.63 MiB | 56.41 MiB |
| Median | 0.186 s | 63.6 MiB | 56.4 MiB |

## Method

Five sequential launches, each using a fresh, empty, isolated profile. The
window remains visible and unminimized. There are no game processes, signed-in
accounts, animated backgrounds or enabled MCP server. Network requests are
blocked by the test profile's local proxy.

Startup is measured from process creation to discovery of a visible main
window that responds to a Windows message. Discovery runs at 5 ms intervals.
Memory is sampled six seconds later using Windows process counters. Working
set is resident RAM, including shared pages; private commit is a different
counter, not additional resident RAM to add to the working set.

The first launch is included rather than silently discarded. Normal OS file
caching applies; this is not a cold-boot benchmark. A new binary, disk speed,
security scanning, installed instances and background activity can affect the
result. Other configurations and machines will differ.

Measured executable SHA-256:
`bb54d5f2d522d40251b9c2ffb0c5a0f5b10eadf168b46ffb20365d20188fbdf4`.
