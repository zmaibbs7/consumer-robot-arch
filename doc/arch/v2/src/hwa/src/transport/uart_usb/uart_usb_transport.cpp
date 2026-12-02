#include "hwa/transport.hpp"

#include <iostream>

namespace hwa {
namespace {

class UartUsbTransport final : public ITransport {
 public:
  const char* Name() const noexcept override { return "uart_usb"; }

  bool Open(const std::string& endpoint) override {
    endpoint_ = endpoint;
    opened_ = true;
    std::cout << "[INFO] [hwa:uart_usb] opened endpoint=" << endpoint_ << " (V2 stub)\n";
    return true;
  }

  void Close() override { opened_ = false; }

  bool SendFrame(const McuFrame& frame) override {
    if (!opened_) {
      return false;
    }
    (void)frame;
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

std::unique_ptr<ITransport> CreateUartUsbTransport() {
  return std::make_unique<UartUsbTransport>();
}

}  // namespace hwa
