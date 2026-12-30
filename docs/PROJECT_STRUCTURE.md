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
- Every on-disk format version lives in `common/Versions.hpp` (`Versions`) and
  every custom-file magic lives beside it (`Magics`). Nothing else declares its
  own format/magic constants.
- `engine/Serializer/` owns format encoding/decoding only. The matching
  `engine/IO/Templates/` classes own paths, staging and disk reads/writes, and
  delegate the bytes they store to a serializer.
- Persistent formats support only their latest version. Do not add backward
  compatibility or migration logic when changing a format; this policy changes
  only after a DFU library (`libDFU.so` / `libDFU.dll`) is developed under
  `libs/DFU/`.
- Resource and registry identities are canonical strings such as
  `kingscraft:stone`; do not encode them into numeric IDs. Runtime gameplay uses
  `T*` or `T&`, while chunk payloads store names once in a palette and refer to
  them by compact indices.
