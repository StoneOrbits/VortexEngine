#include "VortexEngine.h"

#include "Behaviours/Behaviours.h"
#include "Sensor/Accelerometer.h"
#include "Wireless/IRReceiver.h"
#include "Wireless/IRSender.h"
#include "Wireless/VLReceiver.h"
#include "Wireless/VLSender.h"
#include "Wireless/IRConfig.h"
#include "Wireless/VLConfig.h"
#include "Wireless/Bluetooth.h"
#include "Wireless/GroupSync.h"
#include "Storage/Storage.h"
#include "Buttons/Buttons.h"
#include "Time/TimeControl.h"
#include "Time/Timings.h"
#include "Serial/Serial.h"
#include "Modes/Modes.h"
#include "Menus/Menus.h"
#include "Modes/Mode.h"
#include "Leds/Leds.h"
#include "Log/Log.h"

#ifdef VORTEX_LIB
#include "VortexLib.h"
#endif

#ifdef VORTEX_EMBEDDED
#include <esp_system.h>
#include <esp_sleep.h>
#endif

// bool in vortexlib to simulate sleeping
volatile bool VortexEngine::m_sleeping = false;
// whether the 'force sleep' option is available (hold down for long time)
bool VortexEngine::m_forceSleepEnabled = true;

// auto cycling
bool VortexEngine::m_autoCycle = false;

bool VortexEngine::init()
{
  // all of the global controllers
  if (!Time::init()) {
    // time must init first but can't log failures till serialcomms inits
    return false;
  }
  if (!SerialComs::init()) {
    DEBUG_LOG("Serial failed to initialize");
    return false;
  }
  if (!Storage::init()) {
    DEBUG_LOG("Storage failed to initialize");
    return false;
  }
#if IR_ENABLE_RECEIVER == 1
  if (!IRReceiver::init()) {
    DEBUG_LOG("IRReceiver failed to initialize");
    return false;
  }
#endif
#if IR_ENABLE_SENDER == 1
  if (!IRSender::init()) {
    DEBUG_LOG("IRSender failed to initialize");
    return false;
  }
#endif
#if VL_ENABLE_RECEIVER == 1
  if (!VLReceiver::init()) {
    DEBUG_LOG("VLReceiver failed to initialize");
    return false;
  }
#endif
#if VL_ENABLE_SENDER == 1
  if (!VLSender::init()) {
    DEBUG_LOG("VLSender failed to initialize");
    return false;
  }
#endif
  if (!Leds::init()) {
    DEBUG_LOG("Leds failed to initialize");
    return false;
  }
  if (!Buttons::init()) {
    DEBUG_LOG("Buttons failed to initialize");
    return false;
  }
  if (!Menus::init()) {
    DEBUG_LOG("Menus failed to initialize");
    return false;
  }
  if (!Modes::init()) {
    DEBUG_LOG("Settings failed to initialize");
    return false;
  }
#if ACCELEROMETER_ENABLE == 1
  if (!Accelerometer::init()) {
    // keep going without it, a missing or faulty sensor shouldn't stop the
    // rest of the device from initializing. Accelerometer::available() will
    // be false and the motion values stay at rest
    DEBUG_LOG("Accelerometer failed to initialize");
  }
  if (!Behaviours::init()) {
    DEBUG_LOG("Behaviours failed to initialize");
    return false;
  }
#endif
#if BLUETOOTH_ENABLE == 1
  if (!Bluetooth::init()) {
    DEBUG_LOG("Bluetooth failed to initialize");
    return false;
  }
#endif
#if GROUP_SYNC_ENABLE == 1
  if (!GroupSync::init()) {
    // keep going without it, the device just won't sync with others
    DEBUG_LOG("Group sync failed to initialize");
#if GROUP_SYNC_DEBUG == 1
    // show it on the leds so it can be seen without serial
    Leds::holdAll(RGB_RED);
#endif
  }
#endif

#if COMPRESSION_TEST == 1
  compressionTest();
#endif

#if SERIALIZATION_TEST == 1
  serializationTest();
#endif

#if TIMER_TEST == 1
  timerTest();
#endif

#ifdef VORTEX_EMBEDDED
  enableMOSFET(!Modes::locked());
#endif

  return true;
}

