from esphome import pins
import esphome.codegen as cg
from esphome.components.esp32 import (
    add_idf_component,
    add_idf_sdkconfig_option,
    idf_version,
)
from esphome.components.network import add_use_address, require_ipv4
import esphome.config_validation as cv
from esphome.const import (
    CONF_CLK_PIN,
    CONF_CS_PIN,
    CONF_ID,
    CONF_IRQ_PIN,
    CONF_MISO_PIN,
    CONF_MOSI_PIN,
    CONF_PASSWORD,
    CONF_RESET_PIN,
    CONF_SSID,
    CONF_USE_ADDRESS,
)
from esphome.core import CORE, coroutine_with_priority
from esphome.coroutine import CoroPriority
from esphome.types import ConfigType

# Static so `api:` finds network before its dependency check
AUTO_LOAD = ["network"]
CODEOWNERS = ["@kbx81"]
# The driver creates its interface under the Wi-Fi station's name
CONFLICTS_WITH = ["captive_portal", "ethernet", "modem", "wifi"]
DEPENDENCIES = ["esp32"]
DOMAIN = "halow"

CONF_BCF_FILE = "bcf_file"
CONF_CHIP = "chip"
CONF_COUNTRY = "country"
CONF_WAKE_PIN = "wake_pin"

CHIPS = {
    "MM6108": "CONFIG_MM_CHIP_MM6108",
    "MM8108": "CONFIG_MM_CHIP_MM8108",
}

halow_ns = cg.esphome_ns.namespace("halow")
HalowComponent = halow_ns.class_("HalowComponent", cg.Component)


def _default_use_address(config: ConfigType) -> ConfigType:
    config.setdefault(CONF_USE_ADDRESS, f"{CORE.name}.local")
    return config


def _validate_idf_version(config: ConfigType) -> ConfigType:
    if (version := idf_version()) >= cv.Version(6, 0, 0):
        raise cv.Invalid(
            f"The Morse Micro driver does not support ESP-IDF {version} yet; "
            "set 'version: 5.5.6' under 'esp32: framework:'"
        )
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(HalowComponent),
            cv.Required(CONF_CHIP): cv.one_of(*CHIPS, upper=True),
            # Board configuration file of the radio module, shipped with the driver
            cv.Required(CONF_BCF_FILE): cv.string_strict,
            cv.Required(CONF_COUNTRY): cv.All(
                cv.string_strict, cv.Upper, cv.Length(min=2, max=2)
            ),
            cv.Required(CONF_SSID): cv.ssid,
            # WPA3 with a password, an open network without one
            cv.Optional(CONF_PASSWORD): cv.sensitive(
                cv.All(cv.string_strict, cv.Length(min=8, max=63))
            ),
            cv.Required(CONF_CLK_PIN): pins.internal_gpio_output_pin_number,
            cv.Required(CONF_MOSI_PIN): pins.internal_gpio_output_pin_number,
            cv.Required(CONF_MISO_PIN): pins.internal_gpio_input_pin_number,
            cv.Required(CONF_CS_PIN): pins.internal_gpio_output_pin_number,
            cv.Required(CONF_IRQ_PIN): pins.internal_gpio_input_pin_number,
            cv.Required(CONF_RESET_PIN): pins.internal_gpio_output_pin_number,
            cv.Optional(CONF_WAKE_PIN): pins.internal_gpio_output_pin_schema,
            cv.Optional(CONF_USE_ADDRESS): cv.string_strict,
        }
    ).extend(cv.COMPONENT_SCHEMA),
    cv.only_on_esp32,
    _validate_idf_version,
    _default_use_address,
    require_ipv4(DOMAIN),
)


@coroutine_with_priority(CoroPriority.COMMUNICATION)
async def to_code(config: ConfigType) -> None:
    add_idf_component(
        name="morsemicro/halow",
        repo="https://github.com/MorseMicro/esp-halow.git",
        ref="102de1b",
        path="halow",
    )

    add_idf_sdkconfig_option(CHIPS[config[CONF_CHIP]], True)
    add_idf_sdkconfig_option("CONFIG_MM_BCF_FILE", config[CONF_BCF_FILE])
    add_idf_sdkconfig_option("CONFIG_HALOW_COUNTRY_CODE", config[CONF_COUNTRY])
    add_idf_sdkconfig_option("CONFIG_MBEDTLS_CMAC_C", True)
    add_idf_sdkconfig_option("CONFIG_MM_SPI_SCK", config[CONF_CLK_PIN])
    add_idf_sdkconfig_option("CONFIG_MM_SPI_MOSI", config[CONF_MOSI_PIN])
    add_idf_sdkconfig_option("CONFIG_MM_SPI_MISO", config[CONF_MISO_PIN])
    add_idf_sdkconfig_option("CONFIG_MM_SPI_CS", config[CONF_CS_PIN])
    add_idf_sdkconfig_option("CONFIG_MM_SPI_IRQ", config[CONF_IRQ_PIN])
    add_idf_sdkconfig_option("CONFIG_MM_RESET_N", config[CONF_RESET_PIN])
    # Power save is off, so the driver leaves WAKE alone and the component holds it high
    add_idf_sdkconfig_option("CONFIG_MM_WAKE", -1)
    add_idf_sdkconfig_option("CONFIG_MM_BUSY", -1)

    cg.add_define("USE_HALOW")

    var = cg.new_Pvariable(
        config[CONF_ID], config[CONF_SSID], config.get(CONF_PASSWORD, "")
    )
    add_use_address(var, config[CONF_USE_ADDRESS])
    await cg.add_pin(var.set_wake_pin, config.get(CONF_WAKE_PIN))
    await cg.register_component(var, config)
