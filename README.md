# D1MM3R

A small Windows screen dimmer whose darkness stays out of screenshots and screen recordings.

One fader per screen, on/off button, tray menu, optional hotkeys. A single portable `.exe`, no installation.

## How it dims

1. **Graphics card** (gamma table): happens right before the picture goes to the monitor, so no window can flash in front of it. Windows allows roughly 50 % this way, the rest is added by 3.
2. **Windows effect** (Magnification API), if 1 is not possible, for example with HDR.
3. **Overlay**: a black window above everything that Windows leaves out of captures. Needs Windows 10 version 2004 or newer.

The method in use is shown at the bottom right of the window.

## Build

On Linux with MinGW-w64: `bash build.sh`
