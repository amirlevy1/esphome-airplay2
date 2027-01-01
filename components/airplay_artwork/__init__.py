"""Cover art sent by the AirPlay client, as an image that LVGL can show."""

import esphome.codegen as cg
from esphome.components import runtime_image
from esphome.components.image import CONF_TRANSPARENCY, add_metadata
import esphome.config_validation as cv
from esphome.const import CONF_BRIGHTNESS, CONF_FORMAT, CONF_ID, CONF_RESIZE, CONF_TYPE

AUTO_LOAD = ["image", "runtime_image"]
DEPENDENCIES = ["airplay_receiver", "display"]

airplay_artwork_ns = cg.esphome_ns.namespace("airplay_artwork")
AirPlayArtwork = airplay_artwork_ns.class_(
    "AirPlayArtwork", cg.Component, runtime_image.RuntimeImage
)


def _fixed(config):
    """Phones send JPEG; the pixels are always RGB565."""
    config = dict(config)
    config[CONF_FORMAT] = "JPEG"
    config[CONF_TYPE] = "RGB565"
    config[CONF_TRANSPARENCY] = "OPAQUE"
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(AirPlayArtwork),
            cv.Required(CONF_RESIZE): cv.dimensions,
            # Darkens the picture so that text on top stays readable.
            cv.Optional(CONF_BRIGHTNESS, default="100%"): cv.percentage,
        }
    ).extend(cv.COMPONENT_SCHEMA),
    _fixed,
)


async def to_code(config):
    settings = await runtime_image.process_runtime_image_config(config)
    add_metadata(
        config[CONF_ID],
        settings.width,
        settings.height,
        config[CONF_TYPE],
        config[CONF_TRANSPARENCY],
    )
    var = cg.new_Pvariable(
        config[CONF_ID],
        settings.width,
        settings.height,
        settings.image_type_enum,
        settings.transparent,
        int(config[CONF_BRIGHTNESS] * 256),
    )
    await cg.register_component(var, config)
