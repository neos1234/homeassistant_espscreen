"""Filmix panel plugin for Tessera. All Filmix traffic stays on the ESP32 panel."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import smart_display
from esphome.const import CONF_ID
from esphome.coroutine import CoroPriority, coroutine_with_priority

DEPENDENCIES = ["smart_display"]
filmix_ns = cg.esphome_ns.namespace("filmix_plugin")
FilmixPlugin = filmix_ns.class_("FilmixPlugin", cg.Component)

CONFIG_SCHEMA = cv.Schema({cv.GenerateID(): cv.declare_id(FilmixPlugin)}).extend(cv.COMPONENT_SCHEMA)

@coroutine_with_priority(CoroPriority.LATE)
async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await smart_display.register_plugin(var, __file__)
