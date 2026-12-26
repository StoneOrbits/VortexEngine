#include <math.h>

#include "LedStash.h"
#include "Leds.h"

#include "../Sensor/Accelerometer.h"
#include "../Time/TimeControl.h"
#include "../Modes/Modes.h"

#include "../VortexConfig.h"

#ifdef VORTEX_LIB
#include "../../VortexLib/VortexLib.h"
#endif

#ifdef VORTEX_EMBEDDED
#include <Arduino.h>
#include <driver/rmt_tx.h>
#define LED_PIN     GPIO_NUM_10
// the length of the led data pulses is counted in ticks of 25ns
#define LED_RMT_HZ  40000000
// the leds show the data once the line was quiet for 280us, wait at least this
// long (in microseconds, including the time to send) between updates
#define LED_MIN_UPDATE_US 400
#endif

// global brightness
uint8_t Leds::m_brightness = DEFAULT_BRIGHTNESS;
// array of led color values
RGBColor Leds::m_ledColors[LED_COUNT] = { RGB_OFF };
// the slice of the leds the hardware shows
uint8_t Leds::m_slice = 0;

#ifdef VORTEX_EMBEDDED
// the leds the hardware actually has, a slice of m_ledColors is copied here
#ifndef GROUP_SYNC_PHYSICAL_LEDS
#define GROUP_SYNC_PHYSICAL_LEDS LED_COUNT
#endif
static RGBColor s_physicalLeds[GROUP_SYNC_PHYSICAL_LEDS];

// the RMT peripheral generates the precise pulses that the WS2812B leds need
static rmt_channel_handle_t s_ledChannel = nullptr;
static rmt_encoder_handle_t s_ledEncoder = nullptr;

static bool initLedOutput()
{
  rmt_tx_channel_config_t channelConfig = {};
  channelConfig.gpio_num = LED_PIN;
  channelConfig.clk_src = RMT_CLK_SRC_DEFAULT;
  channelConfig.resolution_hz = LED_RMT_HZ;
  // use the memory of both transmit channels so all of the data fits at once,
  // otherwise it's refilled while sending and wireless interrupts could delay
  // that and make the leds flicker
  channelConfig.mem_block_symbols = SOC_RMT_MEM_WORDS_PER_CHANNEL * 2;
  channelConfig.trans_queue_depth = 1;
  if (rmt_new_tx_channel(&channelConfig, &s_ledChannel) != ESP_OK) {
    return false;
  }
  // each bit is a high pulse then a low pulse: { ticks, level, ticks, level }
  rmt_bytes_encoder_config_t encoderConfig = {};
  encoderConfig.bit0 = {{ 10, 1, 40, 0 }}; // 250ns high, 1000ns low
  encoderConfig.bit1 = {{ 35, 1, 15, 0 }}; // 875ns high, 375ns low
  encoderConfig.flags.msb_first = 1;
  if (rmt_new_bytes_encoder(&encoderConfig, &s_ledEncoder) != ESP_OK) {
    return false;
  }
  return rmt_enable(s_ledChannel) == ESP_OK;
}

// send the physical leds out to the hardware
static void showPhysicalLeds(uint8_t brightness)
{
  static uint32_t lastShow = 0;
  uint8_t data[GROUP_SYNC_PHYSICAL_LEDS * 3];
  for (uint8_t i = 0; i < GROUP_SYNC_PHYSICAL_LEDS; ++i) {
    const RGBColor &col = s_physicalLeds[i];
    data[(i * 3) + 0] = (col.red * (brightness + 1)) >> 8;
    data[(i * 3) + 1] = (col.green * (brightness + 1)) >> 8;
    data[(i * 3) + 2] = (col.blue * (brightness + 1)) >> 8;
  }
  const uint32_t elapsed = micros() - lastShow;
  if (elapsed < LED_MIN_UPDATE_US) {
    delayMicroseconds(LED_MIN_UPDATE_US - elapsed);
  }
  lastShow = micros();
  rmt_transmit_config_t transmitConfig = {};
  if (rmt_transmit(s_ledChannel, s_ledEncoder, data, sizeof(data), &transmitConfig) == ESP_OK) {
    // the data is read while sending so it must finish before returning, this
    // only takes about 60us for two leds
    rmt_tx_wait_all_done(s_ledChannel, -1);
  }
}
#endif

bool Leds::init()
{
#ifdef VORTEX_EMBEDDED
  if (!initLedOutput()) {
    return false;
  }
#endif
#ifdef VORTEX_LIB
  Vortex::vcallbacks()->ledsInit(m_ledColors, LED_COUNT);
#endif
  return true;
}

