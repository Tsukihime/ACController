#include "mqtt.h"

#if defined(ESP8266)
    #include <ESP8266WiFi.h>
#elif defined(ESP32)
    #include <WiFi.h>
#else
    #error "Unsupported platform! Please use ESP8266 or ESP32."
#endif

#include <PubSubClient.h>
#include "Config.h"

WiFiClient wifiClient;
PubSubClient client(wifiClient);

const String ac_commands_suffix = "commands/";
const String ac_state_suffix = "state/";

String mqttDomain;
String mqttLogin;
String mqttPassword;

std::function<void(String &command, String &argument)> acCommandCallback;

void MQTT::init(const char *domain, uint16_t port, const char *login, const char *password) {
    mqttDomain = domain;
    mqttLogin = login;
    mqttPassword = password;
    client.setServer(mqttDomain.c_str(), port);
    client.setCallback(messageArrived);
    acCommandCallback = nullptr;
}

void MQTT::publish(const char *topic, const char *value, bool retain) {
    Serial.println("MQTT: Publish: " + String(topic) + " => " + value);
    client.publish(topic, value, retain);
}

void MQTT::publish(const char* topic, const uint8_t* payload, unsigned int plength, bool retain) {
    Serial.println("MQTT: Publish binary data: " + String(topic));
    client.publish(topic, payload, plength, retain);
}

void MQTT::disconnect() {
    Serial.println("MQTT: Closing connection");
    client.disconnect();
}

String getMQTTErrorDescription(int state) {
    switch (state) {
        case -4: return "Connection timeout";
        case -3: return "Connection lost";
        case -2: return "Connect failed";
        case -1: return "Disconnected";
        case 0:  return "Connected";
        case 1:  return "Bad protocol";
        case 2:  return "Bad client ID";
        case 3:  return "Server unavailable";
        case 4:  return "Bad credentials";
        case 5:  return "Unauthorized";
        default: return "Unknown error (" + String(state) + ")";
    }
}

void MQTT::loop() {
    static unsigned long lastReconnectAttempt = 0;

    if (!client.connected() && (WiFi.status() == WL_CONNECTED)) {
        if (millis() - lastReconnectAttempt >= 5000) {
            Serial.println("MQTT: Attempting connection...");
            String mqttClientId = Config::getDeviceName() + "-" + Config::getDeviceId();
            if (client.connect(mqttClientId.c_str(), mqttLogin.c_str(), mqttPassword.c_str())) {
                Serial.println("MQTT: Connected!");
                onConnect();
            } else {
                Serial.println("MQTT: Connection failed: " + getMQTTErrorDescription(client.state()) + ", will try again later");
            }
            lastReconnectAttempt = millis();
        }
    }
    client.loop();
}

void MQTT::setACCommandCallback(std::function<void(String &command, String &argument)> callback) {
    acCommandCallback = callback;
}

void MQTT::sendACState(const String &name, const String &value) {
    String topic = Config::getMqttPrefix() + ac_state_suffix + name;
    client.publish(topic.c_str(), value.c_str());
}

void MQTT::messageArrived(char *p_topic, uint8_t *p_payload, unsigned int p_length) {
    char c_payload[p_length + 1]; // +1 for null terminated string
    memcpy(c_payload, p_payload, p_length);
    c_payload[p_length] = 0; // null terminator

    String payload = String(c_payload);
    String topic = String(p_topic);

    Serial.println("messageArrived:");
    Serial.println("  " + topic + " -> " + payload);

    int suffix_offset = topic.indexOf(ac_commands_suffix);

    if (suffix_offset != -1) {
        String command = topic.substring(suffix_offset + ac_commands_suffix.length());
        if (acCommandCallback != nullptr) {
            acCommandCallback(command, payload);
        }
    }
}

void MQTT::onConnect() {
    String topic = Config::getMqttPrefix() + ac_commands_suffix + "#";
    client.subscribe(topic.c_str());
    Serial.println("subscribe to topic: " + topic);
    sendMQTTDiscoveryConfig();
}

void MQTT::sendMQTTDiscoveryConfig() {
    String cmd_topic =  ac_commands_suffix;
    String state_topic = ac_state_suffix;
    String discovery_topic = "homeassistant/device/avex_aircon_" + Config::getDeviceId() + "/config";

    String discovery_message = 
R"({"device": {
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
            "power_command_topic": "~)"       + ac_commands_suffix + R"(power",
            "mode_command_topic": "~)"        + ac_commands_suffix + R"(mode",
            "mode_state_topic": "~)"          + ac_state_suffix    + R"(mode",
            "temperature_command_topic": "~)" + ac_commands_suffix + R"(temp",
            "temperature_state_topic": "~)"   + ac_state_suffix    + R"(temp",
            "fan_mode_command_topic": "~)"    + ac_commands_suffix + R"(fanspeed",
            "fan_mode_state_topic": "~)"      + ac_state_suffix    + R"(fanspeed",
            "swing_mode_command_topic": "~)"  + ac_commands_suffix + R"(swing",
            "swing_mode_state_topic": "~)"    + ac_state_suffix    + R"(swing",
            "current_temperature_topic": "~)" + ac_state_suffix    + R"(current_temp",
            "min_temp": 16, "max_temp": 32, "temp_step": 1, "retain": false
        },
        "sensor_temp": {
            "~": ")" + Config::getMqttPrefix() + R"(",
            "platform": "sensor",
            "unique_id": "HVAC_temp_)" + Config::getDeviceId() + R"(",
            "name": "Temperature",
            "state_topic": "~)" + ac_state_suffix + R"(current_temp",
            "unit_of_measurement": "°C",
            "device_class": "temperature",
            "expire_after": 600,
            "value_template": "{{ value | round(1) }}"
        }
    }
})";
    client.publish(discovery_topic.c_str(), discovery_message.c_str(), true);
}
