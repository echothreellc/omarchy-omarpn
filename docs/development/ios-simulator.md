# Build OmaRPN for iPhone and iPad Simulator

Use a Mac with Xcode, an installed iOS Simulator runtime, CMake, and
[Qt for iOS](https://doc.qt.io/qt-6/ios.html). Install Qt 6.9 or later for
macOS and the iOS Simulator from the same Qt release. Choose the simulator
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
verify that the keypad gives **7**. Check portrait on iPhone and portrait
and landscape on iPad. Return to the Home Screen, terminate OmaRPN and
launch it again to check that the saved stack restores.
