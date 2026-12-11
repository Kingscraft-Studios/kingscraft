#pragma once

// Compatibility header.
//
// The old mutable KeyBindHandler (per-layer std::function tables mutated by
// GameLogic while the input thread iterated them) has been replaced by the
// action-based subsystem below:
//
//   Action          - POD action IDs
//   BindingTable    - immutable flattened snapshot
//   BindingRegistry - thread-safe context ownership (RAII ContextHandle)
//   ActionRouter    - GameLogic-only action dispatch (RAII Subscription)
//   InputSystem     - input-thread binding evaluation + action state
//
// New code should include the specific headers directly.
#include "engine/Input/Action.hpp"
#include "engine/Input/BindingTable.hpp"
#include "engine/Input/BindingRegistry.hpp"
#include "engine/Input/ActionRouter.hpp"
#include "engine/Input/InputSystem.hpp"