void VortexEngine::cleanup()
{
  // cleanup in reverse order
  // NOTE: the embedded doesn't actually cleanup,
  //       but the test frameworks do
#ifdef VORTEX_LIB
#if GROUP_SYNC_ENABLE == 1
  GroupSync::cleanup();
#endif
#if BLUETOOTH_ENABLE == 1
  Bluetooth::cleanup();
#endif
#if ACCELEROMETER_ENABLE == 1
  Accelerometer::cleanup();
#endif
  Modes::cleanup();
  Menus::cleanup();
  Buttons::cleanup();
  Leds::cleanup();
#if VL_ENABLE_SENDER == 1
  VLSender::cleanup();
#endif
#if VL_ENABLE_RECEIVER == 1
  VLReceiver::cleanup();
#endif
#if IR_ENABLE_SENDER == 1
  IRSender::cleanup();
#endif
#if IR_ENABLE_RECEIVER == 1
  IRReceiver::cleanup();
#endif
  Storage::cleanup();
  Time::cleanup();
  SerialComs::cleanup();
#endif
}

void VortexEngine::tick()
{
  if (m_sleeping) {
    // update the buttons to check for wake
    Buttons::update();
    // several fast clicks will unlock the device
    if (Modes::locked() && g_pButton->onConsecutivePresses(DEVICE_LOCK_CLICKS - 1)) {
      // turn off the lock flag and save it to disk
      Modes::setLocked(false);
    }
    // check for any kind of press to wakeup
    if (g_pButton->check() || g_pButton->onRelease()) {
      wakeup();
    }
#ifdef VORTEX_LIB
    if (!Vortex::sleepEnabled()) {
      wakeup();
    }
#endif
#ifdef VORTEX_EMBEDDED
    // woke up (or failed to sleep) without a press, for example from noise or a
    // bounce on the button, go back to sleep instead of idling at full power
    esp_light_sleep_start();
#endif
    return;
  }

  // tick the current time counter forward
  Time::tickClock();

  // poll the button(s) and update the button object states
  Buttons::update();

#if ACCELEROMETER_ENABLE == 1
  // sample and update the accelerometer
  Accelerometer::update();
#endif

#if GROUP_SYNC_ENABLE == 1
  // pair with other devices and send or receive the host's commands
  GroupSync::update();
#endif

  // run the main logic for the engine
  runMainLogic();

#if GROUP_SYNC_ENABLE == 1
  // a paired device only shows its own slice of the leds
  Leds::setSlice(GroupSync::ledSlice());
#endif

  // update the leds
  Leds::update();
}

