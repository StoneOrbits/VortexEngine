#include "GroupSync.h"

#include "../Serial/ByteStream.h"
#include "../Storage/Storage.h"
#include "../Wireless/Bluetooth.h"
#include "../Buttons/Button.h"
#include "../Time/TimeControl.h"
#include "../Time/Timings.h"
#include "../Menus/Menus.h"
#include "../Modes/Modes.h"
#include "../Leds/Leds.h"
#include "../Log/Log.h"

#include <string.h>

#if GROUP_SYNC_ENABLE == 1
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>
#endif

// identifies a group sync packet ('VS') and the version of the packet layout,
// bump the version when the layout changes so old firmware ignores new packets
#define GROUP_SYNC_MAGIC            0x5356
#define GROUP_SYNC_VERSION          7

// marks the saved group in the global storage, followed by flags
#define GROUP_SAVE_MARKER           0x49
// the saved flags
#define GROUP_FLAG_SOLO             0x01

// pairing: how often the host sends its beacon and a guest asks to join
#define PAIR_SEND_INTERVAL_MS       100
#define PAIR_SEND_JITTER_MS         30
// pairing: how long a guest tries to join before it gives up
#define JOIN_TIMEOUT_MS             5000
// pairing: how long a guest flashes red when it couldn't join
#define JOIN_FAIL_FLASH_MS          1500
// pairing: how long the host flashes green when a guest joins
#define JOIN_FLASH_MS               300
// pairing: how far ahead the end of pairing is scheduled, it gives the host
// time to reach every guest so they all flash at the same moment
#define PAIR_DONE_DELAY_MS          1000
// pairing: when pairing ends a wave runs across every led of the group in
// order (device by device, top then tip), each led blinks for one step
#define CELEBRATE_STEP_MS           60
#define CELEBRATE_PASSES            2

// commands: the host resends a command this often until every guest has
// answered, randomly up to the jitter longer or shorter so the copies don't
// keep landing on something periodic like wifi beacons
#define CMD_SPACING_MS              25
#define CMD_JITTER_MS               10
// commands: guests wait up to this long before answering so they don't all
// answer at the exact same moment
#define ACK_JITTER_MS               10

// inputs: how long after the host's button changes every device plays it, it
// gives the host time to reach every guest. This is also how much the host's
// own button lags behind so keep it short
#define INPUT_DELAY_TICKS           MS_TO_TICKS(50)
// inputs: presses this close to the last release are timed from it exactly,
// must be longer than the consecutive click window
#define INPUT_CHAIN_TICKS           MS_TO_TICKS(1000)
// inputs: how often the host resends to guests that didn't answer, fast for a
// little while after an input and then slow
#define INPUT_FAST_MS               300
#define INPUT_SPACING_MS            12
#define INPUT_JITTER_MS             4
#define INPUT_SLOW_SPACING_MS       100
#define INPUT_SLOW_JITTER_MS        20
// inputs: before turning the radio off, the longest the host waits for every
// guest to answer and how long a guest gives its answer to go out
#define INPUT_FLUSH_MS              300
#define INPUT_FLUSH_SEND_MS         10

// pairing colors, kept dim
#define PAIR_COL_READY              0x001020  // dim azure
#define PAIR_COL_HOST               0x002018  // dim teal
#define PAIR_COL_GUEST              0x180020  // dim violet
#define PAIR_COL_GUEST_TIP          0x030004  // very dim violet
#define PAIR_COL_JOINED_FLASH       0x002000  // dim green
#define PAIR_COL_DONE               0x002000  // dim green
#define PAIR_COL_FAIL               0x300000  // red
#define PAIR_COL_WAVE               0x00A060  // teal, a bit brighter
// when a hold becomes a long click the leds pop this much brighter for a
// moment so it's clear the long click is ready to let go
#define LONG_CLICK_POP_MS           120
#define LONG_CLICK_POP_SCALE        6

// how long to wait for the wifi station to start
#define WIFI_START_TIMEOUT_MS       2000
// how often to print the stats
#define STATS_INTERVAL_MS           2000

GroupSync::Received GroupSync::m_rxQueue[8];
uint8_t GroupSync::m_rxHead = 0;
uint8_t GroupSync::m_rxCount = 0;
bool GroupSync::m_initialized = false;
const char *GroupSync::m_initError = nullptr;
int GroupSync::m_initErrorCode = 0;
int GroupSync::m_powerSaveErr = 0;
uint32_t GroupSync::m_deviceId = 0;
uint32_t GroupSync::m_groupId = 0;
uint8_t GroupSync::m_index = 0;
uint8_t GroupSync::m_groupSize = 0;
GroupSync::State GroupSync::m_state = GroupSync::STATE_CHOOSE;
uint32_t GroupSync::m_members[GROUP_SYNC_MAX_DEVICES] = { 0 };
bool GroupSync::m_rejoin = false;
uint32_t GroupSync::m_joinDeadline = 0;
uint32_t GroupSync::m_failUntil = 0;
uint32_t GroupSync::m_nextPairSend = 0;
uint32_t GroupSync::m_flashUntil = 0;
uint32_t GroupSync::m_celebrateStart = 0;
GroupSync::Packet GroupSync::m_cmdPacket;
uint32_t GroupSync::m_cmdNextSend = 0;
uint32_t GroupSync::m_cmdRunAt = 0;
uint16_t GroupSync::m_cmdSeq = 0;
uint16_t GroupSync::m_lastCmdSeq = 0;
bool GroupSync::m_haveLastCmd = false;
bool GroupSync::m_ackPending = false;
uint16_t GroupSync::m_ackSeq = 0;
uint32_t GroupSync::m_ackAt = 0;
GroupSync::Command GroupSync::m_schedCmd = GroupSync::CMD_NONE;
uint32_t GroupSync::m_schedArg = 0;
uint32_t GroupSync::m_schedAt = 0;
GroupSync::QueuedInput GroupSync::m_inputQueue[GroupSync::INPUT_QUEUE_SIZE];
uint8_t GroupSync::m_inputHead = 0;
uint8_t GroupSync::m_inputCount = 0;
bool GroupSync::m_inputState = false;
uint32_t GroupSync::m_lastPlayed = 0;
bool GroupSync::m_lastPhysical = false;
uint32_t GroupSync::m_inputSession = 0;
uint16_t GroupSync::m_inputSeq = 0;
uint32_t GroupSync::m_inputHistory[GroupSync::INPUT_HISTORY] = { 0 };
uint8_t GroupSync::m_historyCount = 0;
uint16_t GroupSync::m_inputAcked[GROUP_SYNC_MAX_DEVICES] = { 0 };
bool GroupSync::m_shareInput = false;
uint32_t GroupSync::m_lastCaptured = 0;
uint32_t GroupSync::m_lastShared = 0;
uint32_t GroupSync::m_newestPlayAt = 0;
uint32_t GroupSync::m_inputNextSend = 0;
uint32_t GroupSync::m_inputFastUntil = 0;
bool GroupSync::m_inputChain = false;
bool GroupSync::m_inputAckPending = false;
uint32_t GroupSync::m_inputAckAt = 0;
uint32_t GroupSync::m_lastStatsTime = 0;
uint32_t GroupSync::m_statSent = 0;
uint32_t GroupSync::m_statSendFails = 0;
uint32_t GroupSync::m_statRx = 0;
int8_t GroupSync::m_statRssi = 0;

