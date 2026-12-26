# Lower latency and 1440p on webOS 4 TVs with the Realtek K5LP chip

Tested on a single TV (LG 75UM7570PSB, webOS 4.10). Nothing here is active on other platforms.

| Piece | What it does |
|---|---|
| `ss4s.patch` | Changes to `third_party/ss4s`. NDL: offers up to 2560x1440 and 150 Mbps when the helper library is present. SMP: adds an end-of-sequence NAL after each HEVC frame, so the decoder starts at once (about 18 ms less), and reports each frame to the helper library. SMP also spaces the video timestamps evenly: with arrival times the TV sometimes chose a 59.94 Hz panel rate, and the delay swept a whole frame every 16 s. Video info that only differs by a tiny frame rate change is not passed on again: the TV wrote it to its settings database about 5 times a second |
| `libsslocks/` | Helper library loaded with the app. It fixes OpenSSL locking and an NDL deadlock on disconnect, adds the H.264 end-of-sequence NAL, sets the decoder up for H.264 above 1080p, measures when each picture reaches the screen (for "Total latency (est.)" in the statistics), and can report frame timing to the PC |

## Build

```sh
git -C third_party/ss4s apply ../../deploy/webos/webos4-k5lp/ss4s.patch   # then build the app as usual
deploy/webos/webos4-k5lp/build.sh out/                                    # makes out/libsslocks.so
```

`libsslocks.so` goes in the app's `lib` folder and must be loaded before `libNDL_directmedia.so.1`. On the test TV this is done through the app's `lib/libcurl.so.4`, which depends on it.

## Off switches

Create the file in the app's `cache` folder: `eos.off` (H.264 marker), `smp-eos.off` (HEVC marker) or `smp-pts.off` (even timestamps) for the next stream, `ndl-hires.off` (above 1080p) after restarting the app. Frame timing is only sent if `cache/phase.host` holds the PC's address.

## Profiles and recommended settings

With the helper library present, Basic Settings gets a "Profile" list, which sets the resolution, FPS, decoder, codec and bitrate together:

| Profile | Settings | Total latency (est.) | End to end, against the first | VMAF, scaled to 4K |
|---|---|---|---|---|
| Lowest latency | 1080p, SMP, H.265, 120 FPS, 60 Mbps | 46 ms | 0 | 85 |
| Balanced | 1440p, NDL, H.264, 60 FPS, 80 Mbps | 48 ms | +7 ms | 94 |
| Best picture | 4K, SMP, H.265, 60 FPS, 80 Mbps | 76 ms | +24 ms | 96 |
| Weak network | 1080p, SMP, H.265, 120 FPS, 20 Mbps | 43 ms | about the same | 77 |

VMAF is for a clip full of small moving detail (jellyfish); an ordinary clip gets above 96 in all of them. For comparison, 1080p at 60 FPS with NDL is 55 ms, +16 ms. End to end is from the picture on the PC to the output of the TV, 14 pictures each, one connection per row.

"Use recommended" does the same for the resolution chosen by hand; 720p gets SMP, H.265, 120 FPS and 30 Mbps.

## Latency without the overlay

`touch /tmp/moonlight-stats.on` on the TV: while streaming, a line per second goes to `/tmp/moonlight-stats.log`, also with the overlay hidden. Delete the file to stop. Having the overlay open made no measurable difference to the latency.

## Warning

`SetResourceInfo` must only go to the decoder. Sent to the video output it hangs the firmware and the TV reboots.

## 120 FPS

1080p also accepts 120 FPS, only with SMP and H.265. The panel still shows 60 images per second, but the delay is 10 to 15 ms shorter end to end when the PC screen runs at 120 Hz too. With any other decoder, codec or size the app warns in Basic Settings and uses 60.
