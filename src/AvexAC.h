#ifndef AVEX_AC_H
#define AVEX_AC_H

#include "AvexIR.h"

class AvexAC {
private:
    boolean swing;
    boolean power;
    uint8_t mode;
    uint8_t fan_mode;
    uint8_t temperature;
    float current_temp;

    AvexIR ir;
   
    void sync();

public:
    AvexAC(uint8_t IRReceiverPin, uint8_t IRTransmitterPin);
    void setPower(boolean isOn);
    boolean getPower();
    void setMode(uint8_t mode);
    uint8_t getMode();
    void setFanMode(uint8_t fan_mode);
    uint8_t getFanMode();
    void setSwing(boolean isOn);
    boolean getSwing();
    void setTemperature(uint8_t temperature);
    uint8_t getTemperature();
    void setCurrentTemp(float temperature);
    float getCurrentTemp(); 
    void handleCommand(String &command, String &argument);
    void sendStateIR();
    void sendStateMQTT();

    void loop();
};


#endif //AVEX_AC_H
