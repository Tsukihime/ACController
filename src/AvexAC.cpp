#include "AvexAC.h"
#include "Config.h"
#include <MqttConnectionManager.h>

extern MqttConnectionManager mqtt;

AvexAC::AvexAC(uint8_t IRReceiverPin, uint8_t IRTransmitterPin)
    : ir(IRReceiverPin, IRTransmitterPin)
    , swing(true)
    , power(false)
    , mode(HVACMode::Automatic)
    , fan_mode(HVACFanMode::Automatic)
    , temperature(25)
    , current_temp(0)
{
    ir.setStateCallback([this](boolean p, uint8_t m, uint8_t t, uint8_t f, boolean s) {
        this->power = p;
        this->mode = m;
        this->temperature = t;
        this->fan_mode = f;
        this->swing = s;
        this->sendStateMQTT();   
    });
}

void AvexAC::setMode(uint8_t mode) {
    this->mode = mode;
    sync();
}

uint8_t AvexAC::getMode() {
    return mode;
}

void AvexAC::setFanMode(uint8_t mode) {
    fan_mode = mode;
    sync();
}

uint8_t AvexAC::getFanMode() {
    return fan_mode;
}

void AvexAC::setSwing(boolean isOn) {
    swing = isOn;
    sync();
}

boolean AvexAC::getSwing() {
    return swing;
}

void AvexAC::setPower(boolean isOn) {
    power = isOn;
    sync();
}

boolean AvexAC::getPower() {
    return power;
}

void AvexAC::setTemperature(uint8_t temp) {
    if (temp < 16) { temp = 16; }
    if (temp > 32) { temp = 32; }
    temperature = temp;
    sync();
}

uint8_t AvexAC::getTemperature() {
    return temperature;
}

void AvexAC::sync() {
    sendStateIR();
    sendStateMQTT();
}

void AvexAC::sendStateIR() {
    ir.setState(power, mode, temperature, fan_mode, swing);
}

String hvacModeToStr(uint8_t mode) {
    switch (mode) {
        case HVACMode::Automatic :
            return "auto";
        case HVACMode::Cool :
            return "cool";
        case HVACMode::Heat:
            return "heat";
        case HVACMode::Dry :
            return "dry";
        case HVACMode::Fan_only :
            return "fan_only";
        default:
            return "off";
    }
}

String fanModeToStr(uint8_t mode) {
    switch (mode) {
        case HVACFanMode::Medium :
            return "medium";
        case HVACFanMode::Low:
            return "low";
        case HVACFanMode::High :
            return "high";
        case HVACFanMode::Automatic :
        default:
            return "auto";
    }
}

void AvexAC::setCurrentTemp(float temperature) {
    current_temp = temperature;
}

float AvexAC::getCurrentTemp() {
    return current_temp;
}

void sendACState(const String &name, const String &value) {
    String topic = Config::getMqttPrefix() + "state/" + name;
    mqtt.publish(topic.c_str(), value.c_str());
}

void AvexAC::sendStateMQTT() {
    String mode = power ? hvacModeToStr(this->mode) : "off";
    sendACState("mode", mode);

    String temp = String(temperature);
    sendACState("temp", temp);

    String fanspeed = fanModeToStr(fan_mode);
    sendACState("fanspeed", fanspeed);

    String s_swing = swing ? "on" : "off";
    sendACState("swing", s_swing);

    String s_temp = String(getCurrentTemp(), 1);
    sendACState("current_temp", s_temp);
}

void AvexAC::handleCommand(String &command, String &argument) {
    if (command.equals("power")) {
        /*if (argument.equals("OFF")) {
            setPower(false);
        } else if (argument.equals("ON")) {
            setPower(true);
        }*/
    }
    else if (command.equals("mode")) {
        power = true;
        if (argument.equals("off")) {
            setPower(false);
        } else if (argument.equals("auto")) {
            setMode(HVACMode::Automatic);
        } else if (argument.equals("cool")) {
            setMode(HVACMode::Cool);
        } else if (argument.equals("heat")) {
            setMode(HVACMode::Heat);
        } else if (argument.equals("dry")) {
            setMode(HVACMode::Dry);
        } else if (argument.equals("fan_only")) {
            setMode(HVACMode::Fan_only);
        }
    }
    else if (command.equals("temp")) {
        uint8_t temp = argument.toInt();
        setTemperature(temp);
    }
    else if (command.equals("fanspeed")) {
        if (argument.equals("auto")) {
            setFanMode(HVACFanMode::Automatic);
        } else if (argument.equals("low")) {
            setFanMode(HVACFanMode::Low);
        } else if (argument.equals("medium")) {
            setFanMode(HVACFanMode::Medium);
        } else if (argument.equals("high")) {
            setFanMode(HVACFanMode::High);
        }
    }
    else if (command.equals("swing")) {
        setSwing(argument.equals("on"));
    }
}

void AvexAC::loop() {
    ir.loop();
}
