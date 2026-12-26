#include "VortexWipePattern.h"

#include "../../Serial/ByteStream.h"
#include "../../Time/TimeControl.h"
#include "../../Leds/Leds.h"
#include "../../Log/Log.h"

// NOTE: blinkOn() walks this for all LED_COUNT leds so it must have exactly
//       LED_COUNT entries (the axon plays modes on 20 leds)
const LedPos VortexWipePattern::ledStepPositions[] = {
  LED_19,
  LED_17,
  LED_15,
  LED_13,
  LED_11,
  LED_9,
  LED_7,
  LED_5,
  LED_3,
  LED_1,

  LED_0,
  LED_2,
  LED_4,
  LED_6,
  LED_8,
  LED_10,
  LED_12,
  LED_14,
  LED_16,
  LED_18,
};

VortexWipePattern::VortexWipePattern(const PatternArgs &args) :
  BlinkStepPattern(args),
  m_progress(0)
{
  m_patternID = PATTERN_VORTEXWIPE;
  setArgs(args);
}

VortexWipePattern::~VortexWipePattern()
{
}

// init the pattern to initial state
void VortexWipePattern::init()
{
  BlinkStepPattern::init();
  // reset progress
  m_progress = 0;
  // start colorset at index 0 so cur() works
  m_colorset.setCurIndex(0);
}

void VortexWipePattern::blinkOn()
{
  static_assert(sizeof(ledStepPositions) / sizeof(ledStepPositions[0]) == LED_COUNT,
    "VortexWipe needs a step position for every led");
  for (int index = 0; index < m_progress; ++index) {
    Leds::setIndex(ledStepPositions[index], m_colorset.peekNext());
  }
  for (int index = m_progress; index < LED_COUNT; ++index) {
    Leds::setIndex(ledStepPositions[index], m_colorset.cur());
  }
}

void VortexWipePattern::poststep()
{
  m_progress = (m_progress + 1) % LED_COUNT;
  if (m_progress == 0) {
    m_colorset.getNext();
  }
}
