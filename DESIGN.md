# Architecture and measurements

## Routing

Blood tracks the active screen and the actual key binding assigned to each pressed key. A Windows keyboard hook exists only while the PC is sending. On macOS the Quartz event tap passes local events through. Both platforms exclude injected events from forwarding. Windows and left Option remain pending until another input or a release distinguishes a launcher chord from ordinary use. The launcher sends one complete chord and ignores auto-repeat until the trigger is released. F12 and a screen change clear the deferred state. Reference counts keep a shared Command key down until its final owner releases it.

The native adapters enumerate extended displays once per session with EnumDisplayMonitors and CGGetActiveDisplayList. Windows requests per-monitor DPI awareness and uses virtual-desktop absolute mouse injection. Quartz works in global display coordinates. The adapters subtract the virtual origin before routing and restore the native coordinate system for posting and parking. Negative origins are valid. An adjacent monitor sharing vertical space on the peer-facing side makes the intervening edge internal.

When more than one screen is present, the initial ordered queue carries two records per screen in top-to-bottom order. Kind 9 carries the exit flag and normalized origin. Kind 10 carries width and height. The same acknowledgement, duplicate suppression and retry rules apply to those records as to key transitions. The six-screen bound leaves room for four additional records in the first packet. With one display the header dimensions suffice. Subsequent movement packets retain their existing size.

Blood matches exposed panels by vertical rank when their counts agree. It maps height within the matched panel in both directions. Unequal exit counts use the full height as a fallback. A vertical stack selects the row first and clips horizontal movement to its real bounds. Crossing into an inset row cannot trigger immediate release on that same motion. Other layouts project out-of-bounds motion to the nearest visible rectangle. The old wire format alone lacks the layout, so use matching builds on both peers.

Windows rearms the left edge when it successfully parks the returning cursor ten pixels inside the display. The next report can cross directly, including a leftward move to one pixel from the left edge. The Mac requires rightward motion to cross its right edge. On entry, a short reversal at the seam cannot cancel the crossing for the first 90 ms or until the pointer is at least 24 pixels inside the destination, whichever comes first. F12 and explicit releases bypass this guard.

The editing profile changes left Ctrl to Option for word and paragraph navigation and deletion on macOS. Matching keys in the other direction resolve deferred Option directly to Ctrl. Plain Home and End temporarily own Command through two virtual bindings. In the other direction, the router suspends Ctrl while physical Command selects a line boundary with a horizontal arrow. Shift remains independent and releases use the stored binding. Repeated key-down transitions are tagged as repeats in Quartz.

The switcher translates the held modifier before sending Tab. Repeated Tab and Shift transitions preserve the switcher, while a different chord restores ordinary behavior. The profile uses physical key positions and makes no assumptions about the active application. See [shortcuts.blood](motor/shortcuts.blood).

## Transport

