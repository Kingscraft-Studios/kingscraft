# Project structure

All first-party code lives under `src/`. There is no separate `include/` tree.

```text
src/
  main.cpp          process entry point: watchdog by default, engine with --gamengine
  common/           shared by both processes (IPC, logging, platform, serialization)
  engine/           game engine: Core, Renderer, Vulkan, UI, Threads, ...
  watchdog/         supervisor process: process launch, logging, IPC handling
```

Includes are component-qualified and match the tree:

```cpp
#include "common/IPC/KCLinkMessage.hpp"
#include "engine/Core/Constants.hpp"
#include "watchdog/WatchdogLog.hpp"
```

Rules:

- `common/` never includes `engine/` or `watchdog/`.
- `engine/` and `watchdog/` may include `common/`, but not each other.
- Platform backends are selected in CMake: only `common/Platform/Linux` and
  `common/Platform/Windows` are compiled.
- Headers live next to their `.cpp` files. Internal folder names (`Core`,
  `Renderer`, `IPC`, ...) are kept from the old tree.
