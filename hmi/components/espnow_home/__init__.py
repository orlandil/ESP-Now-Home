# ESP-NOW Home — componente ESPHome per l'HMI: si collega al WebSocket dell'ESP rete.
#
# espnow_home:
#   id: enh
#   host: esp-now-home.local    # ESP rete: nome .local (cercato con mDNS a ogni ricollegamento) oppure un IP
#   pin: !secret espnow_home_pin
#   relay: switch_internal_relay_1   # (opz.) relè del pannello, abbinabile come dispositivo ESP-NOW Home
#                                    #  ("" = nessuno: per esempio se il relè comanda la caldaia)
#   on_change:                  # stato, elenco dispositivi o abbinamento cambiati (al massimo una volta per loop)
#     - lambda: 'hmi_slots::enh_sync(id(enh));'
#   on_ring:                    # suonano al campanello: url = foto della telecamera ("" se non raggiungibile),
#     - logger.log: ...         #  name = nome del dispositivo
#   on_ring_end:                # ha risposto un'altra postazione (pagina, altro pannello): name = campanello,
#     - logger.log: ...         #  by = chi ha risposto ("" se non si sa). id(enh)->ring_ack() = risponde questo
#   microphone: enh_mic         # (opz.) microfono e altoparlante per rispondere al campanello dal pannello:
#   speaker: enh_spk            #  vedi pages/espnow_home_audio.yaml (collegamenti e pulsanti)
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import microphone, speaker, switch
from esphome.const import CONF_ID, CONF_PORT, CONF_TRIGGER_ID

AUTO_LOAD = ["json", "mdns", "switch"]  # mdns: per trovare esp-now-home.local; switch: anche senza relè
DEPENDENCIES = ["wifi"]

CONF_HOST = "host"
CONF_PIN = "pin"
CONF_RELAY = "relay"
CONF_ON_CHANGE = "on_change"
CONF_ON_RING = "on_ring"
CONF_ON_RING_END = "on_ring_end"
CONF_MICROPHONE = "microphone"
CONF_SPEAKER = "speaker"

espnow_home_ns = cg.esphome_ns.namespace("espnow_home")
EspNowHome = espnow_home_ns.class_("EspNowHome", cg.Component)
ChangeTrigger = espnow_home_ns.class_("ChangeTrigger", automation.Trigger.template())
RingTrigger = espnow_home_ns.class_(
    "RingTrigger", automation.Trigger.template(cg.std_string, cg.std_string)
)
RingEndTrigger = espnow_home_ns.class_(
    "RingEndTrigger", automation.Trigger.template(cg.std_string, cg.std_string)
)

def relay_or_none(value):
    """Id di uno switch, oppure "" / none = nessun relè esposto."""
    if value is None or str(value).strip().lower() in ("", "none"):
        return ""
    return cv.use_id(switch.Switch)(value)


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(EspNowHome),
        cv.Required(CONF_HOST): cv.string,
        cv.Optional(CONF_PORT, default=80): cv.port,
        cv.Required(CONF_PIN): cv.All(cv.string, cv.Length(min=4, max=8)),  # anche se scritto senza virgolette
        cv.Optional(CONF_RELAY, default=""): relay_or_none,
        cv.Optional(CONF_ON_CHANGE): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(ChangeTrigger)}
        ),
        cv.Optional(CONF_ON_RING): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(RingTrigger)}
        ),
        cv.Optional(CONF_ON_RING_END): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(RingEndTrigger)}
        ),
        # audio del campanello: PCM 16 bit mono 16 kHz, lo stesso formato dei frame binari dell'ESP rete
        cv.Optional(CONF_MICROPHONE): microphone.microphone_source_schema(16, 16, 1, 1),
        cv.Optional(CONF_SPEAKER): cv.use_id(speaker.Speaker),
    }
).extend(cv.COMPONENT_SCHEMA)


def _final_validate(config):
    if CONF_MICROPHONE in config:
        microphone.final_validate_microphone_source_schema("espnow_home", sample_rate=16000)(
            config[CONF_MICROPHONE]
        )
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add_define("USE_ESPNOW_HOME")
    cg.add(var.set_host(config[CONF_HOST]))
    cg.add(var.set_port(config[CONF_PORT]))
    cg.add(var.set_pin(config[CONF_PIN]))
    if config[CONF_RELAY]:
        sw = await cg.get_variable(config[CONF_RELAY])
        cg.add(var.set_relay(sw))
    if CONF_MICROPHONE in config:
        cg.add_define("USE_ESPNOW_HOME_MIC")
        mic = await microphone.microphone_source_to_code(config[CONF_MICROPHONE])
        cg.add(var.set_microphone(mic))
    if CONF_SPEAKER in config:
        cg.add_define("USE_ESPNOW_HOME_SPEAKER")
        spk = await cg.get_variable(config[CONF_SPEAKER])
        cg.add(var.set_speaker(spk))
    for conf in config.get(CONF_ON_CHANGE, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(trigger, [], conf)
    for conf in config.get(CONF_ON_RING, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(
            trigger, [(cg.std_string, "url"), (cg.std_string, "name")], conf
        )
    for conf in config.get(CONF_ON_RING_END, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(
            trigger, [(cg.std_string, "name"), (cg.std_string, "by")], conf
        )