void Leds::cleanup()
{
  for (uint8_t i = 0; i < LED_COUNT; ++i) {
    m_ledColors[i].clear();
  }
}

void Leds::setIndex(LedPos target, RGBColor col)
{
  if (target >= LED_COUNT) {
    setAll(col);
    return;
  }
  led(target) = col;
}

void Leds::setRange(LedPos first, LedPos last, RGBColor col)
{
  for (LedPos pos = first; pos <= last; pos++) {
    setIndex(pos, col);
  }
}

void Leds::setAll(RGBColor col)
{
  setRange(LED_FIRST, LED_LAST, col);
}

void Leds::setPair(Pair pair, RGBColor col)
{
  // start from tip and go to top
  setRange(pairEven(pair), pairOdd(pair), col);
}

void Leds::setPairs(Pair first, Pair last, RGBColor col)
{
  // start from tip and go to top
  setRange(pairEven(first), pairOdd(last), col);
}

void Leds::setRangeEvens(Pair first, Pair last, RGBColor col)
{
  for (Pair pos = first; pos <= last; pos++) {
    setIndex(pairEven(pos), col);
  }
}

void Leds::setAllEvens(RGBColor col)
{
  for (Pair pos = PAIR_FIRST; pos <= PAIR_LAST; pos++) {
    setIndex(pairEven(pos), col);
  }
}

void Leds::setRangeOdds(Pair first, Pair last, RGBColor col)
{
  for (Pair pos = first; pos <= last; pos++) {
    setIndex(pairOdd(pos), col);
  }
}

void Leds::setAllOdds(RGBColor col)
{
  for (Pair pos = PAIR_FIRST; pos <= PAIR_LAST; pos++) {
    setIndex(pairOdd(pos), col);
  }
}

void Leds::clearRangeEvens(Pair first, Pair last)
{
  for (Pair pos = first; pos <= last; pos++) {
    clearIndex(pairEven(pos));
  }
}

void Leds::clearAllEvens()
{
  for (Pair pos = PAIR_FIRST; pos <= PAIR_LAST; pos++) {
    clearIndex(pairEven(pos));
  }
}

void Leds::clearRangeOdds(Pair first, Pair last)
{
  for (Pair pos = first; pos <= last; pos++) {
    clearIndex(pairOdd(pos));
  }
}

void Leds::clearAllOdds()
{
  for (Pair pos = PAIR_FIRST; pos <= PAIR_LAST; pos++) {
    clearIndex(pairOdd(pos));
  }
}

void Leds::setMap(LedMap map, RGBColor col)
{
  for (LedPos pos = LED_FIRST; pos <= LED_LAST; pos++) {
    if (ledmapCheckLed(map, pos)) {
      setIndex(pos, col);
    }
  }
}

void Leds::clearMap(LedMap map)
{
  for (LedPos pos = LED_FIRST; pos <= LED_LAST; pos++) {
    if (ledmapCheckLed(map, pos)) {
      clearIndex(pos);
    }
  }
}

void Leds::stashAll(LedStash &stash)
{
  for (LedPos pos = LED_FIRST; pos <= LED_LAST; pos++) {
    stash.m_ledColorsStash[pos] = led(pos);
  }
}

void Leds::restoreAll(const LedStash &stash)
{
  for (LedPos pos = LED_FIRST; pos <= LED_LAST; pos++) {
    led(pos) = stash.m_ledColorsStash[pos];
  }
}

void Leds::adjustBrightnessIndex(LedPos target, uint8_t fadeBy)
{
  led(target).adjustBrightness(fadeBy);
}

void Leds::adjustBrightnessRange(LedPos first, LedPos last, uint8_t fadeBy)
{
  for (LedPos pos = first; pos <= last; pos++) {
    adjustBrightnessIndex(pos, fadeBy);
  }
}

void Leds::adjustBrightnessAll(uint8_t fadeBy)
{
  adjustBrightnessRange(LED_FIRST, LED_LAST, fadeBy);
}

// blinkIndex with the additional optional time offset
void Leds::blinkIndexOffset(LedPos target, uint32_t time, uint16_t offMs, uint16_t onMs, RGBColor col)
{
  if ((time % MS_TO_TICKS(offMs + onMs)) < MS_TO_TICKS(onMs)) {
    setIndex(target, col);
  }
}

void Leds::blinkRangeOffset(LedPos first, LedPos last, uint32_t time, uint16_t offMs, uint16_t onMs, RGBColor col)
{
  if ((time % MS_TO_TICKS(offMs + onMs)) < MS_TO_TICKS(onMs)) {
    setRange(first, last, col);
  }
}

void Leds::blinkIndex(LedPos target, uint16_t offMs, uint16_t onMs, RGBColor col)
{
  if ((Time::getCurtime() % MS_TO_TICKS(offMs + onMs)) < MS_TO_TICKS(onMs)) {
    setIndex(target, col);
  }
}

