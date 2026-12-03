#include <Arduino.h>
#include <ArduinoOTA.h>
#include <PubSubClient.h>
#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include <IRsend.h>
#include <Ticker.h>
#include <OneWire.h>
#include <DallasTemperature.h>

#include "AvexAC.h"
#include "Config.h"

#include <ApSettingsManager.h>
#include <MqttConnectionManager.h>

ApSettingsManager apManager;
MqttConnectionManager mqtt;

const uint8_t IRReceiverPin = 3;
const uint8_t IRTransmitterPin = 4;
const uint8_t OneWirePin = 0;

AvexAC ac(IRReceiverPin, IRTransmitterPin);

Ticker ticker;

OneWire oneWire(OneWirePin);
DallasTemperature sensors(&oneWire);
DeviceAddress thermometerAddress;

void initSensor() {
    sensors.begin();
    sensors.setWaitForConversion(false);
    if (sensors.getAddress(thermometerAddress, 0)) {
        if (sensors.getResolution() != 12) {
            sensors.setResolution(thermometerAddress, 12);
        }
    } else {
        Serial.println("Unable to find address for Device 0 [ds18b20]");
    }
}

void requestTemp() {
    sensors.requestTemperatures();
}

float getCurrentTemp() {
    float temp = sensors.getTempC(thermometerAddress);
    bool correctTemp = (temp >= -55 && temp <= 125);
    if (!correctTemp) {
        Serial.println("ERROR: Failed to read from ds18b20 sensor!");
        initSensor();
        return 0;
    }
    return temp;
}

void updateState() {
    static uint16_t interval = 0;
    switch (interval) {
        case 0: requestTemp();
                break;

        case 1: ac.setCurrentTemp(getCurrentTemp());
                ac.sendStateMQTT();
                break;

        default :;
    }
    if(++interval >= 60 * 5) interval = 0;
}

extern const uint8_t webpage_start[] asm("_binary_webpage_index_html_gz_start");
extern const uint8_t webpage_end[]   asm("_binary_webpage_index_html_gz_end");

extern String hvacModeToStr(uint8_t mode);
extern String fanModeToStr(uint8_t mode);

String getACStateJSON() {
    JsonDocument doc;

    doc["power"]        = ac.getPower() ? "on" : "off";
    doc["mode"]         = hvacModeToStr(ac.getMode());
    doc["target_temp"]  = ac.getTemperature();
    doc["current_temp"] = ac.getCurrentTemp();
    doc["fan_mode"]     = fanModeToStr(ac.getFanMode());
    doc["swing"]        = ac.getSwing() ? "on" : "off";

    String jsonResponse;
    serializeJson(doc, jsonResponse);
    return jsonResponse;
}

void setupACWebpage() {
    apManager.server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
        size_t datalen = webpage_end - webpage_start;
        AsyncWebServerResponse *response = request->beginResponse(200, "text/html; charset=utf-8", webpage_start, datalen);
        response->addHeader("Content-Encoding", "gzip");
        request->send(response);
    });

    apManager.server.on("/accontrol", HTTP_GET, [](AsyncWebServerRequest *request) {
        request->send(200, "application/json", getACStateJSON());
    });

    apManager.server.on("/accontrol", HTTP_POST, [](AsyncWebServerRequest *request) {
        const char* params[] = {"mode", "temp", "fanspeed", "swing"};
        bool hasChanges = false;

        for (const char* pName : params) {
            if (request->hasParam(pName, true)) {
                String command = String(pName);
                String argument = request->getParam(pName, true)->value();

                ac.handleCommand(command, argument);
                hasChanges = true;
            }
        }

        request->send(200, "application/json", getACStateJSON());
    });
}

