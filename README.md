# Klappt

**A fast offline dictionary and vocabulary trainer for German.**

klappt combines two systems in one app:

1. **Smart vocabulary trainer** with spaced repetition. Learning rounds progress
   from recognizing the whole answer to filling gaps, rebuilding words from
   meaningful chunks, and composing the answer from scratch. It focuses on what
   is actually hard about German:
   - nouns: correct article (der/die/das), plural endings, word assembly;
   - verbs: infinitives and irregular forms (Präteritum, Partizip II),
     separable prefixes, auxiliary verb (sein/haben), prepositions and cases;
   - phrases and expressions: step-by-step assembly of contextual chunks.

   The "island keyboard" offers up to 5 choices at a time — as many as fit
   comfortably in your attention without overload.

2. **A powerful offline dictionary** based on [Wiktionary](https://en.wiktionary.org/)
   (~100,000 Russian–German entries, ~45 MB compressed). Downloaded once, then
   works fully without internet. Instant previews show gender, plural forms,
   prefixes, auxiliary verb, and translation right in search results; full
   entries include transcription, context examples, synonyms, antonyms, and
   verb government. Any word or phrase can be sent to the trainer in one tap.

Suitable for every level (A1–C1), including exam preparation
(Goethe-Zertifikat, TestDaF, telc, DSH).

Built natively in C++23 with [SDL3](https://github.com/libsdl-org/SDL),
[Clay UI](https://github.com/nicbarker/clay),
[Xapian](https://xapian.org/) (search), and [LMDB](http://www.lmdb.tech/)
(storage). No WebView, no accounts, no tracking — your progress stays on your
device. Free and open source under the GPL-3.0 license.

## Try it

- **Android (testing track):** <https://play.google.com/store/apps/details?id=org.viktorfilinkov.klappt>

## Requirements

- Git submodules initialized:
  ```sh
  git submodule update --init --recursive
  ```
- CMake 3.22+ and a C++23 compiler for Linux development.
- Android Studio, Android SDK, and NDK for Android.
- Xcode and CMake for iOS.
- Emscripten SDK for Web.

## Build

Base platforms are Android, iOS, and Web; Linux is used for development.
Platform-specific configuration scripts live in [`config/`](config/README.md)
(they also cover macOS, tvOS, visionOS, and Windows).

## Android

The Android Gradle project lives in [`android/`](android/) and builds the root
CMake project directly — nothing needs to be copied.

```sh
cp build.gradle SDL/android-project/app/build.gradle
cd SDL/android-project
```

Create `android/local.properties` so Gradle can find your SDK and NDK:

```properties
sdk.dir=/path/to/Android/Sdk
ndk.dir=/path/to/Android/Sdk/ndk/<version>
```

Build and install on a connected device or emulator:

```sh
cd android
./gradlew assembleDebug installDebug
```

The debug APK is produced under `android/app/build/outputs/apk/`.

To build, sign, and install the `arm64-v8a` release APK from the repository
root:

```sh
./config/android-build-sign-install-arm64.sh
```

For Android Debug hot reload, keep the app running and run from the repository
root:

```sh
./config/android-push-hotreload.sh --abi arm64-v8a
```

## iOS

Generate the Xcode project from the repository root:

```sh
./config/config-ios-xcode.sh
```

Then open `build/ios/klappt.xcodeproj` in Xcode, select the `klappt` scheme,
choose an iOS device or simulator, and build/run.

You can also build from the command line:

```sh
cmake --build build/ios --config Debug
```

## Web

```sh
source /path/to/emsdk/emsdk_env.sh
./config/config-web-unix.sh
cmake --build build/web
cd build/web
python3 -m http.server
```

Open `http://localhost:8000/klappt.html` in a browser.

## Linux Development

```sh
cmake -S . -B build \
  -DTRACY_ENABLED=OFF \
  -DENABLE_HOTRELOAD=ON \
  -DCMAKE_BUILD_TYPE=Debug \
  -DSDL_X11_XCURSOR=OFF \
  -DSDL_X11_XINPUT=OFF \
  -DSDL_X11_XFIXES=OFF \
  -DSDL_X11_XRANDR=OFF \
  -DSDL_X11_XTEST=OFF \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build
./build/Debug/klappt
```

Debug builds support hot reload. To rebuild only the reloadable module:

```sh
cmake --build build --target app_hotreload
```

To enable Tracy profiling on native builds, configure with `TRACY_ENABLED`:

```sh
cmake -S . -B build-prof \
  -DTRACY_ENABLED=ON \
  -DENABLE_HOTRELOAD=OFF \
  -DCMAKE_BUILD_TYPE=Debug \
  -DSDL_X11_XCURSOR=OFF \
  -DSDL_X11_XINPUT=OFF \
  -DSDL_X11_XFIXES=OFF \
  -DSDL_X11_XRANDR=OFF \
  -DSDL_X11_XTEST=OFF
cmake --build build-prof -j4 --target klappt
./build-prof/Debug/klappt
```

Then open the Tracy UI (`tracy-profiler`) and connect to the running app.
`TRACY_ENABLED` is not supported for Web/Emscripten builds.

## Data

Dictionary data is built into Xapian databases with the tools in
[xdbuilder/](xdbuilder/). The app stores the search index and your learning
progress locally (LMDB).

## License

GPL-3.0 — see [LICENSE](LICENSE).
