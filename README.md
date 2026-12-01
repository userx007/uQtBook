# Qt / QML — 105 Topics Every Senior Engineer Must Know

---

## Core C++ & Qt Fundamentals

[01. **Qt Object Model & QObject**](docs/01_Qt_Object_Model_And_QObject.md)<br>
Understanding QObject internals: parent-child ownership, object trees, memory management, and why virtually every Qt class inherits from QObject.

[02. **Signals & Slots Mechanism**](docs/02_Signals_And_Slots_Mechanism.md)<br>
Deep dive into Qt's publish-subscribe system: connect() syntaxes (old string-based vs. new pointer-to-member), connection types (direct, queued, blocking-queued), and thread affinity.

[03. **Meta-Object System & MOC**](docs/03_Meta_Object_System_And_MOC.md)<br>
How the Meta-Object Compiler generates moc_*.cpp files, what Q_OBJECT expands to, and how introspection (QMetaObject) powers signals/slots and QML bindings.

[04. **Qt Property System (Q_PROPERTY)**](docs/04_Qt_Property_System.md)<br>
Declaring properties with READ/WRITE/NOTIFY/RESET, using BINDABLE for Qt 6 property bindings, and exposing C++ properties to QML.

[05. **Memory Management & Object Ownership**](docs/05_Memory_Management_And_Object_Ownership.md)<br>
Parent-owned heap objects, QSharedPointer / QWeakPointer / QScopedPointer, and the rules for transferring ownership to the QML engine.

[06. **Qt Event System**](docs/06_Qt_Event_System.md)<br>
QEvent subclasses, event filters (installEventFilter), posting vs. sending events, and the event loop mechanics inside QCoreApplication::exec().

[07. **Qt Containers vs. STL Containers**](docs/07_Qt_Containers_Vs_STL_Containers.md)<br>
QList, QVector, QMap, QHash, QSet — their implicit sharing (copy-on-write), iterator invalidation rules, and when to prefer std:: alternatives in Qt 6.

[08. **QString, QByteArray & Text Handling**](docs/08_QString_QByteArray_And_Text_Handling.md)<br>
Unicode internals, conversion pitfalls (Latin-1, UTF-8, UTF-16), QStringView for zero-copy reads, and formatting with arg() vs. std::format.

[09. **Qt Type System & QVariant**](docs/09_Qt_Type_System_And_QVariant.md)<br>
Registering custom types with Q_DECLARE_METATYPE and qRegisterMetaType(), packing/unpacking QVariant, and using QVariantMap as a generic data carrier.

[10. **Qt Namespace, Enums & Flags**](docs/10_Qt_Namespace_Enums_And_Flags.md)<br>
Q_ENUM, Q_FLAG, Q_NAMESPACE for exposing enumerations to the meta-object system and QML, plus QFlags<> type-safe bitfield patterns.

---

## QML Language & Engine

[11. **QML Syntax & Type System**](docs/11_QML_Syntax_And_Type_System.md)<br>
Object declarations, property definitions (property type name), attached properties, grouped properties, and how the QML parser maps to C++ types.

[12. **QML Component & Instantiation Model**](docs/12_QML_Component_And_Instantiation_Model.md)<br>
Component{}, Loader{}, dynamic creation via Qt.createComponent() / createObject(), and lazy-loading patterns for large UIs.

[13. **QML Property Bindings & Dependency Tracking**](docs/13_QML_Property_Bindings_And_Dependency_Tracking.md)<br>
How the binding engine tracks dependencies, binding loops, breaking bindings by assignment, and Qt 6's compiled bindings for performance.

[14. **QML Signals & Signal Handlers**](docs/14_QML_Signals_And_Signal_Handlers.md)<br>
Declaring signals in QML, on<Signal> handlers, Connections{} element for cross-object wiring, and connect() from JavaScript.

[15. **JavaScript Integration in QML**](docs/15_JavaScript_Integration_In_QML.md)<br>
Inline JS vs. .js library files, pragma Singleton, import as, and the boundary between QML-managed and JS-managed memory.