static void publishDiscovery() {
    String json = R"({"device": {
        "identifiers": ")" + Config::getDeviceId() + R"(",
        "name": "AC Controller",
        "manufacturer": "Tsukihime",
        "model": "ESP32 AC Controller",
        "sw_version": "0.1"
    },
    "origin": {
        "name": "ESP32 AC Controller",
        "sw_version": "0.9",
        "support_url": "https://github.com/Tsukihime/ACController"
    },
    "cmps": {
        "climate_ac": {
            "~": ")" + Config::getMqttPrefix() + R"(",
            "platform": "climate",
            "unique_id": "CH-AC07CHVITA-0417-P4-S0051_)" + Config::getDeviceId() + R"(",
            "icon": "mdi:air-conditioner",
            "name": "AVEX AC-07CH Vita",
            "modes": ["off", "auto", "cool", "heat", "dry", "fan_only"],
            "fan_modes": ["auto", "low", "medium", "high"],
            "swing_modes": ["on", "off"],
            "power_command_topic": "~commands/power",
            "mode_command_topic": "~commands/mode",
            "mode_state_topic": "~state/mode",
            "temperature_command_topic": "~commands/temp",
            "temperature_state_topic": "~state/temp",
            "fan_mode_command_topic": "~commands/fanspeed",
            "fan_mode_state_topic": "~state/fanspeed",
            "swing_mode_command_topic": "~commands/swing",
            "swing_mode_state_topic": "~state/swing",
            "current_temperature_topic": "~state/current_temp",
            "min_temp": 16, "max_temp": 32, "temp_step": 1, "retain": false
        },
        "sensor_temp": {
            "~": ")" + Config::getMqttPrefix() + R"(",
            "platform": "sensor",
            "unique_id": "HVAC_temp_)" + Config::getDeviceId() + R"(",
            "name": "Temperature",
            "state_topic": "~state/current_temp",
            "unit_of_measurement": "°C",
            "device_class": "temperature",
            "expire_after": 600,
            "value_template": "{{ value | round(1) }}"
        }
    }
})";

    String topic = "homeassistant/device/avex_aircon_" + Config::getDeviceId() + "/config";
    mqtt.publish(topic.c_str(), json.c_str(), true);
}

void onMessageArrived(const char *p_topic, const uint8_t *p_payload, unsigned int p_length) {
    char c_payload[p_length + 1]; // +1 for null terminated string
    memcpy(c_payload, p_payload, p_length);
    c_payload[p_length] = 0; // null terminator

    String payload = String(c_payload);
    String topic = String(p_topic);

    Serial.println("messageArrived:");
    Serial.println("  " + topic + " -> " + payload);
    
    String ac_commands_suffix = "commands/";
    int suffix_offset = topic.indexOf(ac_commands_suffix);

    if (suffix_offset != -1) {
        String command = topic.substring(suffix_offset + ac_commands_suffix.length());
        ac.handleCommand(command, payload);
    }
}

void setup() {
    Serial.begin(115200);
    Serial.println();

    String customParameters = R"([{
        "title": "Настройки MQTT",
        "rows": [
            {"name": "mqttServer", "type": "text", "title": "Сервер:", "value": "192.168.0.1"},
            {"name": "mqttPort", "type": "number", "title": "Порт:", "value": "1883"},
            {"name": "mqttLogin", "type": "text", "title": "Логин:", "value": ""},
            {"name": "mqttPassword", "type": "password", "title": "Пароль:", "value": ""}
        ]
    }])";

    apManager.begin(Config::getDeviceName());
    apManager.setCustomParameters(customParameters);

    setupACWebpage();

    String mqttClientId = Config::getDeviceName() + "-" + Config::getDeviceId();
    mqtt.begin(
        apManager.getParameter("mqttServer").c_str(), 
        apManager.getParameter("mqttPort").toInt(),
        mqttClientId.c_str(),
        apManager.getParameter("mqttLogin").c_str(), 
        apManager.getParameter("mqttPassword").c_str()
    );
    mqtt.onConnect(publishDiscovery);

    String topic = Config::getMqttPrefix() + "commands/#";
    mqtt.subscribe(topic.c_str(), [](const char* topic, const uint8_t* payload, unsigned int length) {
        onMessageArrived(topic, payload, length);
    });

    ArduinoOTA.setHostname(Config::getDeviceName().c_str());
    ArduinoOTA.begin();

    initSensor();
    ticker.attach(1, updateState);
}

void loop() {
    apManager.handle();
    ArduinoOTA.handle();
    mqtt.loop();
    ac.loop();
}
