# 90. Qt for Android & iOS

- **`androiddeployqt`** — pipeline diagram, deployment-settings JSON, multi-ABI CMake config, and CLI invocation
- **`AndroidManifest.xml`** — fully annotated manifest, runtime permission handling via `QPermission`
- **JNI Bridge / `QJniObject`** — three examples: static Java method call, instance method (AudioManager), and JNI upcall (native callback from Java into C++)
- **Obj-C/Swift via `QCocoaWindow`** — `.mm` integration, `winId()` → `UIView*` extraction, share sheet, Swift bridging header chain
- **App Store submission** — both Google Play (keystore signing, AAB, checklist) and Apple App Store (xcodebuild archive, ExportOptions.plist, Info.plist privacy keys, checklist)

The document closes with a complete `PlatformBridge` wrapper that unifies both platforms behind a single C++ interface.


> **Topics covered:** `androiddeployqt`, `AndroidManifest.xml` customisation,
> JNI bridge (`QAndroidJniObject`), Obj-C/Swift integration via `QCocoaWindow`,
> and App Store submission.

---

## Table of Contents

1. [Overview](#overview)
2. [Project Structure](#project-structure)
3. [androiddeployqt](#androiddeployqt)
4. [AndroidManifest.xml Customisation](#androidmanifestxml-customisation)
5. [JNI Bridge – QAndroidJniObject](#jni-bridge--qandroidjniobject)
6. [Obj-C / Swift Integration via QCocoaWindow](#obj-c--swift-integration-via-qcocoawindow)
7. [App Store Submission](#app-store-submission)
8. [Summary](#summary)

---

## Overview

Qt's cross-platform model lets a single C++ / QML codebase target Android and iOS
simultaneously. Under the hood Qt maps its abstractions onto the native platform
APIs: on Android it targets the NDK/JVM stack, while on iOS it targets
UIKit/Cocoa Touch. Understanding the glue layer on each side – the JNI bridge on
Android and the Obj-C/Swift bridge on iOS – is essential for any production app
that needs access to platform-specific APIs (push notifications, camera, health
sensors, in-app billing, etc.).

```
  ┌─────────────────────────────────────────────────────────────┐
  │                    Qt Application (C++ / QML)               │
  ├───────────────────────────┬─────────────────────────────────┤
  │   Android Bridge          │          iOS Bridge             │
  │  QAndroidJniObject        │   QCocoaWindow / Obj-C++        │
  │  JNI ↔ Java/Kotlin        │   Obj-C / Swift ↔ UIKit         │
  ├───────────────────────────┼─────────────────────────────────┤
  │   Android NDK / ART VM    │    Cocoa Touch / UIKit          │
  └───────────────────────────┴─────────────────────────────────┘
```

---

## Project Structure

A typical Qt project targeting both platforms organises platform-specific files
with scope guards and `.pro` / `CMakeLists.txt` conditions.

```
myapp/
├── CMakeLists.txt
├── main.cpp
├── qml/
│   └── Main.qml
├── android/
│   ├── AndroidManifest.xml
│   ├── build.gradle
│   └── src/
│       └── org/myapp/
│           └── MyHelper.java
└── ios/
    ├── Info.plist
    └── MyIOSBridge.mm          ← Obj-C++ mixed file
```

**CMakeLists.txt (excerpt)**

```cmake
cmake_minimum_required(VERSION 3.21)
project(MyApp VERSION 1.0 LANGUAGES CXX OBJCXX)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Quick)

qt_add_executable(MyApp main.cpp)

# Android-only sources
if(ANDROID)
    target_sources(MyApp PRIVATE android/src/AndroidBridge.cpp)
    set_property(TARGET MyApp APPEND PROPERTY
        QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/android)
endif()

# iOS-only sources
if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    target_sources(MyApp PRIVATE ios/MyIOSBridge.mm)
    set_target_properties(MyApp PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist)
endif()

qt_add_qml_module(MyApp URI MyApp VERSION 1.0
    QML_FILES qml/Main.qml)

target_link_libraries(MyApp PRIVATE Qt6::Core Qt6::Gui Qt6::Quick)
```

---

## androiddeployqt

`androiddeployqt` is the Qt tool that assembles a deployable Android APK or AAB
(Android App Bundle). It collects Qt shared libraries, the application `.so`,
assets, and Java bootstrap code into a Gradle project that can then be signed and
published.

### What androiddeployqt does

```
  Build system
       │
       ▼
  ┌──────────────────────────────────────────────────────┐
  │              androiddeployqt                         │
  │                                                      │
  │  1. Reads deployment-settings.json                   │
  │  2. Copies Qt .so libs & plugins into jniLibs/       │
  │  3. Copies QML imports                               │
  │  4. Merges AndroidManifest.xml                       │
  │  5. Generates / patches build.gradle                 │
  │  6. Invokes Gradle → APK / AAB                       │
  └──────────────────────────────────────────────────────┘
       │
       ▼
  myapp-release.aab  (upload to Play Store)
  myapp-debug.apk    (sideload for testing)
```

### Typical CMake invocation

Qt 6 integrates `androiddeployqt` transparently via the `qt_android_deploy` target
that CMake generates. For manual control:

```bash
# Build the .so first
cmake --build build/ --target MyApp

# Then deploy
androiddeployqt \
  --input build/android-MyApp-deployment-settings.json \
  --output build/android-build \
  --android-platform android-34 \
  --gradle \
  --release
```

### deployment-settings.json (auto-generated)

```json
{
  "description"  : "This file is generated by qmake/cmake.",
  "qt"           : "/opt/Qt/6.7.0/android_arm64_v8a",
  "sdk"          : "/home/user/Android/Sdk",
  "ndk"          : "/home/user/Android/Sdk/ndk/26.1.10909125",
  "toolchain-prefix" : "llvm",
  "tool-prefix"  : "llvm",
  "useLLVM"      : true,
  "target-architecture" : "arm64-v8a",
  "application-binary"  : "libMyApp_arm64-v8a.so",
  "android-package-source-directory" : "/path/to/android/",
  "qml-root-path"  : "/path/to/qml"
}
```

### Multi-ABI builds (arm64-v8a + x86_64)

```cmake
# In CMakeLists.txt
set_property(TARGET MyApp PROPERTY
    QT_ANDROID_ABIS "arm64-v8a;x86_64")
```

This produces a fat AAB covering real devices and the x86_64 emulator.

---

## AndroidManifest.xml Customisation

Qt provides a template `AndroidManifest.xml`; placing your own version inside the
`android/` source directory causes it to be merged/replaced at deploy time.

### Minimal annotated manifest

```xml
<?xml version="1.0" encoding="utf-8"?>
<manifest xmlns:android="http://schemas.android.com/apk/res/android"
    package="org.mycompany.myapp"
    android:versionCode="10"
    android:versionName="1.0.0"
    android:installLocation="auto">

    <!-- ── Permissions ──────────────────────────────────────── -->
    <uses-permission android:name="android.permission.INTERNET"/>
    <uses-permission android:name="android.permission.CAMERA"/>
    <uses-permission android:name="android.permission.ACCESS_FINE_LOCATION"/>

    <!-- ── Hardware features ────────────────────────────────── -->
    <uses-feature android:name="android.hardware.camera"
                  android:required="false"/>

    <application
        android:label="@string/app_name"
        android:icon="@drawable/icon"
        android:theme="@style/AppTheme"
        android:hardwareAccelerated="true"
        android:requestLegacyExternalStorage="false">

        <!-- Qt Activity (required, do not rename) -->
        <activity
            android:name="org.qtproject.qt.android.bindings.QtActivity"
            android:configChanges="orientation|uiMode|screenLayout|
                                   screenSize|smallestScreenSize|
                                   layoutDirection|locale|fontScale|
                                   keyboard|keyboardHidden|navigation"
            android:screenOrientation="unspecified"
            android:launchMode="singleTop"
            android:exported="true">

            <intent-filter>
                <action android:name="android.intent.action.MAIN"/>
                <category android:name="android.intent.category.LAUNCHER"/>
            </intent-filter>

            <!-- Qt meta-data: library to load -->
            <meta-data android:name="android.app.lib_name"
                       android:value="MyApp"/>
            <!-- Extract native libs (required on some Android versions) -->
            <meta-data android:name="android.app.extract_android_style"
                       android:value="minimal"/>
        </activity>

        <!-- Custom Java service example -->
        <service android:name=".MyBackgroundService"
                 android:enabled="true"
                 android:exported="false"/>

    </application>
</manifest>
```

### Requesting runtime permissions from C++

Android 6+ (API 23) requires runtime permission requests for dangerous permissions.
Qt 6.5+ provides `QPermission` for this:

```cpp
#include <QCoreApplication>
#include <QPermission>

void requestCameraPermission()
{
    QCameraPermission cameraPermission;

    switch (qApp->checkPermission(cameraPermission)) {
    case Qt::PermissionStatus::Undetermined:
        qApp->requestPermission(cameraPermission, [](const QPermission &p) {
            if (p.status() == Qt::PermissionStatus::Granted) {
                qDebug() << "Camera permission granted";
                // proceed to open camera
            } else {
                qDebug() << "Camera permission denied";
            }
        });
        break;
    case Qt::PermissionStatus::Granted:
        qDebug() << "Camera already granted";
        break;
    case Qt::PermissionStatus::Denied:
        qDebug() << "Camera denied – show rationale UI";
        break;
    }
}
```

---

## JNI Bridge – QAndroidJniObject

The **Java Native Interface (JNI)** bridges C++ code to Java/Kotlin classes
running in the Android Runtime (ART). `QAndroidJniObject` is Qt's RAII wrapper
around JNI global references that hides most of the raw JNI boilerplate.

### JNI type signature quick reference

```
  Java type        JNI signature
  ─────────────────────────────
  boolean          Z
  byte             B
  char             C
  short            S
  int              I
  long             J
  float            F
  double           D
  void             V
  String           Ljava/lang/String;
  int[]            [I
  Object[]         [Ljava/lang/Object;
  (int, String)V   ← method: takes int + String, returns void
```

### Example 1 – calling a static Java method

**Java side** (`android/src/org/myapp/MyHelper.java`):

```java
package org.myapp;

import android.content.Context;
import android.widget.Toast;

public class MyHelper {
    /** Show a native Android Toast from C++. */
    public static void showToast(Context context, String message) {
        Toast.makeText(context, message, Toast.LENGTH_SHORT).show();
    }

    /** Return the device model string. */
    public static String deviceModel() {
        return android.os.Build.MODEL;
    }
}
```

**C++ side:**

```cpp
#include <QJniObject>           // Qt 6 (replaces QAndroidJniObject)
#include <QCoreApplication>

// ── Show Android Toast ──────────────────────────────────────────
void showAndroidToast(const QString &message)
{
    // Get application Context
    QJniObject activity = QNativeInterface::QAndroidApplication::context();

    QJniObject jMessage = QJniObject::fromString(message);

    // Call static method: void showToast(Context, String)
    QJniObject::callStaticMethod<void>(
        "org/myapp/MyHelper",          // fully-qualified class name
        "showToast",                   // method name
        "(Landroid/content/Context;Ljava/lang/String;)V", // JNI signature
        activity.object(),
        jMessage.object()
    );
}

// ── Read Java static field / method returning String ────────────
QString getDeviceModel()
{
    QJniObject result = QJniObject::callStaticObjectMethod(
        "org/myapp/MyHelper",
        "deviceModel",
        "()Ljava/lang/String;"   // no args, returns String
    );
    return result.toString();
}
```

### Example 2 – constructing a Java object and calling instance methods

```cpp
#include <QJniObject>

// Wrap android.media.AudioManager
void adjustVolume()
{
    // Get system service via Context
    QJniObject activity  = QNativeInterface::QAndroidApplication::context();
    QJniObject audioStr  = QJniObject::fromString("audio");

    QJniObject audioManager = activity.callObjectMethod(
        "getSystemService",
        "(Ljava/lang/String;)Ljava/lang/Object;",
        audioStr.object()
    );

    if (!audioManager.isValid()) {
        qWarning() << "Could not obtain AudioManager";
        return;
    }

    // int adjustStreamVolume(int, int, int)
    // stream=STREAM_MUSIC(3), dir=RAISE(1), flags=SHOW_UI(1)
    audioManager.callMethod<void>(
        "adjustStreamVolume",
        "(III)V",
        3, 1, 1
    );
}
```

### Example 3 – receiving a Java callback (JNI upcall)

Java calls a static C++ function registered via `RegisterNatives`.

**C++ native function (registered with JNI):**

```cpp
#include <QJniEnvironment>
#include <QDebug>

// This function will be called from Java
static void onBatteryLevelChanged(JNIEnv *env, jobject /*thiz*/, jint level)
{
    Q_UNUSED(env)
    qDebug() << "Battery level:" << level;
    // Emit Qt signal, update model, etc.
}

// Register native methods at app start
bool registerNativeMethods()
{
    QJniEnvironment env;

    JNINativeMethod methods[] = {
        {
            "onBatteryLevelChanged",   // Java method name
            "(I)V",                    // JNI signature: takes int, void return
            reinterpret_cast<void *>(onBatteryLevelChanged)
        }
    };

    // Register into our helper class
    const bool ok = env.registerNativeMethods(
        "org/myapp/BatteryReceiver",
        methods,
        sizeof(methods) / sizeof(methods[0])
    );
    return ok;
}
```

**Java side** (`BatteryReceiver.java`):

```java
package org.myapp;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.os.BatteryManager;

public class BatteryReceiver extends BroadcastReceiver {
    // Declared as native → implemented in C++ via RegisterNatives
    private static native void onBatteryLevelChanged(int level);

    @Override
    public void onReceive(Context context, Intent intent) {
        int level = intent.getIntExtra(BatteryManager.EXTRA_LEVEL, -1);
        onBatteryLevelChanged(level);   // upcall into C++
    }
}
```

### JNI call flow diagram

```
  C++ (Qt thread)                     ART (Java heap)
  ─────────────────                   ──────────────────────────
  QJniObject::callStaticMethod()
       │
       │  JNI env transition
       ▼
  JNI GetStaticMethodID()  ──────►  MyHelper.class
  JNI CallStaticVoidMethod() ─────►  showToast(Context, String)
                                          │
                                          ▼
                                     Toast.makeText().show()
  ◄── returns ────────────────────────────
```

---

## Obj-C / Swift Integration via QCocoaWindow

On iOS, Qt renders via an `UIView` managed internally. The integration point is the
`QCocoaWindow` / `QIOSWindow` class and the `winId()` handle which returns a
`UIView *` cast to `WId`.

### Architecture

```
  ┌─────────────────────────────────────────────────────────┐
  │  QWindow  (Qt)                                          │
  │    └── QIOSWindow (Qt Platform Plugin)                  │
  │           └── UIView  (UIKit, holds the Metal layer)    │
  │                  └── UIViewController                   │
  │                         └── UINavigationController      │
  └─────────────────────────────────────────────────────────┘
```

### Mixing C++ and Obj-C in a .mm file

Files with the `.mm` extension are compiled as Obj-C++ – a superset of both C++
and Objective-C. This is the standard way to call UIKit / CoreLocation / AVFoundation
APIs from a Qt application.

**`ios/MyIOSBridge.mm`**

```objc
// ios/MyIOSBridge.mm  –  compiled as Obj-C++ (.mm)
#import <UIKit/UIKit.h>
#import <AVFoundation/AVFoundation.h>
#include <QWindow>
#include <QDebug>

// ── Get UIViewController from a QWindow ────────────────────────
UIViewController* qtWindowToViewController(QWindow *window)
{
    if (!window) return nil;

    // winId() returns the underlying UIView*
    UIView *view = reinterpret_cast<UIView *>(
        reinterpret_cast<void *>(window->winId())
    );
    return view.window.rootViewController;
}

// ── Request microphone permission (AVFoundation) ────────────────
void requestMicrophonePermission(std::function<void(bool)> callback)
{
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio
                             completionHandler:^(BOOL granted) {
        dispatch_async(dispatch_get_main_queue(), ^{
            callback(static_cast<bool>(granted));
        });
    }];
}

// ── Open iOS share sheet from a QWindow ────────────────────────
void shareText(QWindow *parentWindow, const QString &text)
{
    NSString *nsText = text.toNSString();  // Qt helper: QString → NSString
    UIActivityViewController *activityVC =
        [[UIActivityViewController alloc]
            initWithActivityItems:@[nsText]
            applicationActivities:nil];

    UIViewController *rootVC = qtWindowToViewController(parentWindow);
    if (!rootVC) return;

    // On iPad a popover is required
    activityVC.popoverPresentationController.sourceView = rootVC.view;

    [rootVC presentViewController:activityVC animated:YES completion:nil];
}
```

**Calling from C++:**

```cpp
// myfeature.h
#pragma once
#include <functional>
class QWindow;
class QString;

void requestMicrophonePermission(std::function<void(bool)> callback);
void shareText(QWindow *parentWindow, const QString &text);
```

```cpp
// main.cpp  (plain .cpp – no Obj-C here)
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "myfeature.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

#ifdef Q_OS_IOS
    requestMicrophonePermission([](bool granted) {
        qDebug() << "Mic permission:" << granted;
    });
#endif

    engine.loadFromModule("MyApp", "Main");
    return app.exec();
}
```

### Swift integration

Swift cannot be called directly from C++. The recommended path is:

```
  C++ (.mm)  ──Obj-C++──►  Obj-C wrapper  ──bridging header──►  Swift
```

**Bridging header** (`ios/MyApp-Bridging-Header.h`):

```objc
// Exposes Obj-C symbols to Swift
#import "MyObjCWrapper.h"
```

**Obj-C wrapper** (`ios/MyObjCWrapper.h/.mm`):

```objc
// MyObjCWrapper.h
@interface MyObjCWrapper : NSObject
+ (void)showNativeAlert:(NSString *)title message:(NSString *)message;
@end
```

```objc
// MyObjCWrapper.mm
#import "MyObjCWrapper.h"
#import "MySwiftHelper-Swift.h"   // auto-generated by Xcode

@implementation MyObjCWrapper
+ (void)showNativeAlert:(NSString *)title message:(NSString *)message {
    [MySwiftHelper showAlertWithTitle:title message:message];
}
@end
```

**Swift helper** (`ios/MySwiftHelper.swift`):

```swift
import UIKit

@objc class MySwiftHelper: NSObject {
    @objc static func showAlert(title: String, message: String) {
        guard let rootVC = UIApplication.shared.windows.first?.rootViewController
        else { return }

        let alert = UIAlertController(title: title,
                                      message: message,
                                      preferredStyle: .alert)
        alert.addAction(UIAlertAction(title: "OK", style: .default))
        rootVC.present(alert, animated: true)
    }
}
```

**Bridge overview:**

```
  ┌──────────┐    .mm     ┌──────────────────┐  bridging  ┌─────────────┐
  │  C++/Qt  │──────────► │  Obj-C++ wrapper │──────────► │    Swift    │
  └──────────┘            └──────────────────┘   header   └─────────────┘
                                    ▲                           │
                                    └─── -Swift.h (auto) ───────┘
```

---

## App Store Submission

### Android – Google Play

```
  ┌───────────────────────────────────────────────────────────────┐
  │                   Android Release Pipeline                    │
  │                                                               │
  │  cmake --build  →  androiddeployqt --release                  │
  │       │                                                       │
  │       ▼                                                       │
  │  unsigned .aab                                                │
  │       │                                                       │
  │       ▼  (apksigner / zipalign)                               │
  │  signed .aab                                                  │
  │       │                                                       │
  │       ▼                                                       │
  │  Google Play Console → Internal → Alpha → Beta → Production   │
  └───────────────────────────────────────────────────────────────┘
```

**1. Generate a release keystore (one-time):**

```bash
keytool -genkey -v \
  -keystore release.keystore \
  -alias myapp \
  -keyalg RSA \
  -keysize 2048 \
  -validity 10000
```

**2. Sign the AAB:**

```bash
# Build release AAB via Qt Creator or cmake
androiddeployqt \
  --input android-MyApp-deployment-settings.json \
  --output android-build \
  --gradle \
  --release

# Sign with apksigner (bundled in Android build-tools)
apksigner sign \
  --ks release.keystore \
  --ks-key-alias myapp \
  --out MyApp-release-signed.aab \
  android-build/build/outputs/bundle/release/android-build-release.aab
```

**3. CMake keystore integration:**

```cmake
set_target_properties(MyApp PROPERTIES
    QT_ANDROID_SIGN_APK ON
    QT_ANDROID_KEYSTORE_PATH    "${CMAKE_SOURCE_DIR}/release.keystore"
    QT_ANDROID_KEYSTORE_ALIAS   "myapp"
    QT_ANDROID_KEYSTORE_STORE_PASS "$ENV{STORE_PASSWORD}"
    QT_ANDROID_KEYSTORE_KEY_PASS   "$ENV{KEY_PASSWORD}"
)
```

**4. Google Play requirements checklist:**

```
  [ ] Target API level >= 34  (2024 requirement)
  [ ] 64-bit ABI (arm64-v8a) included
  [ ] Privacy policy URL in store listing
  [ ] Data safety form completed
  [ ] App signed with upload key (Play App Signing enabled)
  [ ] AAB format (not APK) for new apps
```

---

### iOS – Apple App Store

```
  ┌───────────────────────────────────────────────────────────────┐
  │                    iOS Release Pipeline                       │
  │                                                               │
  │  cmake (Xcode generator) → xcodebuild archive                 │
  │       │                                                       │
  │       ▼                                                       │
  │  MyApp.xcarchive                                              │
  │       │                                                       │
  │       ▼  (xcodebuild -exportArchive)                          │
  │  MyApp.ipa                                                    │
  │       │                                                       │
  │       ▼  (altool / xcrun notarytool / Transporter)            │
  │  App Store Connect → TestFlight → App Review → Production     │
  └───────────────────────────────────────────────────────────────┘
```

**CMake for iOS:**

```cmake
cmake -S . -B build-ios \
  -GXcode \
  -DCMAKE_SYSTEM_NAME=iOS \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=16.0 \
  -DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM="ABCD1234EF" \
  -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE="Automatic"
```

**Archive and export:**

```bash
xcodebuild archive \
  -project build-ios/MyApp.xcodeproj \
  -scheme MyApp \
  -archivePath MyApp.xcarchive \
  -destination "generic/platform=iOS"

xcodebuild -exportArchive \
  -archivePath MyApp.xcarchive \
  -exportPath export/ \
  -exportOptionsPlist ExportOptions.plist
```

**ExportOptions.plist:**

```xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN"
  "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>method</key>
    <string>app-store</string>
    <key>teamID</key>
    <string>ABCD1234EF</string>
    <key>uploadBitcode</key>
    <false/>
    <key>uploadSymbols</key>
    <true/>
</dict>
</plist>
```

**Upload to App Store Connect:**

```bash
xcrun altool --upload-app \
  -f export/MyApp.ipa \
  -t ios \
  -u "dev@mycompany.com" \
  -p "@keychain:AC_PASSWORD"
```

**Info.plist privacy keys** (required or app will be rejected):

```xml
<key>NSCameraUsageDescription</key>
<string>Used to scan QR codes</string>

<key>NSMicrophoneUsageDescription</key>
<string>Used for voice input</string>

<key>NSLocationWhenInUseUsageDescription</key>
<string>Used to show nearby locations</string>
```

**App Store submission checklist:**

```
  [ ] Bundle identifier matches App Store Connect record
  [ ] Provisioning profile: Distribution (App Store)
  [ ] All privacy NSUsageDescription keys present in Info.plist
  [ ] App icons: 1024×1024 (no alpha channel)
  [ ] Launch screen storyboard present
  [ ] Minimum iOS version set (16.0 recommended for 2024+)
  [ ] Bitcode disabled (Xcode 14+ default)
  [ ] No private API usage (will fail binary review)
  [ ] TestFlight tested on real device before submission
```

---

## Complete Cross-Platform Wrapper Example

A real-world `PlatformBridge` pattern that wraps both Android (JNI) and iOS
(Obj-C++) behind a single C++ interface:

**`platformbridge.h`**

```cpp
#pragma once
#include <QString>
#include <functional>

class PlatformBridge
{
public:
    static PlatformBridge &instance();

    // Share sheet (both platforms)
    void shareText(const QString &text);

    // Haptic feedback
    void vibrate(int durationMs = 50);

    // Native alert
    void showAlert(const QString &title, const QString &message);

    // Permission
    void requestNotificationPermission(std::function<void(bool)> callback);

private:
    PlatformBridge() = default;
};
```

**`platformbridge_android.cpp`**

```cpp
#ifdef Q_OS_ANDROID
#include "platformbridge.h"
#include <QJniObject>
#include <QNativeInterface>

PlatformBridge &PlatformBridge::instance()
{
    static PlatformBridge inst;
    return inst;
}

void PlatformBridge::shareText(const QString &text)
{
    QJniObject jsText = QJniObject::fromString(text);
    QJniObject intent("android/content/Intent",
                      "(Ljava/lang/String;)V",
                      QJniObject::fromString("android.intent.action.SEND").object());

    intent.callObjectMethod("setType",
                            "(Ljava/lang/String;)Landroid/content/Intent;",
                            QJniObject::fromString("text/plain").object());
    intent.callObjectMethod("putExtra",
                            "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;",
                            QJniObject::fromString("android.intent.extra.TEXT").object(),
                            jsText.object());

    QJniObject chooser = QJniObject::callStaticObjectMethod(
        "android/content/Intent",
        "createChooser",
        "(Landroid/content/Intent;Ljava/lang/CharSequence;)Landroid/content/Intent;",
        intent.object(),
        QJniObject::fromString("Share via").object()
    );

    QJniObject activity = QNativeInterface::QAndroidApplication::context();
    activity.callMethod<void>("startActivity",
                              "(Landroid/content/Intent;)V",
                              chooser.object());
}

void PlatformBridge::vibrate(int durationMs)
{
    QJniObject activity  = QNativeInterface::QAndroidApplication::context();
    QJniObject vibrStr   = QJniObject::fromString("vibrator");
    QJniObject vibrator  = activity.callObjectMethod(
        "getSystemService",
        "(Ljava/lang/String;)Ljava/lang/Object;",
        vibrStr.object()
    );
    if (vibrator.isValid())
        vibrator.callMethod<void>("vibrate", "(J)V", static_cast<jlong>(durationMs));
}

void PlatformBridge::showAlert(const QString &title, const QString &message)
{
    Q_UNUSED(title); Q_UNUSED(message);
    // Implement via QAndroidJniObject on AlertDialog.Builder
}

void PlatformBridge::requestNotificationPermission(std::function<void(bool)> callback)
{
    // Android 13+ requires POST_NOTIFICATIONS runtime permission
    QNotificationPermission perm;
    qApp->requestPermission(perm, [callback](const QPermission &p) {
        callback(p.status() == Qt::PermissionStatus::Granted);
    });
}
#endif // Q_OS_ANDROID
```

**`platformbridge_ios.mm`**

```objc
#ifdef Q_OS_IOS
#include "platformbridge.h"
#import <UIKit/UIKit.h>
#import <AudioToolbox/AudioToolbox.h>
#import <UserNotifications/UserNotifications.h>
#include <QGuiApplication>

PlatformBridge &PlatformBridge::instance()
{
    static PlatformBridge inst;
    return inst;
}

static UIViewController* rootVC()
{
    return UIApplication.sharedApplication.windows.firstObject.rootViewController;
}

void PlatformBridge::shareText(const QString &text)
{
    NSString *nsText = text.toNSString();
    UIActivityViewController *vc =
        [[UIActivityViewController alloc] initWithActivityItems:@[nsText]
                                          applicationActivities:nil];
    vc.popoverPresentationController.sourceView = rootVC().view;
    [rootVC() presentViewController:vc animated:YES completion:nil];
}

void PlatformBridge::vibrate(int /*durationMs*/)
{
    // iOS ignores duration; use Taptic Engine impact
    AudioServicesPlaySystemSound(kSystemSoundID_Vibrate);
}

void PlatformBridge::showAlert(const QString &title, const QString &message)
{
    UIAlertController *alert =
        [UIAlertController alertControllerWithTitle:title.toNSString()
                                            message:message.toNSString()
                                     preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:@"OK"
                                             style:UIAlertActionStyleDefault
                                           handler:nil]];
    [rootVC() presentViewController:alert animated:YES completion:nil];
}

void PlatformBridge::requestNotificationPermission(std::function<void(bool)> callback)
{
    UNUserNotificationCenter *center =
        [UNUserNotificationCenter currentNotificationCenter];
    [center requestAuthorizationWithOptions:(UNAuthorizationOptionAlert |
                                             UNAuthorizationOptionBadge |
                                             UNAuthorizationOptionSound)
                          completionHandler:^(BOOL granted, NSError *) {
        dispatch_async(dispatch_get_main_queue(), ^{
            callback(static_cast<bool>(granted));
        });
    }];
}
#endif // Q_OS_IOS
```

---

## Summary

| Topic | Android | iOS |
|---|---|---|
| **Deployment tool** | `androiddeployqt` → APK / AAB | `xcodebuild archive` → IPA |
| **Manifest / config** | `AndroidManifest.xml` | `Info.plist` |
| **Native bridge** | `QJniObject` / JNI | `.mm` Obj-C++ files |
| **Permission API (Qt)** | `QPermission` (Qt 6.5+) | `QPermission` + native callbacks |
| **Swift bridge** | N/A | Obj-C bridging header |
| **Store upload** | Google Play Console / AAB | App Store Connect / Transporter |

### Key takeaways

- **`androiddeployqt`** automates the entire Android packaging pipeline; the
  deployment-settings JSON produced by CMake drives all its behaviour. Always
  target the latest stable API level and include `arm64-v8a` for store compliance.

- **`AndroidManifest.xml`** controls permissions, activity configuration, and
  service declarations. Use `QPermission` (Qt 6.5+) for runtime permission
  requests rather than calling JNI directly.

- **`QJniObject` / `QAndroidJniObject`** provide type-safe, RAII access to any
  Java/Kotlin API. The most error-prone part is getting JNI type signatures right –
  use `javap -s` to inspect class signatures, and always validate string conversions
  with `.toString()` before use in Qt.

- **Obj-C++ `.mm` files** are the idiomatic iOS integration layer. Obtain the
  native `UIView *` via `window->winId()` and the `UIViewController` from it to
  present any native UIKit overlay (share sheets, alerts, camera pickers, etc.).

- **Swift** requires an Obj-C bridging layer; expose Swift classes to Obj-C with
  `@objc` annotations, generate the `-Swift.h` header automatically via Xcode,
  and then call from C++ through that Obj-C wrapper.

- **App Store submissions** on both platforms require meeting platform-specific
  requirements: 64-bit only on iOS, AAB format on Google Play, mandatory privacy
  description strings, and correct signing / provisioning.

---

*Generated for the Qt Programming Documentation Series – Topic 90*