[16. **QML Modules & Import System**](docs/16_QML_Modules_And_Import_System.md)<br>
qmldir files, versioned modules, URI namespacing, and how Qt 6 CMake functions (qt_add_qml_module) replace the old resource system.

[17. **Qt Quick Controls 2 Architecture**](docs/17_Qt_Quick_Controls_2_Architecture.md)<br>
Style system (Material, Universal, Fusion, Imagine), customising controls via delegates and background/contentItem/overlay properties.

[18. **QML Value Types vs. Object Types**](docs/18_QML_Value_Types_Vs_Object_Types.md)<br>
Primitive value types (int, real, color, size, rect), structured value types (Qt 6.4+ inline components), and when copies vs. references are made.

[19. **QML Singletons**](docs/19_QML_Singletons.md)<br>
pragma Singleton in .qml files, QML_SINGLETON on C++ types, and patterns for app-wide settings / service objects.

[20. **QML Scoping & Context**](docs/20_QML_Scoping_And_Context.md)<br>
Lexical vs. dynamic scope, id look-up, QQmlContext properties, rootContext injection, and the pitfalls of context-property-based architecture.

---

## C++/QML Integration

[21. **Exposing C++ Classes to QML (QML_ELEMENT)**](docs/21_Exposing_Cpp_Classes_To_QML.md)<br>
QML_ELEMENT, QML_NAMED_ELEMENT, QML_UNCREATABLE, and the CMake qt_add_qml_module workflow to register types without qmlRegisterType().

[22. **Q_INVOKABLE Methods & QML Calls**](docs/22_Q_INVOKABLE_Methods_And_QML_Calls.md)<br>
Marking C++ methods callable from QML/JS, return type constraints, and invokeMethod() for cross-thread calls.

[23. **Context Properties & QQmlContext**](docs/23_Context_Properties_And_QQmlContext.md)<br>
setContextProperty() for injecting C++ objects, the deprecation path in Qt 6, and migrating to QML_ELEMENT singletons.

[24. **Asynchronous C++→QML Communication**](docs/24_Asynchronous_Cpp_To_QML_Communication.md)<br>
Emitting signals from worker threads safely, QMetaObject::invokeMethod with Qt::QueuedConnection, and avoiding direct QML manipulation from non-GUI threads.

[25. **C++ Models for QML (QAbstractListModel)**](docs/25_Cpp_Models_For_QML.md)<br>
Implementing QAbstractListModel with roleNames(), data(), rowCount(); batch updates with beginInsertRows/endInsertRows; and dataChanged() for partial refresh.

[26. **QAbstractItemModel & Tree Models**](docs/26_QAbstractItemModel_And_Tree_Models.md)<br>
parent()/index() implementation for hierarchical data, using TreeView (Qt 6.3+), and flattening trees for ListView with proxy models.

[27. **Proxy Models (QSortFilterProxyModel)**](docs/27_Proxy_Models.md)<br>
Chaining proxy models for filtering and sorting, implementing custom filterAcceptsRow(), and exposing proxy models to QML.

[28. **QML ListModel vs. C++ Model**](docs/28_QML_ListModel_Vs_Cpp_Model.md)<br>
When to use declarative ListModel for simple/prototype data, its performance ceiling, and migration strategies to C++ backed models.

[29. **Registering Enums & Gadgets (Q_GADGET)**](docs/29_Registering_Enums_And_Gadgets.md)<br>
Q_GADGET for value-type structs with meta-object features, QML_VALUE_TYPE, and exposing enums without a full QObject.

[30. **Foreign Type Registration (QML_FOREIGN)**](docs/30_Foreign_Type_Registration.md)<br>
Wrapping third-party or pre-existing C++ types that cannot be modified, using QML_FOREIGN + QML_ELEMENT to create proxy registrations.

---

## Qt Quick Rendering & Scene Graph

[31. **Qt Quick Scene Graph Architecture**](docs/31_Qt_Quick_Scene_Graph_Architecture.md)<br>
The render thread, scene graph node tree vs. QML object tree, synchronisation phase, and why you must never touch scene graph nodes on the GUI thread.

