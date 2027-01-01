# Enlace 0.8.1

Share a keyboard, mouse and trackpad between a Mac desktop on the left and a Windows desktop on the right. Move through the facing outer edge of either desktop to switch computers. Press **F12 on the sending keyboard** to return. On a Mac keyboard you may need Fn+F12.

[Download the latest release](https://github.com/GeovannyGil/enlace/releases/latest) · [Update and rollback guide](UPDATES.md) · [Protocol and diagnostics](DESIGN.md)

**Experimental software.** Windows x64 and macOS 15+ on Apple Silicon or Intel support input sharing. Linux x64 supports network diagnostics. The builds are cross-compiled and tested with simulated input on Linux. Physical keyboard layouts, accessibility permissions and application behavior require on-device testing. Project signatures are separate from Authenticode and Apple notarization. Do not disable system protections.

## Updating from an earlier release

Return with F12, stop both terminals with Ctrl+C and reopen your existing launchers. The launcher checks for a signed engine before starting. Look for `Enlace 0.8.1 connected` on each computer. Keep your existing pairing key. Launching the engine directly bypasses updates.

## Connecting

Start either side first. Input stays local until the authenticated handshake completes. Check that each `ENLACE START` line lists the other computer's `local` address and port as its `peer`. Windows listens on UDP 40311 and the Mac on UDP 40312. If an address changed, correct the IPv4 argument in the other computer's launcher. Keep these addresses private when sharing logs publicly.

After five seconds and then once per minute, `ENLACE WAIT` reports the latest interval. Press Ctrl+C locally to cancel. A successful send only means the OS accepted the datagram.

- With zero received packets, check both launchers, network access and firewall permissions for the application.
- If packets arrive but none authenticate, check that both working folders contain the same private `enlace.key`. Never paste its contents into a report.
- If authenticated packets arrive but the handshake stalls, check both versions and restart both sides.
- A bind error may indicate another instance is already using the port.

After connecting, 500 ms without valid traffic still ends the session and returns control locally. Restart both launchers in that case.

## Multiple displays

Use extended desktop mode and arrange the displays in the operating system settings. Enlace reads the layout at startup. Look for `ENLACE DESKTOP | displays=2` on each two-display system. Restart both processes after connecting a monitor, changing scaling, rotating a display or editing the arrangement.

For two stacked monitors on each side, the upper displays connect to each other and the lower displays connect to each other. The primary display can be in either row. Cross the left edge of either Windows monitor or the right edge of either Mac monitor. Entry height is proportional within the matching row. Move up or down to reach the other display on the same computer. Returning through the edge or pressing F12 uses the current row.

With two stacked Windows screens and one Mac screen, both left edges lead to the Mac. Enlace scales the combined Windows height to the Mac screen. With side-by-side displays, the internal edge stays local. Use the outer edge facing the other computer. Run 0.8.1 on both computers for layout-aware routing.

## Keyboard shortcuts

Local keyboards retain their normal behavior. These translations apply when crossing to the other machine. Use left-side modifiers unless specified. Either Shift key works.

| Action | Windows keyboard controlling macOS | macOS keyboard controlling Windows |
|---|---|---|
| Switch apps | Alt+Tab → Command+Tab | Command+Tab → Alt+Tab |
| Cycle backwards | Alt+Shift+Tab → Command+Shift+Tab | Command+Shift+Tab → Alt+Shift+Tab |
| Open Raycast | Windows+Space → Option+Space | Option+Space → Windows+Space |
| Start dictation | Shift+Alt+M → Command+Shift+M | Command+Shift+M → Shift+Alt+M |
| Copy or paste | Ctrl+C/V → Command+C/V | Command+C/V → Ctrl+C/V |
| Cycle tabs | Ctrl+Tab → Control+Tab | Control+Tab → Ctrl+Tab |

### Editing text across systems

| Action | From Windows to Mac | From Mac to Windows |
|---|---|---|
| Delete a word backward or forward | Left Alt or left Ctrl + Backspace/Delete → Option + Backspace/Forward Delete | Option + Backspace/Forward Delete → Ctrl + Backspace/Delete |
| Move by word | Left Ctrl or left Alt + Left/Right → Option + Left/Right | Option + Left/Right → Ctrl + Left/Right |
| Move by paragraph | Left Ctrl or left Alt + Up/Down → Option + Up/Down | Option + Up/Down → Ctrl + Up/Down |
| Reach either end of the line | Home/End → Command + Left/Right | Command + Left/Right → Home/End |
| Reach either end of the document | Ctrl + Home/End → Command + Up/Down | Command + Up/Down → Ctrl + Home/End |

Add either Shift key to a movement shortcut to extend the selection. Shift + Up/Down extends by a visual line. Windows + Left/Right also sends Command + Left/Right to a Mac. Held keys follow the sender's repeat events. On a MacBook, Fn + Backspace normally produces Forward Delete. Editors, terminals and browsers can assign different actions to these shortcuts. Test with disposable text first.

Hold Alt and press Tab repeatedly to cycle. Release Alt to select the app. macOS switches applications and may group several windows. Either Windows key followed by Space sends one Option+Space per Space press. Windows alone and other Windows key combinations still use Command. Right Ctrl stays Control on the Mac for terminal shortcuts. Alt+Space is also Option+Space. Option+Tab on a Mac keyboard sends Alt+Tab to Windows.

Raycast must already use these shortcuts on each computer. Enlace does not install Raycast, inspect the foreground app or change any system bindings. The launcher gesture and dictation shortcut are part of the default profile.

## First setup

1. Close other input-sharing apps. Download the Enlace ZIP from Releases and extract it into a private, writable folder on both machines. Open a terminal in that folder. The automatic GitHub source archives do not include binaries.
2. Use the computers' actual LAN IPv4 addresses in place of the examples below. The Mac is represented by `192.0.2.1` and the PC by `192.0.2.2`. Use your own machines on a trusted private network. Restrict firewall rules to the peer address. Do not forward these ports on your router.
3. Generate a pairing key **once** on Windows and privately transfer the resulting `enlace.key` to the Mac folder. Anyone with this key and network access could send input. Never commit or share the key.

```powershell
.\enlace.exe keygen
```

4. On macOS, grant Accessibility and Input Monitoring to the terminal or app running Enlace in System Settings → Privacy & Security. Restart the terminal if needed. For Intel Macs, substitute `iniciar-mac-intel` and `enlace-mac-intel` for the corresponding Apple Silicon names.
5. Start both peers within a minute of each other. On macOS run

```sh
chmod +x ./iniciar-mac ./enlace-mac
./iniciar-mac 192.0.2.2
```

On Windows run

```powershell
.\iniciar.exe 192.0.2.1
```

6. Try crossing without held buttons or modifiers. The Windows mouse goes left to enter the Mac. The Mac trackpad goes right to enter Windows. After returning you can swipe straight back through the edge. During the first 90 ms near the seam, small reversals are ignored for switching screens. Test with an empty document before using important applications. To stop, return to local control and press Ctrl+C in the terminal. Restart both peers if the connection times out.

### Checking typing under load

On each computer, stop Enlace locally and reopen the existing launcher. Use the Windows keyboard on the Mac in a plain text editor for 20 seconds. Press F12 on Windows and compare the lines from the same session. Try the same text while background work is running and once it finishes. Keep the editor, display and network unchanged. Also type locally into the same editor using the Mac keyboard.

- Windows prints `ENLACE TX`. Check `hook_max_ms`, `input_queue_max_us`, `loop_25ms`, `send_max_us` and `ack_50ms`. The acknowledgement includes the return trip.
- The Mac prints `ENLACE KEYS` if it received any key-downs. Check `extra_25ms` for unusual arrival delay, `queue_max_us` for local waiting and `post_max_us` for event posting. These timings end before the editor paints a character.
- Reports contain aggregate counts and timings only. You can share the report lines without sharing the text or your pairing key.

The 500 ms timeout also occurs when you close the other endpoint. It releases remote control. Start both peers again to reconnect.

### Optional burst smoothing

Direct delivery is the default. Set `ENLACE_SMOOTH=1` in the Mac launcher's environment to enable the 0.7.0 experiment for that run.


When the Mac receives a burst of pointer movement after a gap, it can cover the remaining distance in up to two extra steps over a target of 8 ms. New movement takes priority. Clicks, drags, keyboard events, scrolling and display crossings bypass the correction. There is no extrapolation during a network gap.

After returning, look for `smoothed` and `settled` in ENLACE RX. The first counts corrections started, the second counts corrections that reached their target before a new action replaced them. These counters describe the live receiver. The virtual benchmark still measures raw delivery.

### Measuring pauses

Live Windows-to-Mac motion now uses a fixed 2 ms target interval. Adaptive pacing is confined to the benchmark. It cannot change live pointer behavior. The first position after idle, key transitions, clicks, drags and scrolls still bypass the interval.

1. Open both launchers. Stay on the local desktops for 25 seconds after connection. The automatic comparison sends virtual updates for 24 seconds. Crossing to the other computer cancels the running test immediately.
2. Read the two `ENLACE FLOW` lines on the Mac. Compare `gaps_50ms` and `stale_ms` between the fixed and adaptive windows. Lower is better. If adaptive shows zero `pace_requests`, both windows used the same target interval.
3. Read `ENLACE RTT` on the Mac for round-trip times in microseconds, including retries. Check the median, p95, p99, maximum, and `rtt_50ms` count. A pending sample is excluded. Restart both peers to repeat the test.
4. For live diagnostics, cross to the Mac, move or type, and press F12 on Windows. The Mac prints `ENLACE RX` and, after typing, `ENLACE KEYS`. Compare with `ENLACE TX` on Windows.

For each gap of at least 50 ms, the Mac estimates how much time passed before the first usable packet reached the socket and how much elapsed afterward. Compare `before_ms` and `after_ms`. Missing timestamps are counted separately as `unknown`.

The benchmark measures when a new position would be ready for delivery. Actual mouse capture, cursor posting and display refresh are outside this benchmark. See [the measurement guide](DESIGN.md#virtual-motion-benchmark) for interpretation. Only aggregate counts and timings are printed.

To test UDP without capturing input, start `./enlace-mac echo 192.0.2.2` on the Mac and run `.\enlace.exe probe 192.0.2.1` on Windows. Stop echo with Ctrl+C. The probe reports round-trip microseconds for up to 300 responses, counting timeouts separately. Windows receives on UDP 40311 and the Mac on 40312. Probe and echo use 40313 and 40314.

### Limitations

Up to six active displays per computer within a 65,536 by 65,536 desktop. Stacked pairs and horizontal rows are the tested layouts in simulation. Irregular mosaics, mirrored screens and mixed scaling still need on-device validation. Windows may display a parked local cursor. Scroll works on both axes but multi-finger gestures and precision touchpad emulation are outside this version. Clipboard contents and video stay local. The initial key table targets ANSI positions. Validate ISO, AltGr, dead keys, media keys and input methods with the actual layout. Secure desktops and elevated applications can reject input.

## Development

The session, shortcut mapping, timing and update policy are written in [Blood 0.0.27](https://github.com/anomalyco/blood/releases/tag/v0.0.27). C adapters provide platform input, sockets and libhydrogen. Use LLVM and the Windows SDK on Windows, Xcode command line tools on Apple Silicon or Clang 19 on Linux.

```sh
cd motor
blood check
blood test
blood lint
blood build motor.main --release -o ../enlace
```

Use an .exe suffix on Windows. For a local development build run the engine directly with `win PEER_IP` or `mac PEER_IP`. Run `./scripts/test.sh` on Linux for the full automated suite. Set `ENLACE_LONG_TEST=1` to include a 61-second startup delay. The tests use temporary keys and loopback UDP ports 40311, 40312, 40321 and 40322. See [UPDATES.md](UPDATES.md) for release builds.

MIT license for Enlace. The vendored libhydrogen library uses the ISC license. Additional notices are under `licencias`.
