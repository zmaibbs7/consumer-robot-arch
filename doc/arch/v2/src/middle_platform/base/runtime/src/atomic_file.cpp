#include "cbot/base/runtime/atomic_file.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <sstream>
#include <unistd.h>

namespace cbot::base {
namespace {

std::string ParentDir(const std::string& path) {
  const auto pos = path.find_last_of('/');
  if (pos == std::string::npos) {
    return ".";
  }
  return (pos == 0) ? "/" : path.substr(0, pos);
}

}  // namespace

Result<void> AtomicFile::WriteText(const std::string& path, const std::string& content) {
  const std::string tmp_path = path + ".tmp";
  const int fd = ::open(tmp_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) {
    return Err(ErrorCode::kIoError,
               "open failed for " + tmp_path + ": " + std::strerror(errno));
  }

  std::size_t total = 0;
  while (total < content.size()) {
    const ssize_t written = ::write(fd, content.data() + total, content.size() - total);
    if (written < 0) {
      if (errno == EINTR) {
        continue;
      }
      const int err = errno;
      ::close(fd);
      std::remove(tmp_path.c_str());
      return Err(ErrorCode::kIoError,
                 "write failed for " + tmp_path + ": " + std::strerror(err));
    }
    total += static_cast<std::size_t>(written);
  }

  if (::fsync(fd) != 0) {
    const int err = errno;
    ::close(fd);
    std::remove(tmp_path.c_str());
    return Err(ErrorCode::kIoError, "fsync failed: " + std::string(std::strerror(err)));
  }
  ::close(fd);

  if (::rename(tmp_path.c_str(), path.c_str()) != 0) {
    const int err = errno;
    std::remove(tmp_path.c_str());
    return Err(ErrorCode::kIoError, "rename failed: " + std::string(std::strerror(err)));
  }

  const std::string dir = ParentDir(path);
  const int dir_fd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY);
  if (dir_fd >= 0) {
    (void)::fsync(dir_fd);
    ::close(dir_fd);
  }
  return Ok();
}

Result<std::string> AtomicFile::ReadText(const std::string& path) {
  std::ifstream ifs(path);
  if (!ifs.is_open()) {
    return Err(ErrorCode::kConfigNotFound, "Cannot open file: " + path);
  }
  std::ostringstream oss;
  oss << ifs.rdbuf();
  return Ok(oss.str());
}

}  // namespace cbot::base
