#pragma once

#include <functional>
#include <memory>
#include <string>

#include "hwa/types.hpp"

namespace hwa {

// Pluggable low-level transport isolating real UART/USB from Docker ROS 2 Mock.
// Ownership rule: io_thread exclusively operates the underlying UART/USB fd.
class ITransport {
 public:
  virtual ~ITransport() = default;
  virtual const char* Name() const noexcept = 0;
  virtual bool Open(const std::string& endpoint) = 0;
  virtual void Close() = 0;
  virtual bool SendFrame(const McuFrame& frame) = 0;
  virtual void SetRxCallback(std::function<void(const McuFrame&)> cb) = 0;
};

std::unique_ptr<ITransport> CreateUartUsbTransport();
std::unique_ptr<ITransport> CreateRos2MockTransport();

}  // namespace hwa