[Deskflow](https://github.com/deskflow/deskflow/blob/f9db2f5d1c0c052c39f6ecb257d1f1b244fcae84/src/lib/net/TCPSocket.cpp#L283-L285) disables Nagle's algorithm. Ordered delivery can still wait for missing bytes. [Lan Mouse](https://github.com/feschber/lan-mouse#encryption) uses DTLS. Enlace experiments with absolute pointer positions and cumulative scrolling over authenticated UDP. Performance depends on the network, OS and display.

Each 72-byte little-endian header precedes up to 16 outstanding transitions of 16 bytes each. Key and button transitions carry the pointer coordinates from the event. The receiver applies each identifier once and checks the final scroll total on exit. A 32-packet drain processes queued input without waiting for a full batch. It can skip obsolete intermediate positions, which may affect drawing. A synthetic 24 ms pause with 24 queued positions and a drag requires three position injections instead of replaying all 24.

Windows transmits the first pointer position after idle immediately. During ordinary continuous motion it combines pointer-only reports within 2 ms of a previous motion transmission. Each delta updates the absolute position, even near screen edges. When movement stops the next due send includes the final position. Clicks, keys, drags, scrolling and screen changes bypass the rate limit. Unacknowledged transitions normally retry after about 6 ms. After movement stops, two state refreshes are scheduled about 4 and 8 ms apart. The idle heartbeat interval is 50 ms. Missed packets, OS scheduling and timers can change these timings. A full input queue, exhausted transition window or 500 ms without valid traffic ends the session. The receiver attempts to release pressed keys and buttons on shutdown.

### Keyboard diagnostics in 0.8.0

During remote capture only, the Windows input thread requests above-normal priority if it was running at normal priority. The previous priority is restored on release. The mouse and keyboard share that thread. The peer protocol and heartbeat rate are unchanged.

The sender reports aggregate timing after release and acknowledgement, or incomplete counts on shutdown. Its key-down count includes modifiers, repeats and translated shortcuts. A 16-slot table stores the first send time of each outstanding key-down by transition ID. Retries never overwrite that time. A cumulative acknowledgement gives a round trip including receiver work, retransmissions, the return path and sender scheduling. It is not a one-way estimate. The sender loop peak includes intentional polling waits. The hook age is a coarse Windows uptime estimate in milliseconds, subject to system clock granularity. The queue peak covers local enqueue to dequeue. The send peak covers preparation and dispatch, including any duplicate.

The receiver compares the kernel arrival time of each delivered key-down packet with its sender timestamp, relative to the best offset seen in a ten-second window of all accepted packets. The first packet in each window sets the baseline. Missing or invalid timestamps are excluded from the relative measurement. This measures excess transit of the accepted copy, so earlier lost copies are visible only in acknowledgement timing. Clock drift and system clock changes can affect the estimate.

The receiver pairs the socket clock with a monotonic clock sample near the read. It includes validation and dispatch time when estimating how long data has waited before OS posting. Key posting duration ends when the OS call returns. Application rendering time is outside this measurement. No per-key timing series, key codes, text or new event payloads are logged or sent for diagnostics.

### Optional live burst recovery

Starting in 0.8.0 the Mac delivers the newest available position directly by default. Set `ENLACE_SMOOTH=1` on the Mac for the following 0.7.0 behavior.


After at least 25 ms between accepted packets, the Mac looks for three or more changes of position in one nonblocking drain. A pointer-only jump of at least 12 points within one display qualifies. The receiver posts the midpoint immediately, moves halfway through the remaining distance at 4 ms and posts the exact destination at 8 ms. These deadlines are checked by the existing loop. A late wake skips obsolete steps. Timing is subject to OS scheduling and display refresh.

Fresh movement supersedes the unposted steps. A repeated refresh of the same target leaves the deadline intact. Input transitions, drags, scroll changes and exit cancel the correction. No future positions are inferred. A gap before arrival is still a gap. The effect on visible motion needs hardware testing.

### Fixed motion pacing in 0.5.1

Live Windows-to-Mac motion uses the 2 ms target interval. Version 0.5.1 confines adaptive pacing to the comparison below. Older peers can still receive acknowledgements for control messages, but pacing requests cannot slow live motion. The sender adds no prediction or playback delay.

During the adaptive benchmark phases, three arrivals with at least 12 ms of estimated excess delay within a 500 ms window can trigger slower reporting. This requires valid socket timestamps. The receiver sends reliable transition kind 8, code 8, only when its own transition queue is empty or holds a single RTT request, at most once every 750 ms. The Windows sender checks the request acknowledges the current adaptive window. The target interval increases from 2 to 8 ms for one second at a time. Renewals can extend it. A crossing cancels the test and resets the pacing state.

### Wireless delivery in 0.4.1

Version 0.4.0 sent extra return packets during motion. Large arrival delays persisted in Wi-Fi tests. Version 0.4.1 removes that stream while keeping acknowledgements and idle heartbeats. The Windows input socket requests the non-adaptive qWAVE multimedia traffic class for interactive traffic. If the API or policy is unavailable the socket continues with ordinary UDP. A successful request does not guarantee priority at the access point. The Mac requests the responsive-data socket service class. Both peers request a 256 KiB receive buffer. OS policies can override these requests. Windows requests 1 ms timer precision during remote control. macOS runs the input loop at interactive QoS.

## Reading ENLACE RX

The sequence field contains relative transmission time in microseconds and a rolling 16-bit counter. The receiver compares successive intervals instead of absolute clock readings. No clock synchronization is required. On supported sockets local kernel timestamps also estimate how long each packet waited between arrival and the application read. Invalid or implausible sample ages are excluded.

| Field | Meaning |
|---|---|
| samples, timed | Accepted intervals and intervals with remote send times |
| seq_gaps | Skipped sequence numbers, including reordering and drops |
| delays_12ms | Receive intervals at least 12 ms longer than the corresponding send interval |
| extra_max_us | Largest excess between application read intervals and remote send intervals |
| smoothed | Same-display burst corrections started on the Mac |
| settled | Corrections reaching the final scheduled step before interruption |
| batch_max | Largest batch read during reception, including authenticated duplicates |
| inject_max_us | Longest pointer posting call, excluding display refresh |
| timestamps | Number of usable socket timestamps. If zero, ignore both socket fields |
| queue_max_us | Maximum measured time from kernel timestamp to application read |
| ingress_extra_us | Maximum excess interval at kernel arrival relative to transmission |
| loop_max_us | Longest receiver loop interval, including waits and processing |
| ingress_12ms | Intervals with at least 12 ms of excess at socket arrival, estimated from consecutive valid timestamps |
| duration_ms | Elapsed time across receiver intervals, including idle time |
| ingress_25ms, ingress_50ms | Nested counts of intervals with at least 25 or 50 ms of excess arrival time |
| pace_requests | Always zero for live input in 0.5.1. Kept for comparisons with older versions |

A high ingress value with a small local queue is consistent with delayed delivery before the socket timestamp. A high queue and a long loop suggest receiver scheduling or processing. These maxima can occur at different times. Driver batching and clock adjustments affect estimates. The metrics cannot prove a Wi-Fi cause or identify delays before capture. Compare equivalent 20-second movements, screen settings and polling rates on Wi-Fi and Ethernet when possible.

## Startup and latency checks

Before authentication completes, each peer retries every 250 ms regardless of the number of queued displays. New hellos receive an immediate response. A waiting notice clears only the provisional peer echo, keeping the local challenge and validation rules intact. Input hooks start after a valid response. Active sessions retain the 500 ms timeout.

During the virtual comparison the Mac sends at most one input-free kind 11 request every 50 ms when the transition queue is empty. The ordinary authenticated acknowledgement closes the sample. Only one request can be pending. Round trips include both event loops and retries. The bounded table holds 512 samples and uses nearest-rank percentiles. A long pause can suppress new samples. Read the sample count and the FLOW gaps alongside the percentiles. These timings cannot be divided by two to infer a one-way input delay.

Run `python3 tests/latency.py` to measure the encrypted transport over Linux loopback. Both processes share a monotonic clock. The interval begins at synthetic enqueue and ends at simulated posting. This excludes device polling, physical networking, OS injection and display refresh.

The first three runs each send 500 pointer changes interleaved with 500 key transitions. The next three use 500 pointer updates and 50 key transitions each, first with normal delivery and then with simulated one-way stalls. The test adapter either holds the outgoing datagrams and releases them in order or drops them during each stall. The requested durations are 85, 100, 120 and 405 ms. The adapter releases on the first send after the deadline and prints the actual duration. The real session timeout remains 500 ms.

Read `motion_gaps_50ms` alongside the posting percentiles. Coalescing can hide a long gap when only the newest position survives. The two catch-up times run from the first resumed send until the receiver reaches the latest pre-release position and posts the last pending key transition, respectively. These measurements isolate recovery work from the simulated outage. They do not identify the cause of a real network interruption.

## Virtual motion benchmark

Version 0.8.1 starts the comparison once, 750 ms after connection if both desktops are local. If remote control is already active at that point, the first Windows F12 return after at least ten seconds of remote control can start it. Local control returns immediately. Windows sends authenticated updates over the existing socket for four six-second phases, in fixed, adaptive, adaptive, fixed order. The fixed target is 2 ms. The adaptive phases reproduce the 2 ms baseline and temporary 8 ms backoff used for live input in 0.5.0. Reliable kind 7 codes 11 through 15 mark the boundaries. Both timers use the Windows 1 ms precision request. Crossing cancels the test. There is no automatic change to future settings.

Each new serial represents a new virtual position under continuous motion. The Mac counts only the latest position after each receive batch, before any live recovery steps. The phase marker closes the previous interval. A burst delivering 30 queued positions in one batch counts as one update. No test coordinates or input events are posted to the OS. The clock is local to the receiver, so no clock synchronization is needed.

| ENLACE FLOW field | Meaning |
|---|---|
| mode, duration_ms | Fixed or adaptive mode and observed duration, about 12 seconds per mode |
| updates | Intervals between virtual position deliveries |
| gaps_50ms | Intervals of at least 50 ms without a new delivery |
| worst_us | Longest delivery gap in microseconds |
| stale_ms | Sum of time exceeding 16.667 ms per gap, using a nominal 60 Hz frame budget |
| source_50ms | Sender intervals of at least 50 ms between consecutive sequence numbers |
| ingress_50ms | At least 50 ms of excess time at socket arrival compared with send intervals |
| stamps | Number of valid socket timestamps. Zero means ingress measurements are unavailable |
| pace_requests | Requests for slower reporting. If zero, adaptive and fixed have the same target rate |
| before_socket | Gaps of 50 ms or more with at least 80% of the wait before the first accepted packet reached the socket |
| after_socket | Gaps of 50 ms or more with at least 80% of the wait after that arrival |
| mixed, unknown | Other long gaps with a usable timestamp, and those without one |
| before_ms, after_ms | Total estimated time in each segment of all timestamped gaps of 50 ms or more, including mixed gaps |

For each batch, the first valid packet explains when fresh data was first available, even if the last packet determines the position to deliver. Estimate its arrival by subtracting the socket queue age from the read time. If the packet was queued before the previous flush, count only time since that flush. The four categories sum to `gaps_50ms`. The 80% cutoff is a descriptive heuristic. The totals use the full gap, while `stale_ms` uses time beyond a frame budget across all intervals. Sender scheduling, packet drops, Wi-Fi and drivers can all contribute to the first segment. The second includes local scheduling, draining and processing. Neither includes screen refresh.

Prefer fewer long gaps and less stale time over a single best or worst sample. If the windows differ in duration, compare counts per second and stale time divided by duration. The three gap metrics can overlap. They are not interchangeable. A display refresh is not directly observed. One run cannot isolate a radio, network, driver or application cause. Compare several runs with the same equipment and conditions. The Linux loopback fixture pauses the receiver for 81 ms in the fixed phase and delays three sends by 68 ms each in the adaptive phase. These synthetic faults test classification. They do not measure relative performance.

## Selective redundancy

Inspired by [BloodDesk's native viewer](https://github.com/Dafenxz0/blooddesk/blob/70a46eb6b8e47b1c393f98cc563d6657af841bbf/native/viewer_win32.c#L1205-L1233), Enlace sends a second copy on the first transmission of a new key or button transition. Both use the same serial and transition IDs. Existing ordering and acknowledgement checks suppress duplicates. Later retries and motion-only packets keep a single send. This addresses lost key and button packets. It cannot repair an interruption in motion delivery.

## Trust boundaries

Pair only your own machines. The shared 32-byte pairing secret stays on disk. Sessions exchange fresh random identifiers and reject stale serials. [libhydrogen](https://github.com/jedisct1/libhydrogen/tree/552f78fa3c23b676a858cf7914e91187ff339427) secretbox uses separate contexts for input and network probes. This is experimental software without an independent security review. The update channel uses a separate signing key. Only the synthetic fixtures print key events.