void VortexEngine::runMainLogic()
{
  // the current tick
  uint32_t now = Time::getCurtime();

  // if the device is locked then that takes priority over all, while locked the
  // device will only listen for clicks to wakeup momentarily then go back to sleep
  if (Modes::locked()) {
    // several fast clicks will unlock the device
    if (g_pButton->onConsecutivePresses(DEVICE_LOCK_CLICKS - 1)) {
      // turn off the lock flag and save it to disk
      Modes::setLocked(false);
#ifdef VORTEX_EMBEDDED
      // then enable the mosfet
      enableMOSFET(true);
#endif
    } else if (now > (CONSECUTIVE_WINDOW_TICKS * DEVICE_LOCK_CLICKS)) {
      // go back to sleep if they don't unlock in time, don't save
      enterSleep(false);
    }
    // OPTIONAL: render a dim led during unlock window waiting for clicks?
    //Leds::setIndex(LED_1, RGB_RED4);
    Leds::clearAll();
    // don't do anything else while locked, just return
    return;
  }

  // the device is not locked, proceed with regular logic

#if GROUP_SYNC_ENABLE == 1
  // an unpaired device pairs before anything else runs
  if (GroupSync::pairing()) {
    const uint32_t pairHold = g_pButton->holdDuration();
    // holding as long as it takes to open the menus skips pairing for good
    const bool skipHold = (pairHold >= (SLEEP_ENTER_THRESHOLD_TICKS + SLEEP_WINDOW_THRESHOLD_TICKS));
    // holding past the sleep threshold still puts it to sleep like normal
    if (g_pButton->onRelease() && pairHold >= SLEEP_ENTER_THRESHOLD_TICKS) {
      if (skipHold) {
        // run on its own with the wireless off
        GroupSync::goSolo();
      } else {
        enterSleep(false);
      }
      return;
    }
    if (g_pButton->isPressed() && pairHold >= SLEEP_ENTER_THRESHOLD_TICKS) {
      Leds::clearAll();
      // the hold from waking up isn't a click, it can't skip pairing
      if (skipHold && g_pButton->releaseCount() > 0) {
        // letting go now skips pairing
        Leds::blinkAll(100, 100, RGBColor(0x18, 0x08, 0x00));
      }
      return;
    }
    GroupSync::runPairing();
    return;
  }
#endif

  // if the button hasn't been released since turning on then there is custom logic
  if (g_pButton->releaseCount() == 0) {
    if (!Modes::load()) {
      return;
    }
    // if the button is held for 2 seconds from off, switch to one click mode on
    // the last mode shown before sleep
    if (!Modes::keychainModeEnabled() && now == ONE_CLICK_THRESHOLD_TICKS && g_pButton->isPressed()) {
      // whether oneclick mode is now enabled
      bool isEnabledNow = !Modes::oneClickModeEnabled();
      // toggle one click mode
      Modes::setOneClickMode(isEnabledNow);
      // if we turned it on then switch to that mode
      if (isEnabledNow) {
        Modes::switchToStartupMode();
      } else {
        Modes::setCurMode(0);
      }
      // flash either low white or dim white2 to indicate
      // whether one-click mode has been turned on or off
      Leds::holdAll(isEnabledNow ? RGB_WHITE0 : RGB_WHITE5);
    }
    return;
  }

#if ENABLE_EDITOR_CONNECTION == 1
  // check for serial first before anything
  bool shouldOpenEditor = SerialComs::checkSerial();

#if BLUETOOTH_ENABLE == 1
  // also check for bluetooth to open the editor connection menu
  if (Bluetooth::checkBluetooth()) {
    shouldOpenEditor = true;
  }
#endif

  if (shouldOpenEditor) {
    if (Menus::curMenuID() != MENU_EDITOR_CONNECTION) {
      // but if we open editor menu we have to ensure the modes get loaded because
      // this might be first tick and modes might not be loaded yet
      Modes::load();
      // directly open the editor connection menu because we are connected to USB serial
      Menus::openMenu(MENU_EDITOR_CONNECTION);
    }
  }
#endif

#if BLUETOOTH_ENABLE == 1
  // if the bluetooth is still initialized
  if (Bluetooth::isInitialized()) {
    // but it's not connected yet, so it's broadcasting
    if (!Bluetooth::isConnected() && Time::getCurtime() > BLUETOOTH_BROADCAST_TICKS) {
      // then stop broadcasting after the given threshold
      Bluetooth::cleanup();
    }
  }
#endif

  // load modes if necessary
  if (!Modes::load()) {
    // don't do anything if modes couldn't load
    return;
  }

  // finally the user has released the button after initially turning it on,
  // just run the regular main logic of the system

  // re-enter keychain mode if it was never disabled
  if (Modes::keychainModeEnabled() && !Menus::checkInMenu()) {
    // switch to the last mode we were on
    Modes::switchToStartupMode();
    // enter keychain mode menu
    Menus::openMenu(MENU_GLOBAL_BRIGHTNESS, true);
  }

  // first look for the force-sleep and instant on/off toggle
  const uint32_t holdTime = g_pButton->holdDuration();
  // force-sleep check takes precedence above all, but it does not run when keychain mode is enabled
  if (m_forceSleepEnabled && holdTime >= FORCE_SLEEP_THRESHOLD_TICKS) {
#if GROUP_SYNC_ENABLE == 1
    // holding even longer forgets the group so it pairs again next time
    bool resetGroup = (holdTime >= MS_TO_TICKS(GROUP_SYNC_RESET_TIME));
#endif
    // as long as they hold down past this threshold just turn off
    if (g_pButton->isPressed()) {
      Leds::clearAll();
#if GROUP_SYNC_ENABLE == 1
      if (resetGroup) {
        // letting go now resets the group
        Leds::blinkAll(150, 150, RGB_RED1);
      }
#endif
      return;
    }
    // but as soon as they actually release put the device to sleep
    if (g_pButton->onRelease()) {
#if GROUP_SYNC_ENABLE == 1
      if (resetGroup) {
        // clear only the saved group, the device pairs fresh next time it
        // turns on and nothing else that changed gets saved
        GroupSync::clearSaved();
        GroupSync::unpair();
      }
#endif
      // do not save on force sleep
      enterSleep(false);
    }
    return;
  }

  // if the menus are open and running then just return
  if (Menus::run()) {
    return;
  }

  // if the user releases the button after the sleep threshold and
  // we're still in menu state not open, then we can go to sleep
  if (g_pButton->onRelease() && holdTime >= SLEEP_ENTER_THRESHOLD_TICKS) {
    // enter sleep mode
    enterSleep();
    return;
  }

  // if the button is just held beyond the sleep threshold then
  if (g_pButton->isPressed() && holdTime >= SLEEP_ENTER_THRESHOLD_TICKS) {
    // clear all the leds for a short moment
    Leds::clearAll();
    // then oncethe user holds past the sleep window threshold open up the menus
    if (holdTime >= (SLEEP_ENTER_THRESHOLD_TICKS + SLEEP_WINDOW_THRESHOLD_TICKS)) {
      // open the menu selection area
      DEBUG_LOG("Entering ring fill...");
      Menus::openMenuSelection();
    }
    // don't play the modes because the user is going into menus
    return;
  }

  // lastly check if we are locking the device, which can only happen if they click the
  // button 5 times quickly when the device was off, so 4 times in the first x ticks because
  // the first click was used to wake the device and isn't counted in the consecutive clicks
  if (now < (CONSECUTIVE_WINDOW_TICKS * DEVICE_LOCK_CLICKS) && g_pButton->onConsecutivePresses(DEVICE_LOCK_CLICKS - 1)) {
#ifdef VORTEX_LIB
    if (!Vortex::lockEnabled()) {
      return;
    }
#endif
    // lock and just go to sleep, don't need to reset consecutive press counter here
    Modes::setLocked(true);
    enterSleep();
    return;
  }

  // toggle auto cycle mode with many clicks at main modes
  if ((g_pButton->onRelease() && m_autoCycle) || g_pButton->onConsecutivePresses(AUTO_CYCLE_MODES_CLICKS)) {
    m_autoCycle = !m_autoCycle;
    Leds::holdAll(m_autoCycle ? RGB_GREEN : RGB_RED);
  }

  // if auto cycle is enabled and the last switch was more than the delay ago
  if (m_autoCycle && (Modes::lastSwitchTime() + AUTO_RANDOM_DELAY < now)) {
    // then switch to the next mode automatically
    Modes::nextMode();
  }

  // otherwise just play the modes
#if ACCELEROMETER_ENABLE == 1
  // undo the behaviours of last tick, see Behaviours::restoreModeLeds
  Behaviours::restoreModeLeds();
#endif
  Modes::play();

#if ACCELEROMETER_ENABLE == 1
  // apply behaviours right after playing mode
  Behaviours::update();
#endif
}