void Leds::blinkRange(LedPos first, LedPos last, uint16_t offMs, uint16_t onMs, RGBColor col)
{
  if ((Time::getCurtime() % MS_TO_TICKS(offMs + onMs)) < MS_TO_TICKS(onMs)) {
    setRange(first, last, col);
  }
}

void Leds::blinkMap(LedMap targets, uint16_t offMs, uint16_t onMs, RGBColor col)
{
  if ((Time::getCurtime() % MS_TO_TICKS(offMs + onMs)) < MS_TO_TICKS(onMs)) {
    for (LedPos pos = LED_FIRST; pos < LED_COUNT; pos++) {
      if (ledmapCheckLed(targets, pos)) {
        setIndex(pos, col);
      }
    }
  }
}

void Leds::blinkAll(uint16_t offMs, uint16_t onMs, RGBColor col)
{
  if ((Time::getCurtime() % MS_TO_TICKS(offMs + onMs)) < MS_TO_TICKS(onMs)) {
    setRange(LED_FIRST, LED_LAST, col);
  }
}

void Leds::blinkPair(Pair pair, uint16_t offMs, uint16_t onMs, RGBColor col)
{
  if ((Time::getCurtime() % MS_TO_TICKS(offMs + onMs)) < MS_TO_TICKS(onMs)) {
    setRange(pairEven(pair), pairOdd(pair), col);
  }
}

void Leds::blinkPairs(Pair first, Pair last, uint16_t offMs, uint16_t onMs, RGBColor col)
{
  if ((Time::getCurtime() % MS_TO_TICKS(offMs + onMs)) < MS_TO_TICKS(onMs)) {
    setRange(pairEven(first), pairOdd(last), col);
  }
}

void Leds::breatheIndex(LedPos target, uint8_t hue, uint32_t variance, uint32_t magnitude, uint8_t sat, uint8_t val)
{
  setIndex(target, HSVColor((uint8_t)(hue + ((sin(variance * 0.0174533) + 1) * magnitude)), sat, val));
}

void Leds::breatheRange(LedPos first, LedPos last, uint8_t hue, uint32_t variance, uint32_t magnitude, uint8_t sat, uint8_t val)
{
  setRange(first, last, HSVColor((uint8_t)(hue + ((sin(variance * 0.0174533) + 1) * magnitude)), sat, val));
}

void Leds::breatheIndexSat(LedPos target, uint8_t hue, uint32_t variance, uint32_t magnitude, uint8_t sat, uint8_t val)
{
  setIndex(target, HSVColor(hue, 255 - (uint8_t)(sat + 128 + ((sin(variance * 0.0174533) + 1) * magnitude)), val));
}

void Leds::breatheIndexVal(LedPos target, uint8_t hue, uint32_t variance, uint32_t magnitude, uint8_t sat, uint8_t val)
{
  setIndex(target, HSVColor(hue, sat, 255 - (uint8_t)(val + 128 + ((sin(variance * 0.0174533) + 1) * magnitude))));
}

void Leds::holdAll(RGBColor col)
{
  setAll(col);
  update();
  Time::delayMilliseconds(250);
}

void Leds::update()
{
#if ACCELEROMETER_ENABLE == 1
  RGBColor backupLedColors[LED_COUNT];
  memcpy(backupLedColors, m_ledColors, sizeof(m_ledColors));

  // apply the accelerometer effects to the leds
  applyAccelerometer();
#endif

  // show the leds
#ifdef VORTEX_EMBEDDED
  // copy the slice this device shows, slices past the end wrap around
  const uint8_t numSlices = LED_COUNT / GROUP_SYNC_PHYSICAL_LEDS;
  const uint8_t first = (m_slice % numSlices) * GROUP_SYNC_PHYSICAL_LEDS;
  for (uint8_t i = 0; i < GROUP_SYNC_PHYSICAL_LEDS; ++i) {
    s_physicalLeds[i] = m_ledColors[first + i];
  }
  // the second led has red and green swapped
  uint8_t t = s_physicalLeds[1].red;
  s_physicalLeds[1].red = s_physicalLeds[1].green;
  s_physicalLeds[1].green = t;
  showPhysicalLeds(m_brightness);
#endif
#ifdef VORTEX_LIB
  Vortex::vcallbacks()->ledsShow();
#endif

#if ACCELEROMETER_ENABLE == 1
  // restore colors after accel override
  memcpy(m_ledColors, backupLedColors, sizeof(m_ledColors));
#endif
}

// apply accelerometer modifications to the leds
void Leds::applyAccelerometer()
{
}
