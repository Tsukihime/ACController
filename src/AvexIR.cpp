#include "AvexIR.h"
#include <IRutils.h>

#include "MQTT.h"

AvexIR::AvexIR(uint8_t IRReceiverPin, uint8_t IRTransmitterPin) 
    : irsend(IRTransmitterPin, false, false)
    , irrecv(IRReceiverPin, 256)
{
    irrecv.enableIRIn();
    irrecv.setTolerance(35);
    irsend.begin();
    this->IRTransmitterPin = IRTransmitterPin;
    pinMode(IRTransmitterPin, INPUT);
    digitalWrite(IRTransmitterPin, LOW);
}

void AvexIR::setStateCallback(StateCallback callback) {
    stateCallback = callback;
}

void AvexIR::setState(boolean poweron, uint8_t mode, uint8_t temperature, uint8_t fan_mode, boolean swing) {
    auto pow = poweron ? HVACPower::On : HVACPower::Off;
    auto temp = (temperature - 16u) & 0b000111111u;
    auto sw = swing ? HVACSwing::On : HVACSwing::Off;

    const uint8_t message_size = 12;
    uint8_t message_bytes[message_size];

    message_bytes[0] = 0x00;
    message_bytes[2] = 0x00;
    message_bytes[4] = 0x40;
    message_bytes[6] = static_cast<uint8_t>(sw | fan_mode) | pow; // uint8_t | uint8_t = int - sad but true
    message_bytes[8] = mode | temp;
    message_bytes[10] = 0xd5;

    for (int i = 0; i < message_size; i += 2) { // odd byte = inverted even
        message_bytes[i + 1] = ~message_bytes[i];
    }

    irsend.begin();
    irsend.sendGeneric(HdrMark, HdrSpace,
                       OneMark, OneSpace,
                       ZeroMark, ZeroSpace,
                       OneMark, 0,
                       message_bytes, message_size,
                       38, false,
                       0, 50
    );
    irsend.space(EndSpace);
    irsend.mark(EndMark);
    digitalWrite(IRTransmitterPin, LOW);
}

String resultToMQTTString(const decode_results *const results) {
    String output = "";
    // Reserve some space for the string to reduce heap fragmentation.
    output.reserve(1536);  // 1.5KB should cover most cases.
    // Dump bytes
    for (uint16_t i = 1; i < results->rawlen; i++) {
        uint32_t usecs;

        for (usecs = results->rawbuf[i] * kRawTick; usecs > UINT16_MAX;
             usecs -= UINT16_MAX) {
            output += uint64ToString(UINT16_MAX);
            output += F(", 0, ");
        }

        output += uint64ToString(usecs, 10);
        if (i < results->rawlen - 1)
            output += F(", ");            // ',' not needed on the last one
    }
    return output;
}

bool AvexIR::decodeHVACMessage(const decode_results *results, uint8_t message_bytes[12]) {
    if (results->rawlen < 100) return false;

    // rawbuf[0] contains garbage, real signal starts at index 1
    uint16_t offset = 1;

    // Check header
    if (!irrecv.matchMark(results->rawbuf[offset++], HdrMark) ||
        !irrecv.matchSpace(results->rawbuf[offset++], HdrSpace)) {
        return false;
    }

    const uint8_t message_size = 12;

    // Decode 12 bytes
    for (uint8_t b = 0; b < message_size; ++b) {
        uint8_t byte = 0;

        for (uint8_t i = 0; i < 8; ++i) {
            // Every bit starts with a Mark
            if (!irrecv.matchMark(results->rawbuf[offset++], OneMark)) {
                return false;
            }

            // Read Space to determine bit value (MSB first)
            uint16_t space = results->rawbuf[offset++];

            if (irrecv.matchSpace(space, OneSpace)) {
                byte |= (1u << i);
            } else if (!irrecv.matchSpace(space, ZeroSpace)) {
                return false;  // Neither OneSpace nor ZeroSpace
            }
            // Zero bit - do nothing (already 0 in byte)
        }
        message_bytes[b] = byte;
    }

    // Verify inverse bytes (odd bytes should be ~even bytes)
    for (uint8_t i = 0; i < message_size; i += 2) {
        if (message_bytes[i + 1] != (uint8_t)~message_bytes[i]) {
            return false;
        }
    }

    return true;
}

void AvexIR::loop() {
    decode_results results = {};

    if (irrecv.decode(&results)) {
        uint8_t message_bytes[12] = {0};

        Serial.println("IR received:");
        Serial.print("  Size: ");
        Serial.println(results.rawlen);

        if (decodeHVACMessage(&results, message_bytes)) {
            Serial.println("  Protocol: CHIGO ZH/JT-03 (decoded successfully)");

            if (stateCallback) {
                boolean power = (message_bytes[6] & HVACPower::On) != 0;
                uint8_t temp_raw = message_bytes[8] & 0b00011111;
                uint8_t temp = temp_raw + 16;
                uint8_t mode = message_bytes[8] & 0b11100000;
                uint8_t fan = message_bytes[6] & 0b01100000;
                boolean swing = (message_bytes[6] & HVACSwing::On) != 0;

                stateCallback(power, mode, temp, fan, swing);
            }
        } else {
            Serial.println("  Unknown or corrupted IR signal");
            String output = resultToMQTTString(&results);
            Serial.println("  Raw: " + output);
        }

        irrecv.resume(); // Receive the next value
    }
}
