#include "halow_component.h"
#ifdef USE_HALOW

#include "esphome/core/gpio_pin.h"
#include "esphome/core/log.h"
#include "esphome/components/network/util.h"

#include <esp_event.h>
#include <cstring>

extern "C" {
#include <mmhalow.h>
}

namespace esphome::halow {

ESPHOME_LOG_TAG(TAG, "halow");

HalowComponent *global_halow_component = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

HalowComponent::HalowComponent(const char *ssid, const char *password) : ssid_(ssid), password_(password) {
  global_halow_component = this;
}

void HalowComponent::setup() {
  // With power save off the driver does not drive WAKE, and a floating WAKE lets the chip sleep
  setup_output_pin(this->wake_pin_, true);

  if (!this->setup_check(mmhalow_init(nullptr) == ESP_OK, LOG_STR("Radio did not start")))
    return;
  this->netif_ = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");

  auto ip_event = [](void *arg, esp_event_base_t, int32_t event_id, void *event_data) {
    const bool got_ip = event_id == IP_EVENT_STA_GOT_IP;
    if (!got_ip && event_id != IP_EVENT_STA_LOST_IP)
      return;
    if (got_ip) {
      ESP_LOGD(TAG, "Got IP " IPSTR, IP2STR(&static_cast<ip_event_got_ip_t *>(event_data)->ip_info.ip));
    } else {
      ESP_LOGD(TAG, "Lost IP");
    }
    static_cast<HalowComponent *>(arg)->got_ip_.store(got_ip, std::memory_order_release);
  };
  if (!this->setup_check(esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, ip_event, this) == ESP_OK,
                         LOG_STR("Event handler register failed")))
    return;

  // Static: the structure is too large for the stack, and the driver copies it
  static mmhalow_wifi_config_t conf;
  conf.sta = MMWLAN_STA_ARGS_INIT;
  const size_t ssid_len = strlen(this->ssid_);
  memcpy(conf.sta.ssid, this->ssid_, ssid_len);
  conf.sta.ssid_len = ssid_len;
  if (this->password_[0] != '\0') {
    conf.sta.security_type = MMWLAN_SAE;
    const size_t password_len = strlen(this->password_);
    memcpy(conf.sta.passphrase, this->password_, password_len);
    conf.sta.passphrase_len = password_len;
  }
  mmhalow_set_config(WIFI_IF_STA, &conf);

  // The driver keeps trying to connect, and reconnects by itself
  auto sta_status = [](enum mmwlan_sta_state state) {
    ESP_LOGD(TAG, "Station %s",
             state == MMWLAN_STA_CONNECTED    ? LOG_STR_LITERAL("connected")
             : state == MMWLAN_STA_CONNECTING ? LOG_STR_LITERAL("connecting")
                                              : LOG_STR_LITERAL("disabled"));
  };
  this->setup_check(mmhalow_connect(sta_status) == ESP_OK, LOG_STR("Connect request failed"));
}

void HalowComponent::dump_config() {
  struct mmwlan_version version{};
  mmwlan_get_version(&version);
  uint8_t mac[6]{};
  mmwlan_get_mac_addr(mac);
  ESP_LOGCONFIG(TAG,
                "HaLow:\n"
                "  SSID: '%s'\n"
                "  Connected: %s\n"
                "  Signal strength: %" PRId32 " dBm\n"
                "  MAC Address: %02X:%02X:%02X:%02X:%02X:%02X\n"
                "  Chip ID: 0x%04" PRIX32 "\n"
                "  Firmware Version: %s\n"
                "  Driver Version: %s",
                this->ssid_, YESNO(this->is_connected()), mmwlan_get_rssi(), mac[0], mac[1], mac[2], mac[3], mac[4],
                mac[5], version.morse_chip_id, version.morse_fw_version, version.morselib_version);
  LOG_PIN("  WAKE Pin: ", this->wake_pin_);
  for (auto &ip : this->get_ip_addresses()) {
    if (ip.is_set()) {
      char buf[network::IP_ADDRESS_BUFFER_SIZE];
      ESP_LOGCONFIG(TAG, "  IP Address: %s", ip.str_to(buf));
    }
  }
}

network::IPAddresses HalowComponent::get_ip_addresses() {
  network::IPAddresses addresses;
  esp_netif_ip_info_t ip;
  if (this->is_connected() && esp_netif_get_ip_info(this->netif_, &ip) == ESP_OK) {
    addresses[0] = network::IPAddress(&ip.ip);
#if USE_NETWORK_IPV6
    network::fill_ip6_addresses(this->netif_, addresses);
#endif
  }
  return addresses;
}

}  // namespace esphome::halow

#endif  // USE_HALOW