[32. **Custom QQuickItem in C++**](docs/32_Custom_QQuickItem_In_Cpp.md)<br>
Subclassing QQuickItem, overriding updatePaintNode(), creating QSGGeometryNode / QSGFlatColorMaterial, and flagging ItemHasContents.

[33. **QSGNode Hierarchy & Materials**](docs/33_QSGNode_Hierarchy_And_Materials.md)<br>
QSGGeometryNode, QSGTransformNode, QSGClipNode, built-in vs. custom QSGMaterial + QSGMaterialShader (GLSL / SPIR-V via Qt RHI).

[34. **Qt RHI (Rendering Hardware Interface)**](docs/34_Qt_RHI.md)<br>
The abstraction over Vulkan, Metal, D3D11/12, and OpenGL; creating QRhi, QRhiBuffer, QRhiTexture; and integrating with Qt Quick's render loop.

[35. **ShaderEffect & GLSL in QML**](docs/35_ShaderEffect_And_GLSL_In_QML.md)<br>
ShaderEffect item, fragmentShader / vertexShader with .qsb compiled shaders (qsb tool), animated uniforms, and the Qt Quick Effects module.

[36. **Qt Quick Render Loops (basic, threaded, windows)**](docs/36_Qt_Quick_Render_Loops.md)<br>
How render loops differ, selecting one via QSG_RENDER_LOOP, synchronise() / render() callbacks in QQuickRenderControl for offscreen rendering.

[37. **Offscreen Rendering & QQuickRenderControl**](docs/37_Offscreen_Rendering_And_QQuickRenderControl.md)<br>
Rendering a Qt Quick scene to a texture or image without a visible window: use cases for video export, thumbnails, and embedded GL contexts.

[38. **Layer & Caching (layer.enabled)**](docs/38_Layer_And_Caching.md)<br>
When to use layer.enabled to cache a subtree as a texture, layer.effect for post-processing, and the GPU memory / overdraw trade-offs.

[39. **Qt Quick 3D Fundamentals**](docs/39_Qt_Quick_3D_Fundamentals.md)<br>
View3D, PerspectiveCamera, DirectionalLight, Model with built-in meshes and imported glTF assets, and the spatial scene graph.

[40. **Qt Quick 3D Materials & Shaders**](docs/40_Qt_Quick_3D_Materials_And_Shaders.md)<br>
PrincipledMaterial, CustomMaterial with vertex/fragment shader snippets, Texture, and baking lightmaps with the lightmapper.

---

## Layouts, Navigation & UX Patterns

[41. **Anchors vs. Layouts vs. Positioners**](docs/41_Anchors_Vs_Layouts_Vs_Positioners.md)<br>
When anchors are appropriate vs. RowLayout/ColumnLayout/GridLayout, performance considerations, and combining both without conflicts.

[42. **StackView, SwipeView & Navigation**](docs/42_StackView_SwipeView_And_Navigation.md)<br>
Push/pop patterns with StackView, transition customisation, SwipeView for tab-based apps, and building a router pattern in QML.

[43. **Drawer, Popup & Overlay**](docs/43_Drawer_Popup_And_Overlay.md)<br>
Modal/non-modal popups, Overlay.modal / Overlay.modeless backgrounds, Drawer edge attachment, and z-ordering in Qt Quick Controls 2.

[44. **Responsive & Adaptive Layouts**](docs/44_Responsive_And_Adaptive_Layouts.md)<br>
Screen density (Qt.application.devicePixelRatio), Qt.ScreenOrientation, Layout.preferredWidth with breakpoints, and multi-form-factor design patterns.

[45. **Focus, Key Handling & Accessibility**](docs/45_Focus_Key_Handling_And_Accessibility.md)<br>
activeFocus vs. focus, FocusScope, Keys.onPressed, Qt Quick Accessibility (Accessible attached property), and keyboard navigation loops.

---

## Models, Data & State Management