bool VortexEngine::serializeVersion(ByteStream &stream)
{
  // serialize the vortex version
  if (!stream.serialize8((uint8_t)VORTEX_VERSION_MAJOR)) {
    return false;
  }
  if (!stream.serialize8((uint8_t)VORTEX_VERSION_MINOR)) {
    return false;
  }
  return true;
}

bool VortexEngine::checkVersion(uint8_t major, uint8_t minor)
{
  if (major != VORTEX_VERSION_MAJOR) {
    return false;
  }
  // minor version doesn't matter
  return true;
}

Mode *VortexEngine::curMode()
{
#ifdef VORTEX_LIB
  return Modes::curMode();
#else
  // don't need this outside vortex lib
  return nullptr;
#endif
}

#ifdef VORTEX_LIB
uint32_t VortexEngine::totalStorageSpace()
{
  return STORAGE_SIZE;
}

uint32_t VortexEngine::savefileSize()
{
  return Storage::lastSaveSize();
}
#endif

void VortexEngine::enterSleep(bool save)
{
  DEBUG_LOG("Sleeping");
  if (save) {
    // update the startup mode when going to sleep
    Modes::setStartupMode(Modes::curModeIndex());
    // save anything that hasn't been saved
    Modes::saveStorage();
  }
  // clear all the leds
  Leds::clearAll();
  Leds::update();
#ifdef VORTEX_EMBEDDED
  // Enable wake on interrupt for the button
  g_pButton->enableWake();
  m_sleeping = true;
  // turn everything off while asleep, waking restarts the device which turns
  // it all back on
#if BLUETOOTH_ENABLE == 1
  // still running if the device sleeps before the broadcast time is over,
  // which is always the case when the device is locked
  Bluetooth::cleanup();
#endif
#if GROUP_SYNC_ENABLE == 1
  GroupSync::cleanup();
#endif
#if ACCELEROMETER_ENABLE == 1
  Accelerometer::cleanup();
#endif
  // cut power to the leds, they draw current even when they are black
  enableMOSFET(false);
  // NOTE: deep sleep would use less power but the ESP32-C3 can only wake from
  // it with GPIO 0-5 and the button is on GPIO 9
  esp_light_sleep_start();
#else
  // enable the sleep bool
  m_sleeping = true;
#endif
}

