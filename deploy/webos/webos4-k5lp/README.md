# Lower latency and 1440p on webOS 4 TVs with the Realtek K5LP chip

Tested on a single TV (LG 75UM7570PSB, webOS 4.10). Nothing here is active on other platforms.

| Piece | What it does |
|---|---|
| `ss4s.patch` | Changes to `third_party/ss4s`. NDL: offers up to 2560x1440 and 150 Mbps when the helper library is present. SMP: adds an end-of-sequence NAL after each HEVC frame, so the decoder starts at once (about 18 ms less) |
| `libsslocks/` | Helper library loaded with the app. It fixes OpenSSL locking and an NDL deadlock on disconnect, adds the H.264 end-of-sequence NAL, sets the decoder up for H.264 above 1080p, and can report frame timing to the PC |

## Build

```sh
git -C third_party/ss4s apply ../../deploy/webos/webos4-k5lp/ss4s.patch   # then build the app as usual
deploy/webos/webos4-k5lp/build.sh out/                                    # makes out/libsslocks.so
```

`libsslocks.so` goes in the app's `lib` folder and must be loaded before `libNDL_directmedia.so.1`. On the test TV this is done through the app's `lib/libcurl.so.4`, which depends on it.

## Off switches

Create the file in the app's `cache` folder: `eos.off` (H.264 marker) or `smp-eos.off` (HEVC marker) for the next stream, `ndl-hires.off` (above 1080p) after restarting the app. Frame timing is only sent if `cache/phase.host` holds the PC's address.

## Warning

`SetResourceInfo` must only go to the decoder. Sent to the video output it hangs the firmware and the TV reboots.