[46. **State Machine Framework (Qt SCXML / QStateMachine)**](docs/46_State_Machine_Framework.md)<br>
QStateMachine, QState, QSignalTransition, QFinalState; and the declarative StateGroup / State / Transition in QML for UI state.

[47. **QML State & Transitions**](docs/47_QML_State_And_Transitions.md)<br>
PropertyChanges, AnchorChanges, ParentChange inside State{}; Transition{} with NumberAnimation and SequentialAnimation for fluid state changes.

[48. **Animations: Types & Composition**](docs/48_Animations_Types_And_Composition.md)<br>
PropertyAnimation, NumberAnimation, ColorAnimation, PathAnimation, SequentialAnimation, ParallelAnimation, Animator (scene-graph-thread), and SmoothedAnimation / SpringAnimation.

[49. **QML Behaviour & SmoothedAnimation**](docs/49_QML_Behaviour_And_SmoothedAnimation.md)<br>
Behavior on {} for implicit property transitions, SmoothedAnimation vs. SpringAnimation velocity/damping, and when Behavior conflicts with explicit animations.

[50. **Settings & Persistent Storage (QSettings / Qt.labs.settings)**](docs/50_Settings_And_Persistent_Storage.md)<br>
QSettings INI/registry/plist backends, the QML Settings{} type, and migration strategies for user preferences across app versions.

---

## Multithreading & Concurrency

[51. **QThread & Worker Objects**](docs/51_QThread_And_Worker_Objects.md)<br>
Worker object pattern (moveToThread) vs. QThread subclassing, thread affinity of signals/slots, and safe deletion of threaded objects.

[52. **QtConcurrent & Thread Pool**](docs/52_QtConcurrent_And_Thread_Pool.md)<br>
QtConcurrent::run(), map(), mappedReduced(), QFuture<T> and QFutureWatcher<T> for progress/result notification on the GUI thread.

[53. **QPromise & Coroutine-style Async (Qt 6)**](docs/53_QPromise_And_Async_Qt6.md)<br>
QPromise<T> for producer-side future control, continuation chaining with .then()/.onFailed(), and integration with C++20 coroutines via qt-coroutines.

[54. **Thread Safety: QMutex, QReadWriteLock, QAtomicInt**](docs/54_Thread_Safety_Primitives.md)<br>
Choosing the right primitive, RAII guards (QMutexLocker), lock-free patterns with QAtomicPointer, and avoiding deadlocks in Qt signal chains.

[55. **QML & Multithreading Constraints**](docs/55_QML_And_Multithreading_Constraints.md)<br>
Why QML objects must only be accessed from the GUI thread, WorkerScript{} for background JS, and the messaging API between WorkerScript and main thread.

---

## Networking & IPC

[56. **QNetworkAccessManager & HTTP**](docs/56_QNetworkAccessManager_And_HTTP.md)<br>
GET/POST requests, QNetworkReply signals, SSL/TLS configuration, cookie jars, and integrating with QML via C++ wrapper models.

[57. **Qt WebSockets & MQTT**](docs/57_Qt_WebSockets_And_MQTT.md)<br>
QWebSocket client/server, framing and ping/pong, QtMqtt for IoT telemetry, and connecting WebSocket data to live QML models.

[58. **Qt D-Bus Integration**](docs/58_Qt_DBus_Integration.md)<br>
QDBusInterface for method calls, QDBusAdaptor for exposing services, introspection via qdbusxml2cpp, and best practices on Linux desktop.

[59. **Qt Remote Objects (QtRO)**](docs/59_Qt_Remote_Objects.md)<br>
REPLICA/SOURCE pattern, .rep IDL files, QRemoteObjectHost, and distributing objects across processes or network nodes.

[60. **Local IPC: QLocalSocket & QSharedMemory**](docs/60_Local_IPC_QLocalSocket_And_QSharedMemory.md)<br>
Named pipes via QLocalSocket / QLocalServer, QSharedMemory for zero-copy data sharing, and QSystemSemaphore for process synchronisation.

---

## File I/O, Resources & Serialisation

