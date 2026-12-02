#include "hwa/transport.hpp"

#include <iostream>

namespace hwa {
namespace {

class Ros2MockTransport final : public ITransport {
 public:
  const char* Name() const noexcept override { return "ros2_mock"; }

  bool Open(const std::string& endpoint) override {
    endpoint_ = endpoint;
    opened_ = true;
    std::cout << "[INFO] [hwa:ros2_mock] attached mock topic=" << endpoint_ << "\n";
    return true;
  }

  void Close() override { opened_ = false; }

  bool SendFrame(const McuFrame& frame) override {
    if (!opened_) {
      return false;
    }
    // In mock mode, echo a sample frame back via rx callback if registered.
    if (rx_cb_) {
      rx_cb_(frame);
    }
    return true;
  }

  void SetRxCallback(std::function<void(const McuFrame&)> cb) override {
    rx_cb_ = std::move(cb);
  }

 private:
  std::string endpoint_;
  bool opened_{false};
  std::function<void(const McuFrame&)> rx_cb_;
};

}  // namespace

std::unique_ptr<ITransport> CreateRos2MockTransport() {
  return std::make_unique<Ros2MockTransport>();
}

}  // namespace hwa
