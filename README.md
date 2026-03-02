# Shadow Opportunist VR

A quick port of Shadow opportunist to Skyrim VR, as the original didn't work as intended in VR.
I've added an MCM menu to allow controls regarding duration and potency of the effect, whether the Sneak perk is required, and for debugging. 
I've also added a new mirrored power: Shadow Vanisher, which triggers the same magic effect when the Player is sneaked upon (attacked from the rear). 
Not 100% polished yet, but it's a functional version. 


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

- [VR Address Library for SKSEVR](https://www.nexusmods.com/skyrimspecialedition/mods/58101) - needed for VR
- [Shadow Opportunist - A Sneak Addon] (https://www.nexusmods.com/skyrimspecialedition/mods/152602)

---

## Credits
The following projects and repositories were used or referenced:

- [CommonLibSSE NG](https://github.com/alandtse/CommonLibVR/tree/ng)
- [CLibUtil](https://github.com/powerof3/CLibUtil)
- [CLibNGPluginTemplate](https://github.com/ThirdEyeSqueegee/CLibNGPluginTemplate)
- [powerof3's repos](https://github.com/powerof3)
- [Monitor221hz's repos](https://github.com/Monitor221hz)
---