[61. **Qt Resource System (QRC & CMake)**](docs/61_Qt_Resource_System.md)<br>
Embedding assets with qt_add_resources(), accessing via :/ prefix, large file strategy with qt_add_big_resources(), and runtime resource loading.

[62. **QFile, QDir & QFileSystemWatcher**](docs/62_QFile_QDir_And_QFileSystemWatcher.md)<br>
Cross-platform path handling with QDir, sequential vs. random-access QFile, and monitoring directories/files for live reload patterns.

[63. **JSON with QJsonDocument**](docs/63_JSON_With_QJsonDocument.md)<br>
Parsing/serialising with QJsonDocument, QJsonObject, QJsonArray; error handling; and performance comparison with third-party libraries (simdjson, nlohmann).

[64. **XML: QXmlStreamReader / Writer**](docs/64_XML_QXmlStreamReader_Writer.md)<br>
Streaming SAX-style parsing with QXmlStreamReader for low-memory footprint, QXmlStreamWriter for generation, and DOM via QDomDocument.

[65. **SQLite with Qt SQL (QSqlDatabase)**](docs/65_SQLite_With_Qt_SQL.md)<br>
Opening SQLite databases, QSqlQuery / QSqlTableModel / QSqlRelationalTableModel, prepared statements to prevent SQL injection, and exposing SQL models to QML.

---

## Testing & Debugging

[66. **Qt Test Framework (QTest)**](docs/66_Qt_Test_Framework.md)<br>
QVERIFY / QCOMPARE / QFETCH / QBENCHMARK macros, data-driven tests with QTest::addColumn, testing signals with QSignalSpy, and integrating with CTest/CMake.

[67. **Testing QML with QQuickTest**](docs/67_Testing_QML_With_QQuickTest.md)<br>
QUICK_TEST_MAIN, TestCase{} in QML, verify() / compare() / wait(), simulating mouse/keyboard events with mouseClick() and keyClick().

[68. **GammaRay — Runtime Qt Introspection**](docs/68_GammaRay_Runtime_Introspection.md)<br>
Using GammaRay to inspect the QObject tree, signal/slot connections, scene graph nodes, state machines, and network traffic at runtime.

[69. **Qt Creator Debugger & QML Profiler**](docs/69_Qt_Creator_Debugger_And_QML_Profiler.md)<br>
Pretty-printers for Qt types in GDB/LLDB, the QML Profiler timeline (binding evaluations, signal handlers, paint times), and CPU/GPU frame analysis.

[70. **Sanitisers & Static Analysis with Qt**](docs/70_Sanitisers_And_Static_Analysis.md)<br>
Building with ASan/UBSan/TSan, integrating clang-tidy Qt checks, qmllint for QML type errors, and qmlformat enforcement in CI.

---

## Build System & Project Structure

[71. **CMake & qt_add_executable / qt_add_qml_module**](docs/71_CMake_Qt_Build_System.md)<br>
Modern CMake Qt 6 project structure, find_package(Qt6), qt_add_qml_module with SOURCES / QML_FILES / RESOURCES, and NO_CACHEGEN vs. IMPORTS.

[72. **Qt 6 Migration from Qt 5**](docs/72_Qt6_Migration_From_Qt5.md)<br>
Removed APIs (QLinkedList, QRegExp, high-DPI changes), porting signals/slots, Qt5Compat module, and the porting tool qt5to6.

[73. **Cross-Compilation for Embedded (Yocto / Buildroot)**](docs/73_Cross_Compilation_For_Embedded.md)<br>
CMake toolchain files for ARM, configuring Qt's cmake/qt.toolchain.cmake, sysroot setup, and deploying to embedded Linux targets.

[74. **qmake Legacy Projects & Interop**](docs/74_qmake_Legacy_Projects_And_Interop.md)<br>
Reading and maintaining .pro files, SUBDIRS template, CONFIG flags, and wrapping qmake projects inside CMake with ExternalProject_Add.

[75. **Deployment: windeployqt, macdeployqt, linuxdeployqt**](docs/75_Deployment_Tools.md)<br>
Bundling Qt DLLs/frameworks, handling QML import path for deployed apps, AppImage/Flatpak packaging on Linux, and code signing on macOS/Windows.

