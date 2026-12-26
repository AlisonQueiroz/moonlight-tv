# Lower latency and 1440p on webOS 4 TVs with the Realtek K5LP chip

Tested on a single TV (LG 75UM7570PSB, webOS 4.10). Nothing here is active on other platforms.

| Piece | What it does |
|---|---|
| `ss4s.patch` | Changes to `third_party/ss4s`. NDL: offers up to 2560x1440 and 150 Mbps when the helper library is present. SMP: adds an end-of-sequence NAL after each HEVC frame, so the decoder starts at once (about 18 ms less), and reports each frame to the helper library. SMP also spaces the video timestamps evenly: with arrival times the TV sometimes chose a 59.94 Hz panel rate, and the delay swept a whole frame every 16 s |
| `libsslocks/` | Helper library loaded with the app. It fixes OpenSSL locking and an NDL deadlock on disconnect, adds the H.264 end-of-sequence NAL, sets the decoder up for H.264 above 1080p, measures when each picture reaches the screen (for "Total latency (est.)" in the statistics), and can report frame timing to the PC |

## Build

```sh
git -C third_party/ss4s apply ../../deploy/webos/webos4-k5lp/ss4s.patch   # then build the app as usual
deploy/webos/webos4-k5lp/build.sh out/                                    # makes out/libsslocks.so
```

`libsslocks.so` goes in the app's `lib` folder and must be loaded before `libNDL_directmedia.so.1`. On the test TV this is done through the app's `lib/libcurl.so.4`, which depends on it.

## Off switches

Create the file in the app's `cache` folder: `eos.off` (H.264 marker), `smp-eos.off` (HEVC marker) or `smp-pts.off` (even timestamps) for the next stream, `ndl-hires.off` (above 1080p) after restarting the app. Frame timing is only sent if `cache/phase.host` holds the PC's address.

## Recommended bitrate

With the helper library present, "Use recommended" in Basic Settings offers measured values at 60 fps: 720p 30, 1080p 60, 1440p 80 and 4K (SMP, H.265) 60 Mbps. More than that hardly improves the picture, even in scenes full of small moving detail. Between 40 and 80 Mbps the bitrate costs about 1 ms.

## Latency without the overlay

`touch /tmp/moonlight-stats.on` on the TV: while streaming, a line per second goes to `/tmp/moonlight-stats.log`, also with the overlay hidden. Delete the file to stop. Having the overlay open made no measurable difference to the latency.

## Warning

`SetResourceInfo` must only go to the decoder. Sent to the video output it hangs the firmware and the TV reboots.
