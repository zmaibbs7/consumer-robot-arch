#pragma once

#include <string>
#include <string_view>

#include <magic_enum/magic_enum.hpp>

namespace cbot::base {

// Zero-boilerplate enum-to-string helper backed by magic_enum v0.9.7 (C++17).
// Note: magic_enum's default reflection range is [-128, 128]; use it for dense
// state/command enums, and use an exhaustive switch for sparse segmented codes (e.g. 1000-4999).
template <typename EnumT>
constexpr std::string_view EnumName(EnumT value) noexcept {
  return magic_enum::enum_name(value);
}

template <typename EnumT>
inline std::string EnumNameStr(EnumT value) {
  return std::string(magic_enum::enum_name(value));
}

}  // namespace cbot::base
