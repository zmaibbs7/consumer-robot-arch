# Third-Party Dependencies & Version Manifest (`base/third_party/`)

为兼顾**离线/交叉编译可靠性**与**仓库轻量化**，本目录仅拷贝经过裁剪的 **C++17 单头文件库**（已剔除 `.git/`、测试、示例与文档，仅保留单头文件与 `LICENSE`，总计约 **1.5 MB**）；重型/系统级库直接复用 `robotics-develop:humble` 容器预装版本。

---

## 一、 仓库内拷贝的单头文件库清单（Vendored）

| 目录 / 文件 | 上游项目 | 锁定版本（Tag） | 开源协议 | C++ 标准 | 归属目标 | 用途 |
| :--- | :--- | :---: | :---: | :---: | :---: | :--- |
| `magic_enum/magic_enum.hpp` | `Neargye/magic_enum` | **`v0.9.7`** | MIT | C++17 | `cbot_base_utils` | 枚举反射转字符串，消灭手写 `switch-case` |
| `tl/expected.hpp` | `TartanLlama/expected` | **`v1.1.0`** | CC0-1.0 | C++11/17 | `cbot_base_utils` | C++17 版 `std::expected`（`Result<T>` 统一错误处理） |
| `nlohmann/json.hpp` | `nlohmann/json` | **`v3.11.3`** | MIT | C++11/17 | `cbot_base_runtime` | JSON 解析与结构体序列化 |
| `BS/BS_thread_pool.hpp` | `bshoshany/thread-pool` | **`v4.1.0`** | MIT | C++17 | `cbot_base_runtime` | 固定后台线程池底座（外层封装 `DoneQueue` 回主线程） |
| `httplib/httplib.h` | `yhirose/cpp-httplib` | **`v0.18.3`** | MIT | C++11/17 | `cbot_base_runtime` | HTTP / HTTPS 客户端（直连容器 OpenSSL，零 `libcurl-dev` 依赖） |

---

## 二、 容器预装系统库清单（`robotics-develop:humble`，通过 `find_package` 链接）

| 库名称 | 容器预装版本 | 归属目标 | 用途 |
| :--- | :---: | :---: | :--- |
| `spdlog` (`libspdlog-dev`) + `fmt` (`libfmt-dev`) | `1.9.2` / `8.1.1` | `cbot_base_utils` | 异步滚动文件日志与类型安全格式化 |
| `yaml-cpp` (`libyaml-cpp-dev`) | `0.7.0` | `cbot_base_runtime` | `products/*.yaml` 继承解析与 `workflows/*.yaml` 解析 |
| `OpenSSL` (`libssl-dev`) | `3.0.2` | `cbot_base_runtime` | 为 `cpp-httplib` 提供 HTTPS TLS 能力 |
| `GoogleTest` (`ament_cmake_gtest` / `libgtest-dev`) | `1.11.0` | `tests/` | ROS 2 `colcon test` 单元测试框架 |

---

## 三、 升级规范

升级任一拷贝库时，必须同步做到：
1. 仅拉取官方 Release Tag 对应的单头文件与 `LICENSE`，禁止带入 `.git/`、测试或示例目录；
2. 同步更新本表中的 **锁定版本（Tag）**；
3. 在 `robotics-develop:humble` 容器内执行 `make build && make test` 验证 `-Wall -Wextra -Werror` 零警告通过。
