# InputHop

**One mouse and keyboard. Two Windows PCs.**
Push the cursor past the screen edge. Now you control the other PC.

## Start in 3 steps

1. Run `InputHop.exe` on both PCs. If the firewall asks, allow private networks.
2. On the PC with the mouse, choose where the second PC stands and press **Start**.
3. On the second PC, choose **This is the second computer**, type the 8-character code and the address, then press **Start**.

Done. Move the cursor past the edge.

**Cursor on the wrong PC?** Press `Ctrl+Alt+Home` on the keyboard of the PC with the mouse.

## What you get

- **One small exe.** No installer, no account.
- **Encrypted.** AES-256-GCM, paired with your code.
- **Live ping** in the window.
- **No router?** The PC with the mouse can create its own Wi-Fi network. *Needs a Wi-Fi adapter.*
- **Shared internet** for the second PC on that network, through a proxy.

## What you need

- Two PCs with Windows 10 or 11.
- Both on the same router, by cable or Wi-Fi.
- **Or** a Wi-Fi adapter in both PCs, built-in or USB. Then no router is needed.

## Connect without a router

1. On the PC with the mouse, tick **Create a Wi-Fi network for the second computer** and press **Start**.
2. Connect the second PC to the `InputHop` network. The password is in the window.
3. On the second PC, enter the address shown under the password.

The PC with the mouse keeps its own internet connection. The second PC gets internet through a proxy that turns on and off by itself. Browsers and most apps work.

**Internet gone on the second PC after a crash?** Start InputHop there again. It restores the old proxy setting.

## Not supported

- Clipboard and sound sharing.
- Games, voice calls and VPNs over the shared internet: they need UDP.
- `Ctrl+Alt+Del` and `Win+L` on the second PC.
- The UAC prompt and the lock screen.

## Good to know

- Keyboard layout, Caps Lock and Num Lock follow the second PC.
- The cursor does not cross while a button is held, within 40 pixels of a screen corner, or while a game holds it.
- To control windows that run as administrator, run InputHop as administrator on both PCs.
- The exe is not signed, so SmartScreen or an antivirus may warn about it.
- Settings and the code are stored as plain text in `%LOCALAPPDATA%\InputHop\settings.ini`.

## It does not connect

**"The codes on the two computers do not match"**
Type the code from the first PC again. Use the same InputHop version on both.

**"No connection"**
1. Check the address.
2. Turn off the VPN and leave the guest Wi-Fi.
3. Set the network to **Private** on the PC with the mouse.
4. Still nothing? Open the port there, in PowerShell as administrator:

```powershell
New-NetFirewallRule -DisplayName InputHop -Direction Inbound -Protocol TCP -LocalPort 45871 -Profile Private -Action Allow
```

## Build

You need Visual Studio 2022 or newer with C++ and the Windows SDK, and CMake 3.20 or newer. For Visual Studio 2026, use the CMake that comes with it.

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

C++20, plain Win32, no third-party libraries.

## Where things are

- `HostInput`: catches the mouse and keyboard on the first PC.
- `GuestInput`: replays them on the second PC.
- `Link`: encrypted connection over TCP 45871.
- `Hotspot`, `Proxy`, `SystemProxy`: own Wi-Fi network and shared internet.
- `Bridge`: connects and reconnects. `main.cpp`: window and tray.
