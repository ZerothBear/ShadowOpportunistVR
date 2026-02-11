# Shadow Opportunist

A lightweight SKSE plugin that applies temporary bonuses when the player is detected while sneaking.

---

## Clone and Build

Open terminal (e.g., PowerShell) and run the following commands:

```
git clone --recurse-submodules -j8 https://github.com/gabriel-andreescu/ShadowOpportunist.git
cd ShadowOpportunist
.\extern\vcpkg\bootstrap-vcpkg.bat
cmake --preset=build-release
cmake --build --preset=release
```

If you already cloned without submodules:

```
git submodule update --init --recursive
.\extern\vcpkg\bootstrap-vcpkg.bat
```

Optionally:

```
cp CMakeUserPresets.json.template CMakeUserPresets.json
```

### **Debugging**

- [Steamless](https://github.com/atom0s/Steamless/releases)

#### Option 1:

- set `WAIT_FOR_DEBUGGER` to `ON` in your CMake preset
- run `skse64_loader.exe`
- attach debugger to `SkyrimSE.exe`

#### Option 2:

- build [SKSE](https://github.com/ianpatt/skse64) from sources with the Debug config
- copy the built files and their PDB to the Skyrim folder
- run `skse64_loader.exe`
- attach debugger to `SkyrimSE.exe`

### **Deployment**

Use the `deploy-debug` preset (see `CMakeUserPresets.json.template`) to automatically copy the plugin to your Skyrim
Data directory, if configured.

For deployment to multiple targets split the paths with a `;` (e.g., `C:/path1/data;C:/path2/data`)

### **Packaging**

By default, a 7z archive is outputted in the `dist` folder if using the `build-release` or `build-debug` presets.

---

### **INI Settings**

On first run, the plugin creates a config file at:

```
Data/SKSE/Plugins/ShadowOpportunist.ini
```

Architecture and module conventions are documented in `docs/Architecture.md`.

---

## Requirements

- [Git](https://git-scm.com/downloads)
- [Visual Studio Community 2022](https://visualstudio.microsoft.com/)
    - Desktop development with C++
- [CMake](https://cmake.org/)
    - Add the cmake.exe install path to the `PATH` environment variable
- [Vcpkg](https://github.com/microsoft/vcpkg)
    - Included as a git submodule at `extern/vcpkg`

### **Register Visual Studio as a Generator**

Open PowerShell and run the following command:

```
& "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" amd64
```

---

## User Requirements

- [Address Library for SKSE](https://www.nexusmods.com/skyrimspecialedition/mods/32444) - needed for SE/AE
- [VR Address Library for SKSEVR](https://www.nexusmods.com/skyrimspecialedition/mods/58101) - needed for VR

---

## Credits

Thanks to the entire open source community, it provided a ton of invaluable information during my learning.
A special thanks to [Doodlum](https://github.com/doodlum), who pointed me in the right direction when I started.

The following projects and repositories were directly used or served as important references:

- [CommonLibSSE NG](https://github.com/alandtse/CommonLibVR/tree/ng)
- [CLibUtil](https://github.com/powerof3/CLibUtil)
- [skyrim-community-shaders](https://github.com/doodlum/skyrim-community-shaders)
- [CLibNGPluginTemplate](https://github.com/ThirdEyeSqueegee/CLibNGPluginTemplate)
- [powerof3's repos](https://github.com/powerof3)
- [Monitor221hz's repos](https://github.com/Monitor221hz)
- ThirdEyeSqueegee's repos
- the xRE SE Discord channel

---
