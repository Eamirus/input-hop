# InputHop

**Push your cursor past the screen edge. Now you control your other PC.**

One mouse. One keyboard. Two Windows PCs.

![Animation: the cursor crosses from the first PC to the second, and the keyboard types there](docs/demo.gif)

## Start (3 minutes)

1. [Download `InputHop.exe`](https://github.com/Eamirus/input-hop/releases/latest/download/InputHop.exe) and run it on both PCs.
2. PC with the mouse: press **Start**.
3. Second PC: choose **This is the second computer**, type the code and address from the first PC, press **Start**.

Now move the cursor past the edge.

![InputHop windows: first PC on the left, second PC on the right](docs/window.png)

**Cursor stuck on the other PC?** Press `Ctrl+Alt+Home`.

## You need

- Windows 10 or 11 on both PCs.
- The same router. **No router?** A Wi-Fi adapter in both PCs.

## You get

- One small exe. No installer, no account.
- An encrypted connection.
- Live ping in the window.
- Its own Wi-Fi network, with internet for the second PC.

## More

<details>
<summary><b>It does not connect</b></summary>

**"The codes on the two computers do not match"**: type the code again. Use the same InputHop version on both PCs.

**"No connection"**:

1. Check the address.
2. Turn off the VPN and leave the guest Wi-Fi.
3. Set the network to **Private** on the PC with the mouse.
4. Still nothing? Run this there, in PowerShell as administrator:

```powershell
New-NetFirewallRule -DisplayName InputHop -Direction Inbound -Protocol TCP -LocalPort 45871 -Profile Private -Action Allow
```

</details>

<details>
<summary><b>Connect without a router</b></summary>

1. PC with the mouse: tick **Create a Wi-Fi network for the second computer**, press **Start**.
2. Second PC: join the `InputHop` network. The password is in the window.
3. Second PC: enter the address shown under the password.

The second PC gets internet through a proxy that turns on and off by itself. Browsers and most apps work. Games, voice calls and VPNs do not: they need UDP.

**Internet gone after a crash?** Start InputHop on the second PC again. It restores the old proxy setting.

</details>

<details>
<summary><b>MacBook as the second computer</b></summary>

The mouse and keyboard stay on the Windows PC. You need macOS 13 or newer and the Xcode Command Line Tools (`xcode-select --install`).

1. On the Mac, run `mac/build.sh` and move `mac/build/InputHop.app` to Applications.
2. Open it, type the code and address from the Windows PC, press **Start**.
3. Allow InputHop in **System Settings > Privacy & Security > Accessibility**, and allow access to the local network if macOS asks.

| Windows keyboard | Mac |
|---|---|
| Win | Command |
| Alt | Option |
| Ctrl | Control |

Tick **Use Ctrl as Command** to copy with `Ctrl+C`. Win then becomes Control.

- `Win+L` locks the Windows PC. For `Cmd+L`, use `Ctrl+L` with the option above.
- The keyboard layout is the Mac's own. The Mac's keypad has no Num Lock: it always types digits.
- Without a router, the mouse and keyboard work, but the Mac does not get internet from the Windows PC.
- After a rebuild, macOS may ignore the old permission. Remove InputHop from the Accessibility list and allow it again.

Checks: `cd mac && swift build && .build/debug/InputHopChecks && node test/fake-host.mjs`.

</details>

<details>
<summary><b>Limits</b></summary>

- No clipboard or sound sharing.
- `Ctrl+Alt+Del`, `Win+L`, the UAC prompt and the lock screen do not work on the second PC.
- The cursor does not cross while a button is held, near a screen corner, or while a game holds it.
- Windows that run as administrator need InputHop as administrator on both PCs.
- The exe is not signed, so SmartScreen or an antivirus may warn about it.

Keyboard layout, Caps Lock and Num Lock follow the second PC. Settings and the code are stored as plain text in `%LOCALAPPDATA%\InputHop\settings.ini`.

</details>

<details>
<summary><b>How the code is organized</b></summary>

C++20, plain Win32, no third-party libraries.

- `HostInput`: catches the mouse and keyboard on the first PC.
- `GuestInput`: replays them on the second PC.
- `Link`: connection over TCP 45871, AES-256-GCM.
- `Hotspot`, `Proxy`, `SystemProxy`: own Wi-Fi network and shared internet.
- `Bridge`: connects and reconnects. `main.cpp`: window and tray.
- `mac/`: the second computer for macOS, in Swift. It speaks the same protocol, so change `Link` and `Crypto` in both places.

</details>

## Build

Install Visual Studio 2022 or newer with C++ and the Windows SDK. Then run:

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

The exe is in `build\Release`. For Visual Studio 2026, use the CMake that comes with it.

## License

[MIT](LICENSE)
