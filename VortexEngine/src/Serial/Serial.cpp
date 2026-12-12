#include "Serial.h"

#include "../Serial/ByteStream.h"
#include "../Time/TimeControl.h"
#include "../Time/Timings.h"
#include "../Log/Log.h"

#include "../VortexEngine.h"

#include <stdarg.h>
#include <stdio.h>

#ifdef VORTEX_LIB
#include "VortexLib.h"
#endif

static bool s_serialConnected = false;
static uint32_t s_lastCheck = 0;

// init serial
bool SerialComs_init()
{
  // Try connecting serial ?
  //checkSerial();
  return true;
}

void SerialComs_cleanup()
{
}

bool SerialComs_isConnected()
{
#ifdef VORTEX_LIB
  // if the real connection is lost then reset the cached connected state so
  // that the connection can be detected again the next time it comes back.
  // virtual serial devices rely on this so they can re-greet the editor when
  // a new client plugs in.
  if (!SerialComs_isConnectedReal()) {
    s_serialConnected = false;
    return false;
  }
#endif
  return s_serialConnected;
}

bool SerialComs_isConnectedReal()
{
#ifdef VORTEX_LIB
  // under VORTEX_LIB the 'real' connection state is provided by the callbacks
  // so a virtual serial device can simulate a device being plugged/unplugged
  return Vortex::vcallbacks()->serialConnectedReal();
#else
  // implement device connection detection here
  return true;
#endif
}

// check for any serial connection or messages
bool SerialComs_checkSerial()
{
#if VORTEX_SLIM == 0
  if (SerialComs_isConnected()) {
    // already connected
    return true;
  }
  uint32_t now = Time_getCurtime();
  // don't check for serial too fast
  if (s_lastCheck && (now - s_lastCheck) < MAX_SERIAL_CHECK_INTERVAL) {
    // can't check yet too soon
    return false;
  }
  s_lastCheck = now;
#ifdef VORTEX_LIB
  if (!Vortex::vcallbacks()->serialCheck()) {
    return false;
  }
  Vortex::vcallbacks()->serialBegin(SERIAL_BAUD_RATE);
#else
  // This will check if the serial communication is open
  if (!Serial.available()) {
    // serial is not connected
    return false;
  }
  // Begin serial communications
  Serial.begin(SERIAL_BAUD_RATE);
#endif
#endif
  // serial is now connected
  s_serialConnected = true;
  return true;
}

void SerialComs_write(const char *msg, ...)
{
#if VORTEX_SLIM == 0
  if (!SerialComs_isConnected()) {
    return;
  }
  va_list list;
  va_start(list, msg);
  uint8_t buf[2048] = {0};
  int len = vsnprintf((char *)buf, sizeof(buf), msg, list);
#ifdef VORTEX_LIB
  Vortex::vcallbacks()->serialWrite(buf, len);
#else
  Serial.write(buf, len);
  Serial.flush();
#endif
  va_end(list);
#endif
}

void SerialComs_writeStream(ByteStream *byteStream)
{
#if VORTEX_SLIM == 0
  if (!SerialComs_isConnected()) {
    return;
  }
  ByteStream_recalcCRC(byteStream, false);
  uint32_t size = ByteStream_rawSize(byteStream);
#ifdef VORTEX_LIB
  Vortex::vcallbacks()->serialWrite((const uint8_t *)&size, sizeof(size));
  Vortex::vcallbacks()->serialWrite((const uint8_t *)ByteStream_rawData(byteStream), ByteStream_rawSize(byteStream));
#else
  Serial.write((const uint8_t *)&size, sizeof(size));
  Serial.write((const uint8_t *)ByteStream_rawData(byteStream), ByteStream_rawSize(byteStream));
  Serial.flush();
#endif
#endif
}

void SerialComs_read(ByteStream *byteStream)
{
#if VORTEX_SLIM == 0
  if (!SerialComs_isConnected()) {
    return;
  }
#ifdef VORTEX_LIB
  uint32_t amt = Vortex::vcallbacks()->serialAvail();
#else
  uint32_t amt = Serial.available();
#endif
  if (!amt) {
    return;
  }
  do {
    uint8_t byte = 0;
#ifdef VORTEX_LIB
    if (!Vortex::vcallbacks()->serialRead((char *)&byte, 1)) {
      return;
    }
#else
    byte = Serial.read();
#endif
    ByteStream_serialize8(byteStream, byte);
  } while (--amt > 0);
#endif
}

bool SerialComs_dataReady()
{
#if VORTEX_SLIM == 0
  if (!SerialComs_isConnected()) {
    return false;
  }
#ifdef VORTEX_LIB
  return (Vortex::vcallbacks()->serialAvail() > 0);
#else
  return (Serial.available() > 0);
#endif
#else
  return false;
#endif
}