# D1MM3R

A small Windows screen dimmer whose darkness stays out of screenshots and screen recordings.

One fader per screen, on/off button, tray menu, optional hotkeys. A single portable `.exe`, no installation.

## How it dims

1. **Graphics card** (gamma table): happens right before the picture goes to the monitor, so no window can flash in front of it. Windows allows roughly 50 % this way, the rest is added by 3.
2. **Windows effect** (Magnification API), if 1 is not possible, for example with HDR.
3. **Overlay**: a black window above everything that Windows leaves out of captures. Needs Windows 10 version 2004 or newer.

Optional: **the light in the monitor itself** ("Monitorlicht mitregeln"). Monitors that support DDC/CI are turned down first, so black gets really darker. Some monitors need DDC/CI switched on in their own menu. The original brightness is restored when D1MM3R is switched off or closed.

The **Warm** slider takes blue out of the picture through the graphics card, so it stays out of captures as well.

The method in use is shown at the bottom of the options tab.

## Mouse between two screens

Windows treats two 4K screens as equally wide even if one is much smaller, so the mouse jumps sideways when it changes screens. Tick "Maus an derselben Stelle" and click where the two lines meet: from then on it comes out exactly where it left. Pauses by itself while a game holds the mouse.

## Build

On Linux with MinGW-w64: `bash build.sh`
