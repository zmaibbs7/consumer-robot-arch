# Third-Party Header-Only Libraries (`base/third_party/`)

V2 keeps the repository lightweight by preferring `find_package()` for system/ROS 2 packages (`spdlog`, `yaml-cpp`, `nlohmann_json`, `cpr`, `GTest`), and reserving this directory for small C++17 single-header libraries when offline / cross-compiling:

| Library | Role | Upstream |
| :--- | :--- | :--- |
| `magic_enum.hpp` | C++17 enum-to-string reflection for HFSM/logging | `Neargye/magic_enum` |
| `expected.hpp` | C++17 `tl::expected<T, E>` | `TartanLlama/expected` |
| `BS_thread_pool.hpp` | Lightweight C++17 thread pool wrapped by `base/runtime/thread_pool.hpp` | `bshoshany/thread-pool` |

> In V2 zero-dependency standalone builds, `base/utils` and `base/runtime` provide minimal C++17 built-in fallbacks so the entire skeleton compiles and passes tests out of the box.
