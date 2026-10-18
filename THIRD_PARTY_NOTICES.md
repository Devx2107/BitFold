# Third-party notices

BitFold's Huffman engine, format, interface and icon are implemented in this
repository. No external compression implementation is linked into the engine.

The desktop application dynamically links Qt Core, GUI, Quick, Quick Controls,
Quick Dialogs and QML from Qt 6.8.3
in the verified build. Qt is copyright The Qt Company Ltd. and other contributors.
Qt's open-source distribution offers licensing options; this build uses the
LGPLv3 option for these modules. License texts are under `licenses/`.

Qt source corresponding to the unmodified 6.8.3 binaries is available from:
https://download.qt.io/archive/qt/6.8/6.8.3/submodules/qtbase-everywhere-src-6.8.3.zip

https://download.qt.io/archive/qt/6.8/6.8.3/submodules/qtdeclarative-everywhere-src-6.8.3.zip

The staged package includes both source archives under `thirdparty-source/`,
with its own third-party notices and build configuration files, plus Qt's SBOM.

Build instructions and source documentation are at https://doc.qt.io/qt-6.8/.
Qt's bundled third-party components have their own notices in the corresponding
Qt source tree and the shipped Qt SBOM when available. Before public distribution,
preserve the applicable component notices and satisfy the LGPL source/relinking
requirements for the exact binaries being distributed. Qt's source can be rebuilt
and compatible DLLs substituted in the application folder. This project imposes
no restriction on reverse engineering for debugging modifications to Qt.

The Visual C++ runtime is provided by Microsoft under its own terms. Install the
official supported x64 Redistributable; do not extract arbitrary DLLs from system
directories. The packaging script does not redistribute compiler runtime DLLs.

Development/testing tools (CMake, MSVC, Python, aqtinstall) are not bundled into the
application. aqtinstall was used only to retrieve the official Qt binary kit.

This repository does not assign an open-source license to the owner's original
code. Choose that separately before public release; third-party license notices
do not license the project's original source automatically.
