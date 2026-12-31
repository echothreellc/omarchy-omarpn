# Try the Apple Watch calculator

The watchOS prototype uses a SwiftUI keypad and the same calculator engine
as OmaRPN's other frontends. Its stack lives on the Watch.

Use a Mac with Xcode, a watchOS Simulator runtime, CMake 3.25 or later,
Ninja, `rsvg-convert` from librsvg, and the [Qt 6.12.1 macOS kit](https://doc.qt.io/qt-6/macos.html)
for the host build tools. From the repository root, build the app with the
Qt kit path.

```sh
bin/watch-simulator "$HOME/Qt/6.12.1/macos"
```

For a local archive that targets 64-bit Apple Watches running watchOS 27 or
later, supply your Apple development team ID.

```sh
bin/watch-build archive "$HOME/Qt/6.12.1/macos" TEAMID1234
```

The Watch-only archive is `build/watch-device/OmaRPNWatch.xcarchive` and uses
`com.echothree.omarpn.watch`. For an internal TestFlight trial, use a separate
watch-only record in App Store Connect and choose **TestFlight Internal Only**
in Xcode Organizer. Creating the archive does not upload it.
Set `OMARPN_WATCH_BUILD_NUMBER` to a higher integer for each subsequent upload.
The Watch app and its distribution container use the same number.

The first build downloads checksum-pinned Qt Base, GMP, MPFR, and GNU MPC
sources into `build/`. It builds Qt Core as a static library using the
watchOS Simulator SDK. The pinned Qt patch omits IOKit on watchOS and
reports that moving files to the Trash is unavailable there. The app
bundle is `build/watch-simulator/Release-watchsimulator/OmaRPNWatch.app`.

Choose a Watch simulator from `xcrun simctl list devices available`, boot
it, and pass its UDID as the second argument to install and launch the app.
Open Device Hub from Xcode to interact with the simulator.

- Tap **48 ENTER 1.2 × 3 ÷** to calculate a share of **19.2**.
- Turn the Digital Crown to browse the stack. Tap the displayed value to
  copy it to level 1. Use the curved arrow to undo a change.
- The lavender and cyan arrows reveal the left- and right-shift key
  legends. Tap the same arrow again to return to the number keys.

The prototype holds its stack in memory for the running session. Evaluate
touch accuracy and Crown haptics on a physical Watch before expanding the
port.

On watchOS 27.3, the 42 mm simulator passed the example calculation, Crown
browsing, copying an older level, Undo, and both shift layers. The keypad
and display also fit the 40 mm simulator.