void VortexEngine::wakeup(bool reset)
{
  DEBUG_LOG("Waking up");
  m_sleeping = false;
#ifdef VORTEX_EMBEDDED
  g_pButton->disableWake();
  // need to fake the reset in vortexlib, lol this works I guess
  if (reset) {
    esp_restart();
  }
#endif
}

#ifdef VORTEX_EMBEDDED
// pin 4 is the mosfet to turn off leds
#define MOSFET_PIN GPIO_NUM_5
void VortexEngine::enableMOSFET(bool enabled)
{
  pinMode(MOSFET_PIN, OUTPUT);
  digitalWrite(MOSFET_PIN, enabled ? HIGH : LOW);
  // by default all pins are left floating during light sleep, keep driving this
  // one so that the mosfet really stays off
  gpio_sleep_sel_dis(MOSFET_PIN);
}
#endif

#if COMPRESSION_TEST == 1
#include <string.h>
#include <stdio.h>
#include "Colors/Colorset.h"
#include "Memory/Memory.h"
#include "Random/Random.h"
void VortexEngine::compressionTest()
{
  // always use same seed
  Random rand(0xdeadbeef);
  ByteStream stream;
  Modes::clearModes();
  for (uint32_t len = 1; len < 4096; ++len) {
    uint8_t *buf = (uint8_t *)vcalloc(1, len + 1);
    if (!buf) {
      continue;
    }
    ByteStream modeStream;
    Modes::serialize(modeStream);
    while (modeStream.size() < len) {
      Mode tmpMode;
      tmpMode.setPattern((PatternID)(len % PATTERN_COUNT));
      Colorset set;
      set.randomizeColorTheory(rand, 8);
      tmpMode.setColorset(set);
      Modes::addMode(&tmpMode);
      modeStream.clear();
      Modes::serialize(modeStream);
    }
    stream = modeStream;
#if 0
    for (uint32_t i = 0; i < len; ++i) {
      buf[i] = (uint8_t)i&0xFF;
    }
    stream.init(len, buf);
#endif
    stream.compress();
    int complen = stream.size();
    stream.decompress();
    if (memcmp(stream.data(), modeStream.data(), modeStream.size()) != 0) {
      ERROR_LOGF("Buffers not equal: %u", modeStream.size());
      INFO_LOG("\t");
      for (uint32_t i = 0; i < len; ++i) {
        printf("%02x ", modeStream.data()[i]);
        if (i > 0 && ((i + 1) % 32) == 0) {
          printf("\r\n\t");
        }
      }
      return;
    }
    if (modeStream.size() != (size_t)complen) {
      DEBUG_LOGF("Success %u compressed to %u", modeStream.size(), complen);
    }
    free(buf);
  }
  Modes::clearModes();
  DEBUG_LOG("Success testing compression");
}
#endif