---

## Performance & Optimisation

[76. **QML Performance Best Practices**](docs/76_QML_Performance_Best_Practices.md)<br>
Avoiding binding recalculation storms, asynchronous Image loading, delegate recycling in ListView, and reducing the number of QML object instantiations.

[77. **Delegate Recycling & ListView Optimisation**](docs/77_Delegate_Recycling_And_ListView_Optimisation.md)<br>
cacheBuffer, displayMarginBeginning/End, reuseItems (Qt 5.15+ TableView), and the Component.onDestruction / ListView.onPooled lifecycle hooks.

[78. **Qt Quick Compiler & QML Ahead-of-Time Compilation**](docs/78_Qt_Quick_Compiler_And_AOT.md)<br>
Qt Quick Compiler (Qt 5), qmlcachegen and qmlsc in Qt 6, type annotations for AOT eligibility, and measuring startup and runtime gains.

[79. **Memory Profiling Qt Apps (Heaptrack, Valgrind)**](docs/79_Memory_Profiling_Qt_Apps.md)<br>
Using Heaptrack for heap allocation flamegraphs, Massif for peak memory, Valgrind/memcheck for leaks in Qt apps, and interpreting Qt's internal pool allocators.

[80. **GPU Profiling: RenderDoc & Qt RHI Statistics**](docs/80_GPU_Profiling_RenderDoc_And_RHI.md)<br>
Capturing frames with RenderDoc, inspecting draw calls and shader invocations, QSG_VISUALIZE modes (overdraw, batches, clip, changes), and RHI statistics API.

---

## Internationalisation & Accessibility

[81. **Qt Internationalisation (tr(), lupdate, lrelease)**](docs/81_Qt_Internationalisation.md)<br>
Wrapping strings with tr() and qsTr(), extracting with lupdate, translating in Qt Linguist, loading .qm files at runtime, and plural forms.

[82. **RTL Layouts & Mirroring**](docs/82_RTL_Layouts_And_Mirroring.md)<br>
LayoutMirroring.enabled for Arabic/Hebrew, Qt::LayoutDirection, mirrored property on images/icons, and testing RTL in the simulator.

[83. **Qt Accessibility (QAccessible)**](docs/83_Qt_Accessibility.md)<br>
Implementing QAccessibleInterface for custom widgets, the Accessible{} attached object in QML, testing with screen readers (NVDA, Orca), and WCAG compliance.

---

## Styling, Theming & Branding

[84. **Qt Style Sheets (QSS) for Widgets**](docs/84_Qt_Style_Sheets_For_Widgets.md)<br>
CSS-like selectors for QWidget subclasses, box model properties, pseudo-states (::hover, ::pressed), and performance limitations vs. delegate painting.

[85. **Qt Quick Controls 2 Custom Styling**](docs/85_Qt_Quick_Controls_2_Custom_Styling.md)<br>
Creating a custom style with QML_SINGLETON style plugin, overriding control templates, using Material theme tokens, and distributing a style as a Qt module.

[86. **Dynamic Theming & Dark Mode**](docs/86_Dynamic_Theming_And_Dark_Mode.md)<br>
System palette (Qt.application.palette), QStyle::StandardPixmap, Material.theme toggle, and binding colours to a central theme singleton updated at runtime.

---

## Platform Integration

[87. **Qt Platform Abstraction (QPA) Plugins**](docs/87_Qt_Platform_Abstraction.md)<br>
How QPA decouples Qt from the OS windowing system, selecting a platform plugin (-platform xcb/wayland/windows/cocoa), and writing a minimal custom QPA.

[88. **Native Dialogs & System Integration**](docs/88_Native_Dialogs_And_System_Integration.md)<br>
QFileDialog, QColorDialog, QMessageBox native vs. Qt-rendered, Lab.platform FileDialog in QML, and accessing system tray (QSystemTrayIcon).

