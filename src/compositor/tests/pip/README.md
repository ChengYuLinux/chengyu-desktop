<!--
    SPDX-FileCopyrightText: None

    SPDX-License-Identifier: CC0-1.0
-->

# Picture-in-Picture demo

## Build and run

```sh
cmake -B build
cmake --build build --parallel
build/bin/piptest
```

KWin and its Window Behavior placement settings enable the `xx_pip_v1`
protocol by default. The upstream default comes from KDE KWin commit
`889db019b596040bf79ad06a3f1b548fe20ccb65`.

## Test the packaged Chengyu session

- Log in through the Chengyu SDDM session and start Firefox as a native
  Wayland client. Play a video, open its Picture-in-Picture control, and
  check that moving or resizing the PiP surface follows the selected
  placement behavior.
- Open System Settings → Window Management → Window Behavior → Movement
  and Placement. Check the PiP placement controls with the environment
  variable unset, and verify the selected placement with a new PiP window.
- Start a fresh test session with `KWIN_WAYLAND_SUPPORT_XX_PIP_V1=0` in
  KWin's environment. Check that `xx_pip_v1` is absent from `wayland-info`.
  Launch the KCM with the same environment and check the controls are hidden.
  An explicit value of `1` enables the protocol and controls.
