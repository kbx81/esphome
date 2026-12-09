#pragma once
#include "esphome/core/defines.h"
#ifdef USE_HALOW

#include "esphome/core/component.h"
#include "esphome/core/gpio.h"
#include "esphome/components/network/ip_address.h"

#include <esp_netif.h>

#include <atomic>

namespace esphome::halow {

class HalowComponent final : public Component {
 public:
  HalowComponent(const char *ssid, const char *password);
  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::WIFI; }

  void set_use_address(const char *use_address) { this->use_address_ = use_address; }
  void set_wake_pin(InternalGPIOPin *wake_pin) { this->wake_pin_ = wake_pin; }

  bool is_connected() const { return this->got_ip_.load(std::memory_order_acquire); }
  const char *get_use_address() const { return this->use_address_; }
  network::IPAddresses get_ip_addresses();

 protected:
  const char *ssid_;
  const char *password_;
  const char *use_address_{""};
  InternalGPIOPin *wake_pin_{nullptr};
  esp_netif_t *netif_{nullptr};
  // Written by the event task
  std::atomic<bool> got_ip_{false};
};

extern HalowComponent *global_halow_component;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

}  // namespace esphome::halow

#endif  // USE_HALOW