[89. **Qt on Embedded / EGLFS & Wayland**](docs/89_Qt_On_Embedded_EGLFS_And_Wayland.md)<br>
EGLFS for single-app framebuffer, Qt Wayland Compositor for multi-process shell, XDG shell protocol, and hardware cursor optimisation.

[90. **Qt for Android & iOS**](docs/90_Qt_For_Android_And_iOS.md)<br>
androiddeployqt, AndroidManifest.xml customisation, JNI bridge (QAndroidJniObject), Obj-C/Swift integration via QCocoaWindow, and App Store submission.

[91. **Qt WebEngine & WebChannel**](docs/91_Qt_WebEngine_And_WebChannel.md)<br>
Embedding Chromium with QWebEngineView / WebEngineView QML, QWebChannel for bidirectional JS↔C++ messaging, and security considerations (CORS, CSP).

---

## Security

[92. **Qt TLS / SSL (QSslSocket & QSslConfiguration)**](docs/92_Qt_TLS_SSL.md)<br>
Configuring QSslConfiguration, certificate pinning, verifying peer certificates, choosing backend (OpenSSL, Schannel, SecureTransport), and handling SslErrors.

[93. **Secure Coding Patterns in Qt**](docs/93_Secure_Coding_Patterns_In_Qt.md)<br>
Input validation with QRegularExpression, avoiding SQL injection (prepared statements), safe IPC (authentication tokens on QLocalSocket), and sandboxing QtWebEngine.

---

## Advanced QML Patterns

[94. **QML Dependency Injection & Architectures (MVC, MVVM)**](docs/94_QML_Dependency_Injection_And_Architectures.md)<br>
Implementing MVVM with C++ ViewModels exposed as QML_ELEMENT, constructor injection vs. property injection, and separating UI logic from business logic.

[95. **QML Plugin Development**](docs/95_QML_Plugin_Development.md)<br>
Creating a QQmlExtensionPlugin, implementing registerTypes(), distributing as a shared library with a qmldir, and versioned type exports.

[96. **Qt Quick TableView & Large Datasets**](docs/96_Qt_Quick_TableView_And_Large_Datasets.md)<br>
TableView with QAbstractTableModel, column resizing via HorizontalHeaderView, row/column spanning, and virtualisation for millions of rows.

[97. **Qt Quick PathView & Custom Delegates**](docs/97_Qt_Quick_PathView_And_Custom_Delegates.md)<br>
Path, PathLine, PathCurve, PathAttribute for per-item properties, and building carousels or coverflow-style UIs with PathView.

[98. **Drag & Drop in Qt Quick**](docs/98_Drag_And_Drop_In_Qt_Quick.md)<br>
Drag{} attached object, DropArea{}, MIME data via QMimeData in C++, cross-window drag, and the internal QML-only re-ordering pattern.

[99. **QML Shaders & Visual Effects (Qt 6.5+ MultiEffect)**](docs/99_QML_Shaders_And_Visual_Effects.md)<br>
MultiEffect for blur/colorize/shadow/mask in one pass, the Qt Quick Effect Maker tool for authoring custom effects, and performance vs. ShaderEffect raw usage.

[100. **Qt Application Architecture at Scale**](docs/100_Qt_Application_Architecture_At_Scale.md)<br>
Structuring large Qt/QML codebases: feature-based module layout, CMake component libraries, plugin registries, shared QML design system, and CI/CD pipelines with ctest + LCOV coverage.

---

## Miscellaneous

[101. **Qt Smart Pointers**](docs/101_Qt_Smart_Pointers.md)<br>
[102. **Qt6 Smart Pointers Reference**](docs/102_Qt6_Smart_Pointers_Reference.md)<br>
[103. **Qt6 Concurrency Reference**](docs/103_Qt6_Concurrency_Reference.md)<br>
[104. **Qt DataStructures Performance**](docs/104_Qt_DataStructures_Performance.md)<br>
[105. **Building custom controls in Qt6 QML**](docs/105_Qt6_Custom_Controls_Guide.md)<br>


*Generated for senior Qt/QML engineers — each linked `.md` file contains deep-dive explanations, pitfalls, and C++/QML code examples.*
