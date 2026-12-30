# Architecture and measurements

## Routing

Blood tracks the active screen and the actual key binding assigned to each pressed key. A Windows keyboard hook exists only while the PC is sending. On macOS the Quartz event tap passes local events through. Both platforms exclude injected events from forwarding. Windows and left Option remain pending until another input or a release distinguishes a launcher chord from ordinary use. The launcher sends one complete chord and ignores auto-repeat until the trigger is released. F12 and a screen change clear the deferred state. Reference counts keep a shared Command key down until its final owner releases it.

Windows rearms the left edge when it successfully parks the returning cursor ten pixels inside the display. The next report can cross directly, including a leftward move to x=1. The Mac requires rightward motion to cross its right edge. On entry, a short reversal at the seam cannot cancel the crossing for the first 90 ms or until the pointer is at least 24 pixels inside the destination, whichever comes first. F12 and explicit releases bypass this guard.

The switcher translates the held modifier before sending Tab. Repeated Tab and Shift transitions preserve the switcher, while a different chord restores ordinary behavior. The profile uses physical key positions and makes no assumptions about the active application. See [shortcuts.blood](motor/shortcuts.blood).

## Transport

[Deskflow](https://github.com/deskflow/deskflow/blob/f9db2f5d1c0c052c39f6ecb257d1f1b244fcae84/src/lib/net/TCPSocket.cpp#L283-L285) disables Nagle's algorithm. Ordered delivery can still wait for missing bytes. [Lan Mouse](https://github.com/feschber/lan-mouse#encryption) uses DTLS. Enlace experiments with absolute pointer positions and cumulative scrolling over authenticated UDP. Performance depends on the network, OS and display.

Each 72-byte little-endian header precedes up to 16 outstanding transitions of 16 bytes each. Key and button transitions carry the pointer coordinates from the event. The receiver applies each identifier once and checks the final scroll total on exit. A 32-packet drain processes queued input without waiting for a full batch. It can skip obsolete intermediate positions, which may affect drawing. A synthetic 24 ms pause with 24 queued positions and a drag requires three position injections instead of replaying all 24.

Windows transmits the first pointer position after idle immediately. During ordinary continuous motion it combines pointer-only reports within 2 ms of a previous motion transmission. Each delta updates the absolute position, even near screen edges. When movement stops the next due send includes the final position. Clicks, keys, drags, scrolling and screen changes bypass the rate limit. Unacknowledged transitions normally retry after about 6 ms. After movement stops, two state refreshes are scheduled about 4 and 8 ms apart. The idle heartbeat interval is 50 ms. Missed packets, OS scheduling and timers can change these timings. A full input queue, exhausted transition window or 500 ms without valid traffic ends the session. The receiver attempts to release pressed keys and buttons on shutdown.

### Adaptive pacing in 0.4.3

The Mac counts changing positions with at least 12 ms of estimated excess arrival time and no outstanding transitions in that datagram. Three such arrivals within a 500 ms window can request a brief reduction in traffic. This requires valid socket timestamps. The receiver sends reliable transition kind 8, code 8, only when its own transition queue is empty, at most once every 750 ms. The Windows sender checks that the request acknowledges the current crossing and applies it once.

For one second after a request, the interval between ordinary Windows motion reports increases from 2 to 8 ms. Renewals can extend it. The first position after idle and input transitions remain immediate. A pending position supersedes the post-motion refresh. A crossing resets the state. The tradeoff is up to 6 ms of additional intentional spacing during backoff. A receiver cannot recover positions while packets are still in flight. This experiment targets queued traffic and does not predict movement.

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
| batch_max | Largest batch read during reception, including authenticated duplicates |
| inject_max_us | Longest pointer posting call, excluding display refresh |
| timestamps | Number of usable socket timestamps. If zero, ignore both socket fields |
| queue_max_us | Maximum measured time from kernel timestamp to application read |
| ingress_extra_us | Maximum excess interval at kernel arrival relative to transmission |
| loop_max_us | Longest receiver loop interval, including waits and processing |
| ingress_12ms | Intervals with at least 12 ms of excess at socket arrival, estimated from consecutive valid timestamps |
| duration_ms | Elapsed time across receiver intervals, including idle time |
| ingress_25ms, ingress_50ms | Nested counts of intervals with at least 25 or 50 ms of excess arrival time |
| pace_requests | Requests sent by the Mac to temporarily reduce motion traffic |

A high ingress value with a small local queue is consistent with delayed delivery before the socket timestamp. A high queue and a long loop suggest receiver scheduling or processing. These maxima can occur at different times. Driver batching and clock adjustments affect estimates. The metrics cannot prove a Wi-Fi cause or identify delays before capture. Compare equivalent 20-second movements, screen settings and polling rates on Wi-Fi and Ethernet when possible.

## Idle link check

With both peers on 0.4.2 or newer, the first Windows F12 return after at least 10 seconds of uninterrupted remote control starts a bounded check. Windows sends authenticated idle updates on the existing socket in four three-second phases targeting 2, 8, 8 and 2 ms intervals. Reliable transition kind 7 brackets the phases. The test runs while both computers have local control. The Windows keyboard hook is removed before the check starts. Windows requests 1 ms timer precision until completion or cancellation. A new crossing takes priority and cancels the check. Restart both peers to repeat.

The Mac groups equal-duration phases under `fast` and `slow` in `ENLACE LINK`. Compare `samples` to confirm the actual arrival rates differ. Check `stamps` for usable timestamps. If available, `late` counts excess arrival intervals of at least 12 ms and `max_us` is the largest excess. The `gaps` count includes reordered or missing serials. Compare delay counts over the equal time windows as well as peak delay. An improvement at the slower rate suggests a pacing experiment. These measurements cannot isolate the router, radio, OS or driver. The test does not automatically change live pacing.

## Trust boundaries

Pair only your own machines. The shared 32-byte pairing secret stays on disk. Sessions exchange fresh random identifiers and reject stale serials. [libhydrogen](https://github.com/jedisct1/libhydrogen/tree/552f78fa3c23b676a858cf7914e91187ff339427) secretbox uses separate contexts for input and network probes. This is experimental software without an independent security review. The update channel uses a separate signing key. Only the synthetic fixtures print key events.