#if SERIALIZATION_TEST == 1
#include "Modes/Mode.h"
#include "Colors/Colorset.h"
#include "Patterns/Pattern.h"
#include "Patterns/PatternArgs.h"
#include "Patterns/PatternBuilder.h"
#include "Random/Random.h"
#include <stdio.h>
void VortexEngine::serializationTest()
{
  Colorset bigSet;
  Random rand;
  for (uint32_t i = 0; i < MAX_COLOR_SLOTS; ++i) {
    bigSet.addColorWithValueStyle(rand, i * 31, 255, Colorset::VAL_STYLE_ALTERNATING, MAX_COLOR_SLOTS);
  }
  DEBUG_LOG("== Beginning Serialization Test ==");
  for (PatternID patternID = PATTERN_FIRST; patternID < PATTERN_COUNT; ++patternID) {
    PatternArgs defaults = PatternBuilder::getDefaultArgs(patternID);
    PatternArgs args(0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x11, 0x22, 0x33);
    args.numArgs = defaults.numArgs;
    Mode tmpMode(patternID, &args, &bigSet);
    tmpMode.init();
    ByteStream buffer;
    tmpMode.serialize(buffer);
    if (!buffer.size()) {
      ERROR_LOGF("ERROR!! Buffer empty after serialize on %u", patternID);
      return;
    }
    Mode tmpMode2;
    tmpMode2.unserialize(buffer);
    if (!buffer.unserializerAtEnd()) {
      ERROR_LOGF("ERROR!! Unserializer still has data on %u:", patternID);
      uint8_t byte = 0;
      uint32_t count = 0;
      while (buffer.unserialize(&byte)) {
        INFO_LOGF("%02x ", byte);
        if ((++count % 32) == 0) {
          INFO_LOG("\n");
        }
      }
      INFO_LOG("\n");
      return;
    }
    if (!tmpMode.equals(&tmpMode2)) {
      ERROR_LOGF("ERROR!! Modes are not equal on %u", patternID);
      return;
    }
    PatternArgs pulledArgs;
    tmpMode2.getPattern()->getArgs(pulledArgs);
    if (pulledArgs != args) {
      DEBUG_LOGF("ERROR!! Pattern args are not equal on %u", patternID);
      return;
    }
    DEBUG_LOGF("Success pattern %u serialized cleanly", patternID);
  }
  DEBUG_LOG("All patterns serialized successfully...");
  DEBUG_LOG("Attempting full serialization of all modes");
  Modes::clearModes();
  for (PatternID patternID = PATTERN_FIRST; patternID < PATTERN_COUNT; ++patternID) {
    if (!Modes::addMode(patternID, nullptr, &bigSet)) {
      ERROR_LOGF("ERROR!! Failed to add mode %u", patternID);
      return;
    }
  }
  ByteStream buffer;
  Modes::serialize(buffer);
  if (!buffer.size()) {
    ERROR_LOG("ERROR!! Buffer empty after modes serialize");
    return;
  }
  Modes::clearModes();
  Modes::unserialize(buffer);
  if (!buffer.unserializerAtEnd()) {
    ERROR_LOG("ERROR!! Unserializer still has data after modes unserialize:");
    uint8_t byte = 0;
    uint32_t count = 0;
    while (buffer.unserialize(&byte)) {
      INFO_LOGF("%02x ", byte);
      if ((++count % 32) == 0) {
        printf("\n");
      }
    }
    printf("\n");
    return;
  }
  Modes::clearModes();
  DEBUG_LOG("Success all modes serialized cleanly");
  DEBUG_LOG("== SUCCESS RUNNING SERIALIZATION TEST ==");
}
#endif

#if TIMER_TEST == 1
#include "Time/TimeControl.h"
#include "Time/timer.h"
void VortexEngine::timerTest()
{
  DEBUG_LOG("== BEGINNING TIMER TESTS ==");
  Time::test();
  Timer::test();
  DEBUG_LOG("== SUCCESS TIMER TESTS PASSED ==");
}
#endif
