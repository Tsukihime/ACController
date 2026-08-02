#ifndef AVEX_IR_H
#define AVEX_IR_H

/**
 * @brief IR Protocol for AVEX/CHIGO AC Remote Control
 * 
 * Message structure: 12 bytes total
 * - 6 data bytes at even indices: 0, 2, 4, 6, 8, 10
 * - 6 inverted bytes at odd indices: 1, 3, 5, 7, 9, 11 (bitwise NOT of preceding byte)
 * 
 * Data byte layout (even indices only):
 * 
 * | Index | Bits     | Field       | Description                                     |
 * |-------|----------|-------------|-------------------------------------------------|
 * | 0     | ...HHHHH | Timer       | 0 = timer OFF; 1-24 = delay in hours            |
 * | 2     | ....tH.L | Flags       | t=turbo(1=ON), H=hold(1=ON), L=lamp(0=ON,1=OFF) |
 * | 4     | 01000000 | Fixed       | Always 0x40                                     |
 * | 6     | .??????? | Control     | See bit breakdown below                         |
 * | 8     | MMMTTTTT | Mode+Temp   | M=mode(3 bits), T=temperature(5 bits)           |
 * | 10    | 11010101 | Fixed       | Always 0xD5                                     |
 * 
 * Byte 6 (Control) bit breakdown:
 *   Bit 1 (P): Power state
 *     0 = OFF, 1 = ON
 * 
 *   Bit 4-5 (SS): Swing/vane position
 *     0b01 (1) = Swing OFF
 *     0b10 (2) = Swing ON
 * 
 *   Bit 4 (A): Airflow
 *     0 = ON (swing), 1 = OFF (fixed) 
 * 
 *   Bit 6-5 (FF): Fan speed
 *     0b00 (0) = Auto
 *     0b01 (1) = Level 1 (Low)
 *     0b10 (2) = Level 2 (Medium)
 *     0b11 (3) = Level 3 (High)
 *   
 * 
 * Byte 8 (Mode+Temp) bit breakdown:
 *   Bits 4-0 (TTTTT): Temperature setting
 *     Raw value 0  → 16°C
 *     Raw value 1  → 17°C
 *     ...
 *     Raw value 16 → 32°C
 *     Formula: °C = raw_value + 16
 *     Valid range: 16-32°C (raw: 0-16)
 * 
 *   Bits 7-5 (MMM): Operating mode
 *     0b000 (0) = Auto
 *     0b001 (1) = Cool
 *     0b010 (2) = Dry
 *     0b011 (3) = Fan only
 *     0b100 (4) = Heat
 */

#include <IRrecv.h>
#include <IRsend.h>

const uint16_t TimeLag      = 5;
const uint16_t HdrMark      = 6136 - TimeLag;
const uint16_t HdrSpace     = 7392 - TimeLag;
const uint16_t OneMark      = 564  - TimeLag;
const uint16_t OneSpace     = 564  - TimeLag;
const uint16_t ZeroMark     = 564  - TimeLag;
const uint16_t ZeroSpace    = 1636 - TimeLag;
const uint16_t EndMark      = 564  - TimeLag;
const uint16_t EndSpace     = 7392 - TimeLag;

namespace HVACMode {         // MMM.....
    const uint8_t Automatic = {0b00000000};
    const uint8_t Cool      = {0b00100000};
    const uint8_t Dry       = {0b01000000};
    const uint8_t Fan_only  = {0b01100000};
    const uint8_t Heat      = {0b10000000};
}

namespace HVACFanMode {     // .FF.....
    const uint8_t Automatic = {0b00000000};
    const uint8_t Low       = {0b01100000};
    const uint8_t Medium    = {0b01000000};
    const uint8_t High      = {0b00100000};
}

namespace HVACSwing {   // ....SS..
    const uint8_t On  = {0b00000100};
    const uint8_t Off = {0b00001000};
}

namespace HVACPower {  // ......P.
    const uint8_t On  = {0b00000010};
    const uint8_t Off = {0b00000000};
}

class AvexIR {
private:
    IRsend irsend;
    IRrecv irrecv;
    
    uint8_t IRTransmitterPin;

    using StateCallback = std::function<void(boolean, uint8_t, uint8_t, uint8_t, boolean)>;
    StateCallback stateCallback = nullptr;

    bool decodeHVACMessage(const decode_results *results, uint8_t message_bytes[12]);
public:
    AvexIR(uint8_t IRReceiverPin, uint8_t IRTransmitterPin);
    void setStateCallback(StateCallback callback);
    void setState(boolean poweron = true,
                  uint8_t mode = HVACMode::Automatic,
                  uint8_t temperature = 20,
                  uint8_t fan_mode = HVACFanMode::Automatic,
                  boolean swing = true);
    void loop();
};

#endif //AVEX_IR_H