bool GroupSync::pairing()
{
  // without a radio there's nothing to pair with, don't hold the device up
  return m_initialized && m_state != STATE_PAIRED && m_state != STATE_SOLO;
}

void GroupSync::unpair()
{
  // the guests need the click that did this before the group is gone
  flushInputs();
  m_groupId = 0;
  m_index = 0;
  m_groupSize = 0;
  m_state = STATE_CHOOSE;
  m_rejoin = false;
  m_cmdPacket.pending = 0;
  m_schedCmd = CMD_NONE;
  m_ackPending = false;
  m_haveLastCmd = false;
  resetInputs(m_inputSession, 0);
}

void GroupSync::resetInputs(uint32_t session, uint16_t seq)
{
  m_inputSession = session;
  m_inputSeq = seq;
  m_inputHead = 0;
  m_inputCount = 0;
  m_inputState = false;
  m_historyCount = 0;
  memset(m_inputAcked, 0, sizeof(m_inputAcked));
  m_shareInput = false;
  m_inputChain = false;
  m_inputAckPending = false;
}

uint8_t GroupSync::ledSlice()
{
  // menus and pairing draw on the first leds, only modes are sliced
  if (m_state != STATE_PAIRED || Menus::checkInMenu()) {
    return 0;
  }
  return m_index;
}

bool GroupSync::serialize(ByteStream &buffer)
{
  // only a finished pairing is saved
  bool paired = (m_state == STATE_PAIRED || m_state == STATE_CELEBRATE);
  uint8_t flags = (m_state == STATE_SOLO) ? GROUP_FLAG_SOLO : 0;
  return buffer.serialize8(GROUP_SAVE_MARKER) &&
    buffer.serialize32(paired ? m_groupId : 0) &&
    buffer.serialize8(paired ? m_index : 0) &&
    buffer.serialize8(paired ? m_groupSize : 0) &&
    buffer.serialize8(flags) &&
    serializeMembers(buffer, paired);
}

bool GroupSync::serializeMembers(ByteStream &buffer, bool paired)
{
  // the host saves the id of each guest so it knows them when they come back
  if (!paired || m_index != 0) {
    return true;
  }
  for (uint8_t i = 1; i < m_groupSize && i < GROUP_SYNC_MAX_DEVICES; ++i) {
    if (!buffer.serialize32(m_members[i])) {
      return false;
    }
  }
  return true;
}

bool GroupSync::clearSaved()
{
  // read the saved header back and clear only the group in it, nothing that
  // changed since the last save (modes, brightness, flags) gets saved
  ByteStream header;
  if (!Storage::read(0, header) || !header.size()) {
    // nothing saved, nothing to clear
    return true;
  }
  // skip what Modes::saveHeader() writes before the group: the version
  // (major, minor), global flags, brightness and number of modes
  header.resetUnserializer();
  uint8_t skip = 0;
  for (uint8_t i = 0; i < 5; ++i) {
    if (!header.unserialize8(&skip)) {
      return true;
    }
  }
  // marker, group id (4), index, group size, flags
  const uint32_t groupSize = 8;
  uint8_t *group = header.frontUnserializer();
  if (!group || header.size() < (5 + groupSize) || group[0] != GROUP_SAVE_MARKER) {
    // no group saved
    return true;
  }
  // keep the marker, zero the rest which is unpaired and not solo
  memset(group + 1, 0, groupSize - 1);
  // the data changed so the crc has to be recalculated on write
  header.setCRCDirty();
  return Storage::write(0, header);
}

bool GroupSync::unserialize(ByteStream &buffer)
{
  uint8_t marker = 0;
  uint32_t groupId = 0;
  uint8_t index = 0;
  uint8_t groupSize = 0;
  uint8_t flags = 0;
  if (!buffer.unserialize8(&marker) || marker != GROUP_SAVE_MARKER ||
      !buffer.unserialize32(&groupId) || !buffer.unserialize8(&index) ||
      !buffer.unserialize8(&groupSize) || !buffer.unserialize8(&flags)) {
    // nothing saved, stay unpaired
    return false;
  }
  if (flags & GROUP_FLAG_SOLO) {
    // pairing was skipped, the wireless stays off
    m_state = STATE_SOLO;
    return true;
  }
  if (!groupId || index >= GROUP_SYNC_MAX_DEVICES || groupSize > GROUP_SYNC_MAX_DEVICES) {
    return false;
  }
  m_groupId = groupId;
  m_index = index;
  m_groupSize = groupSize;
  memset(m_members, 0, sizeof(m_members));
  if (index == 0) {
    // the host's saved guest ids, an id that's missing stays 0 and is filled
    // in when that guest comes back
    for (uint8_t i = 1; i < groupSize; ++i) {
      if (!buffer.unserialize32(&m_members[i])) {
        break;
      }
    }
  }
  if (index == 0) {
    // the host starts in pairing already hosting its saved group, its guests
    // come back to it and new ones can join, a long click ends pairing
    m_state = STATE_HOSTING;
  } else {
    // a guest asks its host to take it back, the deadline starts once the
    // radio is up in init()
    m_state = STATE_JOINING;
    m_rejoin = true;
  }
  return true;
}

