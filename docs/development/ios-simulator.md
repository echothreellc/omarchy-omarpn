# Build OmaRPN for iPhone and iPad Simulator

Use a Mac with Xcode, an installed iOS Simulator runtime, CMake, `rsvg-convert`
from librsvg, and [Qt for iOS](https://doc.qt.io/qt-6/ios.html). Install Qt
6.9 or later for macOS and the iOS Simulator from the same release. Choose the simulator
kit that matches the Mac's architecture and includes Qt Quick and Qt Quick
Controls. The build targets iOS 18 or later.

From the repository root, set the two Qt paths to match your installation
and build the app.

```sh
qt_sim="$HOME/Qt/6.12.1/ios_simulator_arm64"
qt_host="$HOME/Qt/6.12.1/macos"
bin/ios-simulator "$qt_sim" "$qt_host"
```

The first build downloads checksum-pinned GMP, MPFR and GNU MPC sources
and compiles static libraries for the simulator SDK. Subsequent builds reuse
the libraries in `build/ios-math/`. The app bundle is
`build/ios-simulator/Release/OmaRPN.app`. The generated
`build/ios-simulator/omarpn.xcodeproj` can also be opened in Xcode.

List available simulators and boot an iPhone or iPad using its UDID.

```sh
xcrun simctl list devices available
udid='paste the simulator UDID here'
xcrun simctl boot "$udid"
xcrun simctl bootstatus "$udid" -b
bin/ios-simulator "$qt_sim" "$qt_host" "$udid"
```

In Xcode, choose **Xcode → Open Developer Tool → Device Hub** (Xcode 27)
or **Simulator** (earlier versions) to view the running simulator.
[Apple's Device Hub guide](https://developer.apple.com/documentation/xcode/device-hub/)

The same bundle runs on both simulator families. Tap **3 ENTER 4 +** to
verify that the keypad gives **7**. When you rotate an iPhone or iPad to landscape,
the stack and keypad share the available width equally.
Rotate back to check that the result follows the layout. Return to the Home
Screen, terminate OmaRPN and launch it again to check that the saved stack restores.

## Install on a physical iPhone or iPad

Install the Qt iOS device kit and matching macOS kit. Sign in to Xcode with
your development team, pair the device with the Mac, and enable Developer
Mode on the device. Use its UDID from Device Hub and your Apple development
team ID.

```sh
bin/ios-device /path/to/qt-ios-device /path/to/qt-macos TEAMID1234 DEVICE_UDID
```

The script builds the math libraries for the device SDK, uses Xcode automatic
signing for `com.echothree.omarpn`, and installs and launches the signed app.
If you already have a development provisioning profile, you can omit the
device UDID to build the signed app without installing it. The project and
bundle are under `build/ios-device/`.

To create a local Xcode archive for iPhone and iPad together, use the same kit
paths and team with `bin/ios-device --archive` and omit the device UDID. The
archive is `build/ios-device/OmaRPN.xcarchive`. For a private beta, open it in
Xcode Organizer and choose **TestFlight Internal Only** under **Distribute App**.
Select your own internal tester group in App Store Connect. The archive command
does not upload the build.

## iPhone Duo

Build with the iOS 27.1 SDK or later and boot an iPhone Duo simulator
running iOS 27.1 or later. In Device Hub, use the pose controls below the
display to open, partially open, or close the device. The outer display
shows the compact calculator. On the inner display, the stack sits to the
left of the keypad in the wide pose and above it in the tall pose. The
keypad fills its half up to the hinge and safe-area margins. Use
**Rotate** while a calculation is in progress to verify that the same
stack and unfinished entry follow the layout. In the wide pose, larger
stack rows show fewer levels at once. Swipe vertically to see older levels.

## Verified on iOS and iPadOS 27.3

With Xcode 27.3 and Qt 6.12.1, the iPhone 18 Pro and 11-inch iPad Pro
simulators switched to dark mode while OmaRPN was open, accepted keypad
input after rotation, and restored the stack after relaunch.

On the iPhone Duo simulator, the open inner display picked up dark mode
at launch. During the same test, changing the system appearance with
OmaRPN already open on the inner display took effect after relaunch.
