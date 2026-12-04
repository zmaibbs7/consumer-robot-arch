#include "cbot/base/runtime/json_codec.hpp"

#include "cbot/base/runtime/atomic_file.hpp"

namespace cbot::base {

Result<Json> JsonCodec::Parse(const std::string& raw) {
  try {
    return Ok(Json::parse(raw));
  } catch (const std::exception& e) {
    return Err(ErrorCode::kConfigParseFailed, e.what());
  }
}

Result<std::string> JsonCodec::ValidateRawJson(const std::string& raw) {
  auto parsed = Parse(raw);
  if (!parsed) {
    return Err(parsed.error().code, parsed.error().message);
  }
  return Ok(parsed->dump());
}

Result<Json> JsonCodec::LoadFile(const std::string& path) {
  auto text = AtomicFile::ReadText(path);
  if (!text) {
    return Err(text.error().code, text.error().message);
  }
  return Parse(*text);
}

Result<void> JsonCodec::SaveFileAtomic(const std::string& path, const Json& value, int indent) {
  return AtomicFile::WriteText(path, value.dump(indent));
}

}  // namespace cbot::base
