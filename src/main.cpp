#include <Arduino.h>
#include <ArduinoOTA.h>
#include <PubSubClient.h>
#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include <IRsend.h>
#include <Ticker.h>
#include <OneWire.h>
#include <DallasTemperature.h>

#include "mqtt.h"
#include "AvexAC.h"
#include "Config.h"

#include <ApSettingsManager.h>

ApSettingsManager apManager;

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

    MQTT::init(
        apManager.getParameter("mqttServer").c_str(), 
        apManager.getParameter("mqttPort").toInt(), 
        apManager.getParameter("mqttLogin").c_str(), 
        apManager.getParameter("mqttPassword").c_str()
    );

    ArduinoOTA.setHostname(Config::getDeviceName().c_str());
    ArduinoOTA.begin();

    MQTT::setACCommandCallback([](String &command, String &argument) { ac.handleCommand(command, argument); });

    initSensor();
    ticker.attach(1, updateState);
}

void loop() {
    apManager.handle();
    ArduinoOTA.handle();
    MQTT::loop();
    ac.loop();
}