#if GROUP_SYNC_ENABLE == 1

// the broadcast address, every device in range receives it
static const uint8_t s_broadcastAddr[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

// guards the receive queue between the wifi task and the engine
static portMUX_TYPE s_rxLock = portMUX_INITIALIZER_UNLOCKED;

// counts everything the radio hands over and whether sends went out on air,
// these are updated in the wifi task so they're volatile
static volatile uint32_t s_rawRx = 0;
static volatile uint32_t s_rawRxBadLen = 0;
static volatile uint32_t s_txOk = 0;
static volatile uint32_t s_txFail = 0;

// whether a millis() time has been reached, works when millis wraps
static inline bool reached(uint32_t now, uint32_t time)
{
  return (int32_t)(now - time) >= 0;
}

// the ESP-NOW send callback runs in the wifi task once a packet has gone out
static void groupSyncSent(const uint8_t *mac, esp_now_send_status_t status)
{
  if (status == ESP_NOW_SEND_SUCCESS) {
    s_txOk = s_txOk + 1;
  } else {
    s_txFail = s_txFail + 1;
  }
}

// the ESP-NOW receive callback runs in the wifi task
#if ESP_ARDUINO_VERSION_MAJOR >= 3
static void groupSyncReceive(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
  int8_t rssi = (info && info->rx_ctrl) ? (int8_t)info->rx_ctrl->rssi : 0;
  GroupSync::onReceive(data, len, rssi);
}
#else
static void groupSyncReceive(const uint8_t *mac, const uint8_t *data, int len)
{
  GroupSync::onReceive(data, len, 0);
}
#endif

bool GroupSync::init()
{
#if GROUP_SYNC_DEBUG == 1
  // serial is normally only started when checking for the editor, which may
  // be turned off, so start it here for the debug prints
  Serial.begin(SERIAL_BAUD_RATE);
#endif

  // pairing was skipped, leave the wireless off
  if (m_state == STATE_SOLO) {
    return true;
  }

  // the device id is the end of the MAC address, it only has to be unique
  // within a group
  uint8_t mac[6] = { 0 };
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  m_deviceId = ((uint32_t)mac[2] << 24) | ((uint32_t)mac[3] << 16) | ((uint32_t)mac[4] << 8) | mac[5];
  // start the command ids somewhere random so guests don't mistake the first
  // command after the host restarts for one they already ran
  m_cmdSeq = (uint16_t)esp_random();
  // the same for inputs, a guest starts over when this changes
  resetInputs(esp_random(), 0);

  // ESP-NOW runs on the wifi radio in station mode without connecting to any
  // access point, every device has to be on the same channel
  if (!WiFi.mode(WIFI_STA)) {
    return initFailed("wifi mode", 0);
  }
  // the station starts in the background, it must be up before using it
  uint32_t start = millis();
  while (!WiFi.STA.started()) {
    if ((millis() - start) > WIFI_START_TIMEOUT_MS) {
      return initFailed("wifi start", 0);
    }
    delay(10);
  }
  // full transmit power doesn't work on some ESP32-C3 boards, see config
  if (!WiFi.setTxPower(GROUP_SYNC_TX_POWER)) {
    return initFailed("set tx power", 0);
  }

  // ESP-NOW misses broadcasts while the radio is power saving, it can only be
  // turned off when bluetooth isn't running
  esp_err_t err = esp_wifi_set_ps(WIFI_PS_NONE);
  m_powerSaveErr = err;
  err = esp_wifi_set_channel(GROUP_SYNC_CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (err != ESP_OK) {
    return initFailed("set channel", err);
  }
  err = esp_now_init();
  if (err != ESP_OK) {
    return initFailed("esp-now init", err);
  }
  esp_now_register_recv_cb(groupSyncReceive);
  esp_now_register_send_cb(groupSyncSent);

  // sending to the broadcast address needs it added as a peer
  esp_now_peer_info_t peer;
  memset(&peer, 0, sizeof(peer));
  memcpy(peer.peer_addr, s_broadcastAddr, sizeof(s_broadcastAddr));
  peer.channel = 0; // the current channel
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  err = esp_now_add_peer(&peer);
  if (err != ESP_OK) {
    esp_now_deinit();
    return initFailed("add peer", err);
  }

  m_initError = nullptr;
  m_initialized = true;
  if (m_state == STATE_HOSTING) {
    // a saved host, its guests were loaded with the group
    m_members[0] = m_deviceId;
    m_nextPairSend = millis();
  } else if (m_state == STATE_JOINING) {
    // a saved guest asking its host to take it back
    m_joinDeadline = millis() + JOIN_TIMEOUT_MS;
  }
  return true;
}

bool GroupSync::initFailed(const char *step, int err)
{
  // remembered so the debug stats can show why sync isn't running, engine
  // logging is usually off on the device
  m_initError = step;
  m_initErrorCode = err;
  WiFi.mode(WIFI_OFF);
  return false;
}

void GroupSync::cleanup()
{
  if (!m_initialized) {
    return;
  }
  flushInputs();
  esp_now_deinit();
  WiFi.mode(WIFI_OFF);
  m_initialized = false;
}

void GroupSync::onReceive(const uint8_t *data, int len, int8_t rssi)
{
  s_rawRx = s_rawRx + 1;
  if (!data || len != (int)sizeof(Packet)) {
    s_rawRxBadLen = s_rawRxBadLen + 1;
    return;
  }
  const uint8_t queueSize = sizeof(m_rxQueue) / sizeof(m_rxQueue[0]);
  portENTER_CRITICAL(&s_rxLock);
  // drop the oldest if it's full
  if (m_rxCount == queueSize) {
    m_rxHead = (m_rxHead + 1) % queueSize;
    m_rxCount--;
  }
  uint8_t slot = (m_rxHead + m_rxCount) % queueSize;
  memcpy(&m_rxQueue[slot].packet, data, sizeof(Packet));
  m_rxQueue[slot].rssi = rssi;
  m_rxCount++;
  portEXIT_CRITICAL(&s_rxLock);
}

bool GroupSync::popReceived(Received &out)
{
  const uint8_t queueSize = sizeof(m_rxQueue) / sizeof(m_rxQueue[0]);
  bool found = false;
  portENTER_CRITICAL(&s_rxLock);
  if (m_rxCount) {
    out = m_rxQueue[m_rxHead];
    m_rxHead = (m_rxHead + 1) % queueSize;
    m_rxCount--;
    found = true;
  }
  portEXIT_CRITICAL(&s_rxLock);
  return found;
}

void GroupSync::update()
{
  uint32_t now = millis();
#if GROUP_SYNC_DEBUG == 1
  if ((now - m_lastStatsTime) >= STATS_INTERVAL_MS) {
    m_lastStatsTime = now;
    printStats();
  }
#endif

  if (!m_initialized) {
    return;
  }

  // power saving can't be turned off while bluetooth is running, keep trying
  // until it shuts down (or the editor is done with it)
  if (m_powerSaveErr != ESP_OK) {
    static uint32_t lastTry = 0;
    if ((now - lastTry) >= 1000) {
      lastTry = now;
      m_powerSaveErr = esp_wifi_set_ps(WIFI_PS_NONE);
    }
  }

  // handle everything that arrived since last tick
  Received rx;
  while (popReceived(rx)) {
    handlePacket(rx);
  }

  // pairing: a guest that wasn't answered in time gives up
  if (m_state == STATE_JOINING && reached(now, m_joinDeadline)) {
    failJoin();
  }

  // pairing: the host advertises the group, a guest asks to join the host it
  // heard (it waits until it has heard one) or its saved host
  if ((m_state == STATE_HOSTING || (m_state == STATE_JOINING && m_groupId)) && reached(now, m_nextPairSend)) {
    m_nextPairSend = now + jitter(PAIR_SEND_INTERVAL_MS, PAIR_SEND_JITTER_MS);
    Packet p;
    initPacket(p, (m_state == STATE_HOSTING) ? PACKET_BEACON : PACKET_JOIN);
    send(p);
  }

  // run a command once its delay is up
  if (m_schedCmd != CMD_NONE && reached(now, m_schedAt)) {
    Command cmd = m_schedCmd;
    m_schedCmd = CMD_NONE;
    runCommand(cmd, m_schedArg);
  }

  // guest: answer the host
  if (m_ackPending && reached(now, m_ackAt)) {
    m_ackPending = false;
    Packet p;
    initPacket(p, PACKET_ACK);
    p.seq = m_ackSeq;
    send(p);
  }

  // host: keep sending the command until every guest has answered, there is
  // no giving up, only a newer command replaces it
  if (m_cmdPacket.pending && reached(now, m_cmdNextSend)) {
    m_cmdNextSend = now + jitter(CMD_SPACING_MS, CMD_JITTER_MS);
    // the delay counts down so every guest runs it at the same moment
    m_cmdPacket.delayMs = reached(now, m_cmdRunAt) ? 0 : (uint16_t)(m_cmdRunAt - now);
    if (m_cmdPacket.command == CMD_SET_MODE && Modes::numModes()) {
      // the mode may have changed since the first send
      m_cmdPacket.arg = Modes::curModeIndex();
    }
    send(m_cmdPacket);
  }

  // guest: tell the host which inputs arrived
  if (m_inputAckPending && reached(now, m_inputAckAt)) {
    sendInputAck();
  }

  // host: send the button inputs until every guest has them
  sendInputs();
}

bool GroupSync::linked()
{
  return m_initialized && m_state == STATE_PAIRED && m_groupId && m_groupSize > 1;
}

bool GroupSync::pollButton(bool pressed, uint32_t &lateTicks)
{
  const bool changed = (pressed != m_lastPhysical);
  m_lastPhysical = pressed;
  lateTicks = 0;
  if (!linked()) {
    // not in a group, the button works like normal
    m_inputState = (m_index == 0) && pressed;
    return pressed;
  }
  if (m_index == 0) {
    // the host plays back its own button at the same time as the guests
    if (changed) {
      captureInput(pressed);
    }
    playInput(lateTicks);
    return m_inputState;
  }
  if (changed && !pressed) {
    // if the host disappeared in the middle of a hold then clicking the
    // guest's own button lets go of it
    m_inputState = false;
  }
  playInput(lateTicks);
  return m_inputState || pressed;
}

void GroupSync::captureInput(bool pressed)
{
  const uint32_t now = Time::getCurtime();
  const uint32_t playAt = now + INPUT_DELAY_TICKS;
  queueInput(pressed, true, now - m_lastCaptured, playAt);
  m_lastCaptured = now;
  if (pressed) {
    // the editor menu is only open on the host, its clicks aren't for the
    // guests. A release always goes the same way as its press
    m_shareInput = !(Menus::checkInMenu() && Menus::curMenuID() == MENU_EDITOR_CONNECTION);
  }
  if (!m_shareInput) {
    return;
  }
  m_inputSeq++;
  m_inputHistory[m_inputSeq % INPUT_HISTORY] =
    ((now - m_lastShared) & ~INPUT_PRESSED) | (pressed ? INPUT_PRESSED : 0);
  if (m_historyCount < INPUT_HISTORY) {
    m_historyCount++;
  }
  m_lastShared = now;
  m_newestPlayAt = playAt;
  // send it right away
  m_inputNextSend = millis();
  m_inputFastUntil = m_inputNextSend + INPUT_FAST_MS;
}

bool GroupSync::queueInput(bool pressed, bool chained, uint32_t delta, uint32_t playAt)
{
  if (m_inputCount >= INPUT_QUEUE_SIZE) {
    return false;
  }
  QueuedInput &in = m_inputQueue[(m_inputHead + m_inputCount) % INPUT_QUEUE_SIZE];
  in.pressed = pressed;
  in.chained = chained;
  in.delta = delta;
  in.playAt = playAt;
  m_inputCount++;
  return true;
}

void GroupSync::playInput(uint32_t &lateTicks)
{
  // at most one each tick so the button sees every change
  if (!m_inputCount) {
    return;
  }
  const uint32_t now = Time::getCurtime();
  const QueuedInput &in = m_inputQueue[m_inputHead];
  uint32_t due = in.playAt;
  if (in.chained) {
    if (!in.pressed || in.delta <= INPUT_CHAIN_TICKS) {
      // holds and quick clicks are timed from the input before them so their
      // durations are exact no matter how long the packets took
      due = m_lastPlayed + in.delta;
    } else if (!reached(due, m_lastPlayed + INPUT_CHAIN_TICKS)) {
      // running behind, catch up but keep separate clicks separate
      due = m_lastPlayed + INPUT_CHAIN_TICKS;
    }
  }
  if (!reached(now, due)) {
    return;
  }
  if (!in.pressed) {
    lateTicks = now - due;
  }
  m_inputState = in.pressed;
  m_lastPlayed = now;
  m_inputHead = (m_inputHead + 1) % INPUT_QUEUE_SIZE;
  m_inputCount--;
}

uint16_t GroupSync::pendingInputs()
{
  // a bit for each guest that doesn't have the newest input
  uint16_t pending = 0;
  if (!m_historyCount) {
    return pending;
  }
  for (uint8_t i = 1; i < m_groupSize && i < GROUP_SYNC_MAX_DEVICES; ++i) {
    if (m_inputAcked[i] != m_inputSeq) {
      pending |= (1 << i);
    }
  }
  return pending;
}

void GroupSync::sendInputs()
{
  const uint32_t now = millis();
  if (!linked() || m_index != 0 || !reached(now, m_inputNextSend)) {
    return;
  }
  const uint16_t pending = pendingInputs();
  if (!pending) {
    return;
  }
  // fast at first so it arrives before it's time to play it, then slow down
  // because a guest that's still missing it is probably off or out of range
  m_inputNextSend = now + (reached(now, m_inputFastUntil) ?
    jitter(INPUT_SLOW_SPACING_MS, INPUT_SLOW_JITTER_MS) : jitter(INPUT_SPACING_MS, INPUT_JITTER_MS));
  Packet p;
  initPacket(p, PACKET_INPUT);
  p.seq = m_inputSeq;
  p.pending = pending;
  const uint32_t curtime = Time::getCurtime();
  p.delayMs = reached(curtime, m_newestPlayAt) ? 0 : (uint16_t)(((m_newestPlayAt - curtime) * 1000) / DEFAULT_TICKRATE);
  p.numInputs = m_historyCount;
  for (uint8_t i = 0; i < m_historyCount; ++i) {
    // oldest first
    uint16_t seq = m_inputSeq - (m_historyCount - 1) + i;
    p.inputs[i] = m_inputHistory[seq % INPUT_HISTORY];
  }
  send(p);
}

void GroupSync::handleInputs(const Packet &p)
{
  // only a guest that's done pairing, if the end of pairing didn't get
  // through yet the host keeps sending these until it does
  if (!m_index || (m_state != STATE_CELEBRATE && m_state != STATE_PAIRED) ||
      !(p.pending & (1 << m_index)) || !p.numInputs || p.numInputs > INPUT_HISTORY) {
    return;
  }
  m_groupSize = p.groupSize;
  if (p.inputSession != m_inputSession) {
    // the host restarted
    resetInputs(p.inputSession, 0);
  }
  // when the newest input plays, go back from there to the oldest
  uint32_t playAt = Time::getCurtime() + MS_TO_TICKS(p.delayMs);
  for (uint8_t i = 1; i < p.numInputs; ++i) {
    playAt -= (p.inputs[i] & ~INPUT_PRESSED);
  }
  for (uint8_t i = 0; i < p.numInputs; ++i) {
    const uint16_t seq = p.seq - (p.numInputs - 1) + i;
    const uint32_t delta = p.inputs[i] & ~INPUT_PRESSED;
    if (i > 0) {
      playAt += delta;
    }
    if ((int16_t)(seq - m_inputSeq) <= 0) {
      // already have this one
      continue;
    }
    const bool chained = m_inputChain && seq == (uint16_t)(m_inputSeq + 1);
    if (!queueInput((p.inputs[i] & INPUT_PRESSED) != 0, chained, delta, playAt)) {
      // no room, the host sends the rest again
      break;
    }
    m_inputSeq = seq;
    m_inputChain = true;
  }
  if (!m_inputAckPending) {
    m_inputAckPending = true;
    m_inputAckAt = millis() + (esp_random() % (ACK_JITTER_MS + 1));
  }
}

void GroupSync::sendInputAck()
{
  m_inputAckPending = false;
  Packet p;
  initPacket(p, PACKET_INPUT_ACK);
  p.seq = m_inputSeq;
  send(p);
}

void GroupSync::flushInputs()
{
  // the radio is about to turn off or the group is about to be forgotten, make
  // sure the click that did it (going to sleep for example) reaches everyone
  if (!linked()) {
    return;
  }
  if (m_index != 0) {
    if (m_inputAckPending) {
      sendInputAck();
      // sending happens in the background
      delay(INPUT_FLUSH_SEND_MS);
    }
    return;
  }
  const uint32_t deadline = millis() + INPUT_FLUSH_MS;
  m_inputFastUntil = deadline;
  while (pendingInputs() && !reached(millis(), deadline)) {
    Received rx;
    while (popReceived(rx)) {
      handlePacket(rx);
    }
    sendInputs();
    delay(1);
  }
}

void GroupSync::handlePacket(const Received &rx)
{
  const Packet &p = rx.packet;
  if (p.magic != GROUP_SYNC_MAGIC || p.version != GROUP_SYNC_VERSION || p.senderId == m_deviceId) {
    return;
  }
  m_statRx++;
  m_statRssi = rx.rssi;
  switch (p.type) {
  case PACKET_BEACON:
    if (m_state == STATE_JOINING && !m_rejoin && !m_groupId) {
      // join the first host heard
      m_groupId = p.groupId;
#if GROUP_SYNC_DEBUG == 1
      Serial.printf("[sync] found host %08lx group %08lx, joining\n", (unsigned long)p.senderId, (unsigned long)p.groupId);
#endif
    } else if (m_state == STATE_JOINED && p.groupId == m_groupId) {
      // more guests may join after this one
      m_groupSize = p.groupSize;
    }
    break;
  case PACKET_JOIN:
    {
      // only the host of this group answers, while pairing or after
      if (m_index != 0 || !m_groupId || p.groupId != m_groupId ||
          (m_state != STATE_HOSTING && m_state != STATE_PAIRED)) {
        break;
      }
      // a guest that was in the group before is known by its id, whether it
      // asks to come back or joins like it's new
      uint8_t index = 0;
      for (uint8_t i = 1; i < m_groupSize; ++i) {
        if (m_members[i] == p.senderId) {
          index = i;
          break;
        }
      }
      // a guest coming back to a spot the host has no id for
      if (!index && p.senderIndex && p.senderIndex < m_groupSize && !m_members[p.senderIndex]) {
        index = p.senderIndex;
        m_members[index] = p.senderId;
      }
      if (!index) {
        // a new guest, only while pairing and if there's room
        if (m_state != STATE_HOSTING || m_groupSize >= GROUP_SYNC_MAX_DEVICES) {
#if GROUP_SYNC_DEBUG == 1
          Serial.printf("[sync] join from %08lx ignored (%s)\n", (unsigned long)p.senderId,
            (m_state != STATE_HOSTING) ? "not pairing" : "group full");
#endif
          break;
        }
        index = m_groupSize;
        m_members[m_groupSize++] = p.senderId;
      }
      if (m_state == STATE_HOSTING) {
        m_flashUntil = millis() + JOIN_FLASH_MS;
      }
#if GROUP_SYNC_DEBUG == 1
      Serial.printf("[sync] join from %08lx (had index %u), answered index %u\n",
        (unsigned long)p.senderId, p.senderIndex, index);
#endif
      Packet ack;
      initPacket(ack, PACKET_JOIN_ACK);
      ack.arg = p.senderId;
      ack.targetIndex = index;
      // still pairing: the guest waits for the host's long click like the rest
      ack.command = (m_state == STATE_HOSTING) ? 1 : 0;
      // the guest only plays inputs after this one
      ack.seq = m_inputSeq;
      send(ack);
      if (m_state == STATE_PAIRED && Modes::load() && Modes::numModes()) {
        // it could be on any mode, put it on the same one as the group
        sendCommand(CMD_SET_MODE, Modes::curModeIndex());
      }
    }
    break;
  case PACKET_JOIN_ACK:
    if (m_state != STATE_JOINING || !m_groupId || p.groupId != m_groupId || p.arg != m_deviceId ||
        !p.targetIndex || p.targetIndex >= GROUP_SYNC_MAX_DEVICES) {
      break;
    }
    m_groupSize = p.groupSize;
    m_index = p.targetIndex;
    m_rejoin = false;
    // skip the inputs from before joining
    resetInputs(p.inputSession, p.seq);
#if GROUP_SYNC_DEBUG == 1
    Serial.printf("[sync] joined as index %u of %u%s\n", m_index, m_groupSize,
      p.command ? ", waiting for the host" : "");
#endif
    if (p.command) {
      // the host is still pairing, wait for its long click with the rest
      m_state = STATE_JOINED;
    } else {
      // the host is already running, back in right away
      finishPairing(true);
    }
    break;
  case PACKET_COMMAND:
    if (m_groupId && p.groupId == m_groupId) {
      handleCommand(p);
    }
    break;
  case PACKET_ACK:
    // only the host sends commands
    if (m_index == 0 && m_groupId && p.groupId == m_groupId && m_cmdPacket.pending &&
        p.seq == m_cmdPacket.seq && p.senderIndex < GROUP_SYNC_MAX_DEVICES) {
      m_cmdPacket.pending &= ~(1 << p.senderIndex);
#if GROUP_SYNC_DEBUG == 1
      if (!m_cmdPacket.pending) {
        Serial.printf("[sync] command %u seq:%u heard by every guest\n", m_cmdPacket.command, m_cmdPacket.seq);
      }
#endif
    }
    break;
  case PACKET_INPUT:
    if (m_groupId && p.groupId == m_groupId) {
      handleInputs(p);
    }
    break;
  case PACKET_INPUT_ACK:
    // only the host sends inputs
    if (m_index == 0 && m_groupId && p.groupId == m_groupId && p.inputSession == m_inputSession &&
        p.senderIndex && p.senderIndex < GROUP_SYNC_MAX_DEVICES) {
      m_inputAcked[p.senderIndex] = p.seq;
    }
    break;
  default:
    break;
  }
}

void GroupSync::handleCommand(const Packet &p)
{
  // only a guest that has its place in the group
  if (!m_index || (m_state != STATE_JOINED && m_state != STATE_CELEBRATE && m_state != STATE_PAIRED)) {
    return;
  }
  // the host already heard from this guest
  if (!(p.pending & (1 << m_index))) {
    return;
  }
  m_groupSize = p.groupSize;
  uint32_t now = millis();
  // the host resends each command, only run it the first time
  if (!m_haveLastCmd || p.seq != m_lastCmdSeq) {
    m_haveLastCmd = true;
    m_lastCmdSeq = p.seq;
    m_schedCmd = (Command)p.command;
    m_schedArg = p.arg;
    m_schedAt = now + p.delayMs;
#if GROUP_SYNC_DEBUG == 1
    Serial.printf("[sync] command %u arg:%lu seq:%u in %ums\n", p.command, (unsigned long)p.arg, p.seq, p.delayMs);
#endif
  }
  // answer each copy for as long as the host still wants to hear from us
  if (!m_ackPending || m_ackSeq != p.seq) {
    m_ackPending = true;
    m_ackSeq = p.seq;
    m_ackAt = now + (esp_random() % (ACK_JITTER_MS + 1));
  }
}

void GroupSync::runCommand(Command cmd, uint32_t arg)
{
  switch (cmd) {
  case CMD_PAIR_DONE:
    if (pairing()) {
      finishPairing(true);
    }
    break;
  case CMD_SET_MODE:
    {
      // the host only sends this after pairing, if the end of pairing never
      // got through then this means it's over
      if (pairing()) {
        finishPairing(false);
      }
      if (Menus::checkInMenu() || !Modes::load() || !Modes::numModes()) {
        break;
      }
      // the host's mode list could be longer than this one
      uint8_t modeIndex = arg % Modes::numModes();
      if (modeIndex != Modes::curModeIndex()) {
        Modes::setCurMode(modeIndex);
      }
    }
    break;
  default:
    break;
  }
}

void GroupSync::sendCommand(Command cmd, uint32_t arg, uint16_t delayMs)
{
  if (!m_initialized || m_index != 0) {
    return;
  }
  uint32_t now = millis();
  // a new command replaces the last one
  initPacket(m_cmdPacket, PACKET_COMMAND);
  m_cmdPacket.seq = ++m_cmdSeq;
  m_cmdPacket.command = cmd;
  m_cmdPacket.arg = arg;
  // a bit for each guest
  for (uint8_t i = 1; i < m_groupSize && i < GROUP_SYNC_MAX_DEVICES; ++i) {
    m_cmdPacket.pending |= (1 << i);
  }
  m_cmdNextSend = now;
  m_cmdRunAt = now + delayMs;
  // the host runs it too
  m_schedCmd = cmd;
  m_schedArg = arg;
  m_schedAt = m_cmdRunAt;
#if GROUP_SYNC_DEBUG == 1
  Serial.printf("[sync] sending command %u arg:%lu seq:%u to 0x%04x\n", cmd, (unsigned long)arg,
    m_cmdPacket.seq, m_cmdPacket.pending);
#endif
}

void GroupSync::finishPairing(bool celebrate)
{
  m_state = celebrate ? STATE_CELEBRATE : STATE_PAIRED;
  m_celebrateStart = millis();
  // the modes must be loaded first or the header saves zero modes
  Modes::load();
  Modes::saveHeader();
#if GROUP_SYNC_DEBUG == 1
  Serial.printf("[sync] paired: group %08lx index %u of %u\n", (unsigned long)m_groupId, m_index, m_groupSize);
#endif
}

void GroupSync::becomeHost()
{
  do {
    m_groupId = esp_random();
  } while (!m_groupId);
  m_index = 0;
  m_rejoin = false;
  memset(m_members, 0, sizeof(m_members));
  m_members[0] = m_deviceId;
  m_groupSize = 1;
  resetInputs(esp_random(), 0);
  m_state = STATE_HOSTING;
  m_nextPairSend = millis();
#if GROUP_SYNC_DEBUG == 1
  Serial.printf("[sync] hosting group %08lx\n", (unsigned long)m_groupId);
#endif
}

void GroupSync::startJoining()
{
  // a fresh join, look for a host
  m_groupId = 0;
  m_index = 0;
  m_rejoin = false;
  m_state = STATE_JOINING;
  m_joinDeadline = millis() + JOIN_TIMEOUT_MS;
}

void GroupSync::failJoin()
{
#if GROUP_SYNC_DEBUG == 1
  Serial.printf("[sync] %s failed, nobody answered\n", m_rejoin ? "rejoin" : "join");
#endif
  // back to the start of pairing, the saved group (if any) is kept until
  // pairing again or going solo so the next turn on tries again
  m_groupId = 0;
  m_index = 0;
  m_groupSize = 0;
  m_rejoin = false;
  m_state = STATE_CHOOSE;
  m_failUntil = millis() + JOIN_FAIL_FLASH_MS;
}

void GroupSync::goSolo()
{
#if GROUP_SYNC_DEBUG == 1
  Serial.printf("[sync] pairing skipped, solo with the wireless off\n");
#endif
  unpair();
  m_state = STATE_SOLO;
  // the modes must be loaded first or the header saves zero modes
  Modes::load();
  Modes::saveHeader();
  cleanup();
}

void GroupSync::runPairing()
{
#if BLUETOOTH_ENABLE == 1
  // bluetooth stops the radio from listening well, the editor can wait
  Bluetooth::cleanup();
#endif
  uint32_t now = millis();
  // while the button is held show what letting go will do, it changes once
  // the hold becomes a long click (the engine turns the leds off once the
  // hold reaches the sleep threshold). The hold from waking up isn't a click
  bool held = g_pButton->isPressed() && g_pButton->releaseCount() > 0;
  bool longHold = held && g_pButton->holdDuration() > SHORT_CLICK_THRESHOLD_TICKS;
  // pop when the hold first becomes a long click, only where a long click
  // does something
  bool longActs = (m_state == STATE_CHOOSE || m_state == STATE_HOSTING || m_state == STATE_JOINING);
  bool pop = longActs && longHold &&
    g_pButton->holdDuration() <= (SHORT_CLICK_THRESHOLD_TICKS + MS_TO_TICKS(LONG_CLICK_POP_MS));
  Leds::clearAll();
  switch (m_state) {
  case STATE_CHOOSE:
    // long click to host, short click to join
    if (g_pButton->onLongClick()) {
      becomeHost();
    } else if (g_pButton->onShortClick()) {
      startJoining();
    }
    if (longHold) {
      showHost();
    } else if (held) {
      showGuest();
    } else if (!reached(now, m_failUntil)) {
      // couldn't join
      Leds::blinkAll(100, 100, PAIR_COL_FAIL);
    } else {
      // ready to pair
      Leds::blinkAll(500, 500, PAIR_COL_READY);
    }
    break;
  case STATE_HOSTING:
    if (g_pButton->onLongClick()) {
      if (m_groupSize < 2) {
        // nobody joined, it's a group of one
        finishPairing(true);
        break;
      }
      // stop taking guests and end pairing everywhere at the same moment
      m_state = STATE_JOINED;
      sendCommand(CMD_PAIR_DONE, 0, PAIR_DONE_DELAY_MS);
    }
    if (longHold) {
      // letting go ends pairing
      Leds::setAll(PAIR_COL_DONE);
    } else if (!reached(now, m_flashUntil)) {
      // a guest just joined
      Leds::setAll(PAIR_COL_JOINED_FLASH);
    } else {
      showHost();
    }
    break;
  case STATE_JOINING:
    // changed their mind, host instead
    if (g_pButton->onLongClick()) {
      becomeHost();
      break;
    }
    if (longHold) {
      showHost();
    } else {
      // top led blinks while looking for a host
      Leds::blinkIndex(LED_0, 250, 250, PAIR_COL_GUEST);
    }
    break;
  case STATE_JOINED:
    // the host or a guest waiting for pairing to end
    if (m_index == 0) {
      showHost();
    } else {
      showGuest();
    }
    break;
  case STATE_CELEBRATE:
    {
      // every device started at the same moment so the wave lines up
      uint32_t step = (now - m_celebrateStart) / CELEBRATE_STEP_MS;
      uint32_t waveLeds = (uint32_t)(m_groupSize ? m_groupSize : 1) * GROUP_SYNC_PHYSICAL_LEDS;
      if (step >= (waveLeds * CELEBRATE_PASSES)) {
        m_state = STATE_PAIRED;
        if (m_index == 0 && m_groupSize > 1 && Modes::load() && Modes::numModes()) {
          // the host tells every guest which mode to be on, guests that
          // stayed on from before could be on any mode
          sendCommand(CMD_SET_MODE, Modes::curModeIndex());
        }
        break;
      }
      // the led of the group lit this step, light it if it's one of ours
      uint32_t lit = step % waveLeds;
      uint32_t first = (uint32_t)m_index * GROUP_SYNC_PHYSICAL_LEDS;
      if (lit >= first && lit < (first + GROUP_SYNC_PHYSICAL_LEDS)) {
        Leds::setIndex((LedPos)(lit - first), PAIR_COL_WAVE);
      }
    }
    break;
  default:
    break;
  }
  if (pop) {
    // brighten whatever the long click look is for a moment
    for (LedPos pos = LED_0; pos <= LED_1; ++pos) {
      RGBColor col = Leds::getLed(pos);
      uint16_t r = col.red * LONG_CLICK_POP_SCALE;
      uint16_t g = col.green * LONG_CLICK_POP_SCALE;
      uint16_t b = col.blue * LONG_CLICK_POP_SCALE;
      Leds::setIndex(pos, RGBColor(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b));
    }
  }
}

void GroupSync::showHost()
{
  // both leds on
  Leds::setAll(PAIR_COL_HOST);
}

void GroupSync::showGuest()
{
  // top led on and the tip dim
  Leds::setIndex(LED_0, PAIR_COL_GUEST);
  Leds::setIndex(LED_1, PAIR_COL_GUEST_TIP);
}

void GroupSync::initPacket(Packet &p, PacketType type)
{
  memset(&p, 0, sizeof(p));
  p.magic = GROUP_SYNC_MAGIC;
  p.version = GROUP_SYNC_VERSION;
  p.type = type;
  p.groupId = m_groupId;
  p.senderId = m_deviceId;
  p.senderIndex = m_index;
  p.groupSize = m_groupSize;
  p.inputSession = m_inputSession;
}

void GroupSync::send(const Packet &p)
{
  esp_err_t err = esp_now_send(s_broadcastAddr, (const uint8_t *)&p, sizeof(p));
  if (err == ESP_OK) {
    m_statSent++;
  } else {
    m_statSendFails++;
  }
}

uint32_t GroupSync::jitter(uint32_t base, uint32_t range)
{
  // base +/- range
  return base - range + (esp_random() % (range * 2 + 1));
}

void GroupSync::printStats()
{
  // NOTE: this prints even in the editor menu, which plugging into a computer
  //       opens, so a device on USB can report what it hears. Don't connect
  //       the editor while these prints are enabled, they'll confuse it
  if (m_state == STATE_SOLO) {
    Serial.printf("[sync] solo, wireless off\n");
    return;
  }
  if (!m_initialized) {
    Serial.printf("[sync] not running, failed at: %s (err 0x%x) free heap:%lu\n",
      m_initError ? m_initError : "not started", m_initErrorCode, (unsigned long)ESP.getFreeHeap());
    return;
  }
  // sent/sendfail: queued or refused by esp_now_send
  // onair/airfail: reported by the radio once the packet went out (or didn't)
  // heard: everything the radio received, badlen: wrong size so not ours
  // rx: valid group sync packets from other devices
  static const char *stateNames[] = { "choose", "hosting", "joining", "joined", "celebrate", "paired", "solo" };
  wifi_ps_type_t ps = WIFI_PS_NONE;
  esp_wifi_get_ps(&ps);
  Serial.printf("[sync] id:%08lx %s group:%08lx index:%u/%u mode:%u/%u waiting:0x%04x input:%u inputwaiting:0x%04x sent:%lu sendfail:%lu onair:%lu airfail:%lu heard:%lu badlen:%lu rx:%lu rssi:%d ps:%d\n",
    (unsigned long)m_deviceId, stateNames[m_state], (unsigned long)m_groupId, m_index, m_groupSize,
    Modes::curModeIndex(), Modes::numModes(), m_cmdPacket.pending,
    m_inputSeq, (m_index == 0) ? pendingInputs() : 0,
    (unsigned long)m_statSent, (unsigned long)m_statSendFails,
    (unsigned long)s_txOk, (unsigned long)s_txFail,
    (unsigned long)s_rawRx, (unsigned long)s_rawRxBadLen,
    (unsigned long)m_statRx, m_statRssi, (int)ps);
}

#else // GROUP_SYNC_ENABLE == 0

bool GroupSync::init() { return true; }
void GroupSync::cleanup() {}
void GroupSync::update() {}
void GroupSync::runPairing() {}
void GroupSync::flushInputs() {}
bool GroupSync::pollButton(bool pressed, uint32_t &lateTicks) { lateTicks = 0; return pressed; }
void GroupSync::goSolo() {}
void GroupSync::sendCommand(Command, uint32_t, uint16_t) {}
void GroupSync::onReceive(const uint8_t *, int, int8_t) {}

#endif
