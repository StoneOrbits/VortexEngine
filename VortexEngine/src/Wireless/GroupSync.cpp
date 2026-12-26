#include "GroupSync.h"

#include "../Serial/ByteStream.h"
#include "../Serial/Serial.h"
#include "../Storage/Storage.h"
#include "../Wireless/Bluetooth.h"
#include "../Buttons/Button.h"
#include "../Time/Timings.h"
#include "../Menus/Menus.h"
#include "../Modes/Modes.h"
#include "../Leds/Leds.h"
#include "../Behaviours/Behaviours.h"
#include "../Log/Log.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#if GROUP_SYNC_ENABLE == 1
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>
#endif

// identifies a group sync packet ('VS') and the version of the packet layout
#define GROUP_SYNC_MAGIC            0x5356
#define GROUP_SYNC_VERSION          2

// marks the saved group in the global storage, followed by flags
#define GROUP_SAVE_MARKER           0x49
// the saved flags
#define GROUP_FLAG_SOLO             0x01
#define GROUP_FLAG_SHARE_MODES      0x02

// pairing: how often the host sends its beacon and a guest asks to join
#define PAIR_SEND_INTERVAL_MS       100
#define PAIR_SEND_JITTER_MS         30
// how often a running host sends its beacon while it has inactive guests
#define INACTIVE_BEACON_MS          500
#define INACTIVE_BEACON_JITTER_MS   100
// pairing: how long a saved host pings its guests when it turns on, the ones
// that don't answer are marked inactive, and how often it sends the ping
#define PING_TIME_MS                2000
#define PING_SPACING_MS             25
#define PING_JITTER_MS              10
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
// commands: how long the host keeps sending a command to guests that don't
// answer before it marks them inactive, must be longer than any command's delay
#define CMD_TIMEOUT_MS              2000
// commands: guests wait up to this long before answering so they don't all
// answer at the exact same moment
#define ACK_JITTER_MS               10
// modes: how often the host resends a chunk the guest didn't answer
#define MODES_SPACING_MS            25
#define MODES_JITTER_MS             10
// modes: how long the guest has to answer before it's marked inactive, and how
// long for the last chunk because it saves all of the modes before answering
#define MODES_TIMEOUT_MS            2000
#define MODES_SAVE_TIMEOUT_MS       6000
// modes: the largest list a guest accepts
#define MODES_MAX_SIZE              8192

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
int GroupSync::m_powerSaveErr = 0;
uint32_t GroupSync::m_deviceId = 0;
uint32_t GroupSync::m_groupId = 0;
uint8_t GroupSync::m_index = 0;
uint8_t GroupSync::m_groupSize = 0;
GroupSync::State GroupSync::m_state = GroupSync::STATE_CHOOSE;
uint32_t GroupSync::m_members[GROUP_SYNC_MAX_DEVICES] = { 0 };
uint16_t GroupSync::m_active = 0;
bool GroupSync::m_pinging = false;
bool GroupSync::m_pingStarted = false;
uint32_t GroupSync::m_pingUntil = 0;
bool GroupSync::m_pongPending = false;
uint32_t GroupSync::m_pongAt = 0;
bool GroupSync::m_rejoin = false;
bool GroupSync::m_hostRunning = false;
uint32_t GroupSync::m_joinDeadline = 0;
uint32_t GroupSync::m_failUntil = 0;
uint32_t GroupSync::m_nextPairSend = 0;
uint32_t GroupSync::m_flashUntil = 0;
uint32_t GroupSync::m_celebrateStart = 0;
GroupSync::Packet GroupSync::m_cmdPacket;
uint32_t GroupSync::m_cmdNextSend = 0;
uint32_t GroupSync::m_cmdUntil = 0;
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
uint8_t GroupSync::m_lastModeIndex = 0xFF;
bool GroupSync::m_shareModes = false;
uint16_t GroupSync::m_needModes = 0;
uint16_t GroupSync::m_forceModes = 0;
uint8_t GroupSync::m_txIndex = 0;
ByteStream GroupSync::m_txModes;
uint32_t GroupSync::m_txOffset = 0;
uint16_t GroupSync::m_txSeq = 0;
uint32_t GroupSync::m_txNextSend = 0;
uint32_t GroupSync::m_txUntil = 0;
uint32_t GroupSync::m_modesCrc = 0;
uint8_t *GroupSync::m_rxModes = nullptr;
uint32_t GroupSync::m_rxTotal = 0;
uint32_t GroupSync::m_rxOffset = 0;
uint16_t GroupSync::m_rxSeq = 0;
bool GroupSync::m_haveRxSeq = false;
bool GroupSync::m_rxFailed = false;
#if LOGGING_LEVEL > 2
const char *GroupSync::m_initError = nullptr;
int GroupSync::m_initErrorCode = 0;
uint32_t GroupSync::m_lastStatsTime = 0;
uint32_t GroupSync::m_statSent = 0;
uint32_t GroupSync::m_statSendFails = 0;
uint32_t GroupSync::m_statRx = 0;
int8_t GroupSync::m_statRssi = 0;
#endif

bool GroupSync::pairing()
{
  // without a radio there's nothing to pair with, don't hold the device up
  return m_initialized && m_state != STATE_PAIRED && m_state != STATE_SOLO;
}

void GroupSync::unpair()
{
  m_groupId = 0;
  m_index = 0;
  m_groupSize = 0;
  m_state = STATE_CHOOSE;
  m_rejoin = false;
  m_active = 0;
  m_pinging = false;
  m_pongPending = false;
  m_cmdPacket.pending = 0;
  m_schedCmd = CMD_NONE;
  m_ackPending = false;
  m_haveLastCmd = false;
  m_lastModeIndex = 0xFF;
  holdModes();
  m_modesCrc = 0;
  m_haveRxSeq = false;
}

void GroupSync::holdModes()
{
  m_shareModes = false;
  m_needModes = 0;
  m_forceModes = 0;
  m_txIndex = 0;
  m_txModes.clear();
}

void GroupSync::shareModes()
{
  if (m_index != 0) {
    // the editor is plugged into a guest, only this device changes. Forget the
    // host's list so the guest gets it back the next time it joins
    m_modesCrc = 0;
    return;
  }
  holdModes();
  if (m_groupId && m_groupSize > 1) {
    m_shareModes = true;
    m_needModes = guestBits();
    m_forceModes = m_needModes;
  }
}

uint16_t GroupSync::guestBits()
{
  // a bit for every guest in the group, active or not
  uint16_t bits = 0;
  for (uint8_t i = 1; i < m_groupSize && i < GROUP_SYNC_MAX_DEVICES; ++i) {
    bits |= (1 << i);
  }
  return bits;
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
  if (paired && m_shareModes) {
    flags |= GROUP_FLAG_SHARE_MODES;
  }
  return buffer.serialize8(GROUP_SAVE_MARKER) &&
    buffer.serialize32(paired ? m_groupId : 0) &&
    buffer.serialize8(paired ? m_index : 0) &&
    buffer.serialize8(paired ? m_groupSize : 0) &&
    buffer.serialize8(flags) &&
    serializeMembers(buffer, paired);
}

bool GroupSync::serializeMembers(ByteStream &buffer, bool paired)
{
  if (!paired) {
    return true;
  }
  if (m_index != 0) {
    // a guest saves which modes it got from the host
    return buffer.serialize32(m_modesCrc);
  }
  // the host saves the id of each guest so it knows them when they come back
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
    m_shareModes = (flags & GROUP_FLAG_SHARE_MODES) != 0;
  } else if (!buffer.unserialize32(&m_modesCrc)) {
    m_modesCrc = 0;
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

#if LOGGING_LEVEL > 2
// counts everything the radio hands over and whether sends went out on air,
// these are updated in the wifi task so they're volatile
static volatile uint32_t s_rawRx = 0;
static volatile uint32_t s_rawRxBadLen = 0;
static volatile uint32_t s_txOk = 0;
static volatile uint32_t s_txFail = 0;
#endif

// whether a millis() time has been reached, works when millis wraps
static inline bool reached(uint32_t now, uint32_t time)
{
  return (int32_t)(now - time) >= 0;
}

#if LOGGING_LEVEL > 2
// the ESP-NOW send callback runs in the wifi task once a packet has gone out
static void groupSyncSent(const uint8_t *mac, esp_now_send_status_t status)
{
  if (status == ESP_NOW_SEND_SUCCESS) {
    s_txOk = s_txOk + 1;
  } else {
    s_txFail = s_txFail + 1;
  }
}
#endif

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
  m_txSeq = (uint16_t)esp_random();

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
#if LOGGING_LEVEL > 2
  esp_now_register_send_cb(groupSyncSent);
#endif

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

#if LOGGING_LEVEL > 2
  m_initError = nullptr;
#endif
  m_initialized = true;
  if (m_state == STATE_HOSTING) {
    // a saved host, its guests were loaded with the group, find out which of
    // them are on before letting anyone join
    m_members[0] = m_deviceId;
    m_active = 0;
    m_pinging = true;
    m_pingStarted = false;
    m_nextPairSend = millis();
  } else if (m_state == STATE_JOINING) {
    // a saved guest asking its host to take it back
    m_joinDeadline = millis() + JOIN_TIMEOUT_MS;
  }
  return true;
}

bool GroupSync::initFailed(const char *step, int err)
{
#if LOGGING_LEVEL > 2
  // serial isn't connected yet, remember why for the stats to log later
  m_initError = step;
  m_initErrorCode = err;
#endif
  WiFi.mode(WIFI_OFF);
  return false;
}

void GroupSync::cleanup()
{
  if (!m_initialized) {
    return;
  }
  esp_now_deinit();
  WiFi.mode(WIFI_OFF);
  m_initialized = false;
}

void GroupSync::onReceive(const uint8_t *data, int len, int8_t rssi)
{
#if LOGGING_LEVEL > 2
  s_rawRx = s_rawRx + 1;
#endif
  // the size depends on the type, 0 if it's not a type this version knows
  const uint32_t typeSize = (data && len > (int)offsetof(Packet, type)) ? packetSize(data[offsetof(Packet, type)]) : 0;
  if (!typeSize || len != (int)typeSize) {
#if LOGGING_LEVEL > 2
    s_rawRxBadLen = s_rawRxBadLen + 1;
#endif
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
  memcpy(&m_rxQueue[slot].packet, data, len);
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
#if LOGGING_LEVEL > 2
  // the engine only checks for serial after pairing, the logs need it before
  if (pairing()) {
    SerialComs::checkSerial();
  }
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

  // pairing: a saved host finds out which guests are on first
  if (m_pinging) {
    updatePing();
  }

  // guest: answer the host's ping
  if (m_pongPending && reached(now, m_pongAt)) {
    m_pongPending = false;
    Packet p;
    initPacket(p, PACKET_PONG);
    send(p);
  }

  // pairing: the host advertises the group, a guest asks to join the host it
  // heard (it waits until it has heard one) or its saved host
  if (((m_state == STATE_HOSTING && !m_pinging) || (m_state == STATE_JOINING && m_groupId)) && reached(now, m_nextPairSend)) {
    m_nextPairSend = now + jitter(PAIR_SEND_INTERVAL_MS, PAIR_SEND_JITTER_MS);
    Packet p;
    initPacket(p, (m_state == STATE_HOSTING) ? PACKET_BEACON : PACKET_JOIN);
    if (m_state == STATE_HOSTING) {
      p.command = 1;
      fillMembers(p);
    }
    send(p);
  }

  // host: while running, let inactive guests know they have to join again
  if (m_state == STATE_PAIRED && m_index == 0 && (guestBits() & ~m_active) && reached(now, m_nextPairSend)) {
    m_nextPairSend = now + jitter(INACTIVE_BEACON_MS, INACTIVE_BEACON_JITTER_MS);
    Packet p;
    initPacket(p, PACKET_BEACON);
    fillMembers(p);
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

  // host: guests that haven't answered the command in time are inactive until
  // they join again
  if (m_cmdPacket.pending && reached(now, m_cmdUntil)) {
    DEBUG_LOGF("[sync] command %u seq:%u timed out, no answer from 0x%04x",
      m_cmdPacket.command, m_cmdPacket.seq, m_cmdPacket.pending);
    m_active &= ~m_cmdPacket.pending;
    m_cmdPacket.pending = 0;
    m_nextPairSend = now;
  }

  // host: keep sending the command until every guest has answered, it times
  // out or a newer command replaces it
  if (m_cmdPacket.pending && reached(now, m_cmdNextSend)) {
    m_cmdNextSend = now + jitter(CMD_SPACING_MS, CMD_JITTER_MS);
    // the delay counts down so every guest runs it at the same moment
    m_cmdPacket.delayMs = reached(now, m_cmdRunAt) ? 0 : (uint16_t)(m_cmdRunAt - now);
    // guests can join while it's still being sent
    fillMembers(m_cmdPacket);
    send(m_cmdPacket);
  }

  // host: send the modes to guests that need them
  updateModes();

  // host: when the user changes the mode tell the guests
  if (m_state != STATE_PAIRED || m_index != 0 || m_groupSize < 2 ||
      Menus::checkInMenu() || !Modes::numModes()) {
    return;
  }
  uint8_t curMode = Modes::curModeIndex();
  if (m_lastModeIndex == 0xFF) {
    // first look at the mode since starting, nothing changed
    m_lastModeIndex = curMode;
  } else if (curMode != m_lastModeIndex) {
    m_lastModeIndex = curMode;
    sendCommand(CMD_SET_MODE, curMode);
  }
}

void GroupSync::updatePing()
{
  if (!m_pingStarted) {
    // the radio doesn't listen well until bluetooth is off, pairing turns it
    // off so wait for that or guests that are on could be missed
    if (Bluetooth::isInitialized()) {
      return;
    }
    m_powerSaveErr = esp_wifi_set_ps(WIFI_PS_NONE);
    m_pingStarted = true;
    m_pingUntil = millis() + PING_TIME_MS;
    m_nextPairSend = millis();
  }
  const uint32_t now = millis();
  const uint16_t waiting = guestBits() & ~m_active;
  if (!waiting || reached(now, m_pingUntil)) {
    // everyone answered or time is up, whoever didn't answer stays inactive
    m_pinging = false;
    m_nextPairSend = now;
    DEBUG_LOGF("[sync] ping done, active:0x%04x inactive:0x%04x", m_active, waiting);
    return;
  }
  if (reached(now, m_nextPairSend)) {
    m_nextPairSend = now + jitter(PING_SPACING_MS, PING_JITTER_MS);
    Packet p;
    initPacket(p, PACKET_PING);
    p.pending = waiting;
    send(p);
  }
}

uint8_t GroupSync::reassignIndex(uint8_t index)
{
  // move an inactive guest to the lowest inactive index, whoever had that one
  // is inactive too and takes this guest's old index until it joins again
  for (uint8_t i = 1; i < index; ++i) {
    if (!(m_active & (1 << i))) {
      const uint32_t id = m_members[index];
      m_members[index] = m_members[i];
      m_members[i] = id;
      return i;
    }
  }
  return index;
}

bool GroupSync::checkMembership(const Packet &p)
{
  // only a guest that thinks it has a place in the group
  if (!m_index || (m_state != STATE_JOINED && m_state != STATE_CELEBRATE && m_state != STATE_PAIRED)) {
    return true;
  }
  if (p.members[m_index] == m_deviceId) {
    return true;
  }
  // the host marked this guest inactive or gave its index away, join again
  DEBUG_LOGF("[sync] lost index %u, joining again", m_index);
  m_rejoin = true;
  m_state = STATE_JOINING;
  m_joinDeadline = millis() + JOIN_TIMEOUT_MS;
  m_nextPairSend = millis();
  m_ackPending = false;
  m_schedCmd = CMD_NONE;
  return false;
}

uint32_t GroupSync::packetSize(uint8_t type)
{
  if (type < PACKET_BEACON || type > PACKET_MODES_ACK) {
    return 0;
  }
  // only the modes use the bigger part
  return (type == PACKET_MODES) ? sizeof(Packet) : (offsetof(Packet, members) + sizeof(Packet::members));
}

void GroupSync::updateModes()
{
  if (m_state != STATE_PAIRED || m_index != 0 || !m_shareModes) {
    return;
  }
  const uint32_t now = millis();
  if (!m_txIndex) {
    // the next guest that is on and needs its modes
    const uint16_t ready = m_needModes & m_active;
    if (!ready || !Modes::load() || !Modes::numModes()) {
      return;
    }
    uint8_t index = 1;
    while (!(ready & (1 << index))) {
      index++;
    }
    if (!startModes(index)) {
      // out of memory most likely, try again when it joins or on the next save
      ERROR_LOGF("[sync] couldn't prepare the modes for index %u", index);
      m_needModes &= ~(1 << index);
      m_txModes.clear();
      return;
    }
  }
  if (reached(now, m_txUntil) || !(m_active & (1 << m_txIndex))) {
    // it's gone, it needs its modes when it joins again
    DEBUG_LOGF("[sync] index %u stopped answering at %lu of %lu bytes of modes", m_txIndex,
      (unsigned long)m_txOffset, (unsigned long)m_txModes.rawSize());
    m_active &= ~(1 << m_txIndex);
    m_nextPairSend = now;
    m_txIndex = 0;
    m_txModes.clear();
    return;
  }
  if (reached(now, m_txNextSend)) {
    sendModesChunk();
  }
}

bool GroupSync::startModes(uint8_t index)
{
  m_txModes.clear();
  // the leds this guest shows, the same way Leds::update() picks them
  const LedPos first = (LedPos)((index * GROUP_SYNC_PHYSICAL_LEDS) % LED_COUNT);
  if (!Modes::serializeSlice(m_txModes, first, GROUP_SYNC_PHYSICAL_LEDS) || !m_txModes.compress()) {
    return false;
  }
  if (m_txModes.rawSize() > MODES_MAX_SIZE) {
    return false;
  }
  m_txIndex = index;
  m_txOffset = 0;
  m_txSeq++;
  m_txNextSend = millis();
  resetModesTimeout();
  DEBUG_LOGF("[sync] sending %u modes to index %u (%lu bytes)", Modes::numModes(), index,
    (unsigned long)m_txModes.rawSize());
  return true;
}

void GroupSync::resetModesTimeout()
{
  const bool last = (m_txModes.rawSize() - m_txOffset) <= MODES_CHUNK_SIZE;
  m_txUntil = millis() + (last ? MODES_SAVE_TIMEOUT_MS : MODES_TIMEOUT_MS);
}

void GroupSync::sendModesChunk()
{
  const uint32_t total = m_txModes.rawSize();
  uint32_t len = total - m_txOffset;
  if (len > MODES_CHUNK_SIZE) {
    len = MODES_CHUNK_SIZE;
  }
  Packet p;
  initPacket(p, PACKET_MODES);
  p.seq = m_txSeq;
  p.targetIndex = m_txIndex;
  p.arg = m_members[m_txIndex];
  p.command = Modes::curModeIndex();
  p.pending = (m_forceModes & (1 << m_txIndex)) ? 1 : 0;
  p.modes.crc = m_txModes.CRC();
  p.modes.total = total;
  p.modes.offset = m_txOffset;
  p.modes.len = len;
  memcpy(p.modes.data, (const uint8_t *)m_txModes.rawData() + m_txOffset, len);
  send(p);
  m_txNextSend = millis() + jitter(MODES_SPACING_MS, MODES_JITTER_MS);
}

void GroupSync::handleModesAck(const Packet &p)
{
  if (m_index != 0 || !m_txIndex || p.seq != m_txSeq || p.senderIndex != m_txIndex ||
      p.senderId != m_members[m_txIndex]) {
    return;
  }
  const uint32_t total = m_txModes.rawSize();
  if (!p.command && p.arg < total) {
    if (p.arg > m_txOffset) {
      // it has this chunk, send the next one right away
      m_txOffset = p.arg;
      m_txNextSend = millis();
      resetModesTimeout();
    }
    return;
  }
  // it has all of them, or it couldn't load them and trying again won't help
  DEBUG_LOGF("[sync] index %u %s its modes", m_txIndex, p.command ? "couldn't load" : "has");
  m_needModes &= ~(1 << m_txIndex);
  m_forceModes &= ~(1 << m_txIndex);
  m_txIndex = 0;
  m_txModes.clear();
  // send the mode to be on as well in case it changed in the meantime, this
  // isn't a real index so it counts as a change
  m_lastModeIndex = 0xFE;
}

void GroupSync::handleModes(const Packet &p)
{
  // only the guest it's for, once it has its place in the group
  if (!m_index || p.targetIndex != m_index || p.arg != m_deviceId ||
      (m_state != STATE_JOINED && m_state != STATE_CELEBRATE && m_state != STATE_PAIRED)) {
    return;
  }
  if (p.modes.len > MODES_CHUNK_SIZE || !p.modes.total || p.modes.total > MODES_MAX_SIZE) {
    return;
  }
  if (!m_haveRxSeq || p.seq != m_rxSeq) {
    // a new list, drop whatever was left of the last one
    free(m_rxModes);
    m_rxModes = nullptr;
    m_haveRxSeq = true;
    m_rxSeq = p.seq;
    m_rxTotal = p.modes.total;
    m_rxOffset = 0;
    m_rxFailed = false;
    if (p.modes.crc == m_modesCrc && !p.pending) {
      // already have these
      m_rxOffset = m_rxTotal;
    } else {
      m_rxModes = (uint8_t *)malloc(m_rxTotal);
      m_rxFailed = !m_rxModes;
    }
  }
  if (m_rxModes && p.modes.offset == m_rxOffset && p.modes.len && (m_rxOffset + p.modes.len) <= m_rxTotal) {
    memcpy(m_rxModes + m_rxOffset, p.modes.data, p.modes.len);
    m_rxOffset += p.modes.len;
    if (m_rxOffset == m_rxTotal) {
      m_rxFailed = !loadModes(p.command);
      free(m_rxModes);
      m_rxModes = nullptr;
    }
  }
  // answer every copy in case the last answer didn't get through
  Packet ack;
  initPacket(ack, PACKET_MODES_ACK);
  ack.seq = m_rxSeq;
  ack.arg = m_rxOffset;
  ack.command = m_rxFailed ? 1 : 0;
  send(ack);
}

bool GroupSync::loadModes(uint8_t curMode)
{
  ByteStream modes;
  // check it before touching the modes that are already here
  if (!modes.rawInit(m_rxModes, m_rxTotal) || !modes.checkCRC()) {
    ERROR_LOG("[sync] received bad modes");
    return false;
  }
  const uint32_t crc = modes.CRC();
  // the host only sends modes after pairing, if the end of pairing never got
  // through then this means it's over. This also makes sure modes are loaded
  if (pairing()) {
    finishPairing(false);
  }
  if (!Modes::load() || !modes.decompress()) {
    return false;
  }
  modes.resetUnserializer();
  if (!Modes::unserialize(modes) || !Modes::numModes()) {
    // go back to the saved modes
    ERROR_LOG("[sync] couldn't load received modes");
    Modes::loadStorage();
    Modes::setCurMode(0);
    return false;
  }
  Modes::setCurMode(curMode % Modes::numModes());
#if ACCELEROMETER_ENABLE == 1
  Behaviours::copyNextMode();
#endif
  // saved with the modes
  m_modesCrc = crc;
  if (!Modes::saveStorage()) {
    // they still play but this may not be what loads next time, so ask again
    m_modesCrc = 0;
    Modes::saveHeader();
  }
  DEBUG_LOGF("[sync] got %u modes from the host", Modes::numModes());
  return true;
}

void GroupSync::fillMembers(Packet &p)
{
  p.groupSize = m_groupSize;
  p.members[0] = m_deviceId;
  for (uint8_t i = 1; i < GROUP_SYNC_MAX_DEVICES; ++i) {
    p.members[i] = (m_active & (1 << i)) ? m_members[i] : 0;
  }
}

void GroupSync::handlePacket(const Received &rx)
{
  const Packet &p = rx.packet;
  if (p.magic != GROUP_SYNC_MAGIC || p.version != GROUP_SYNC_VERSION || p.senderId == m_deviceId) {
    return;
  }
#if LOGGING_LEVEL > 2
  m_statRx++;
  m_statRssi = rx.rssi;
#endif
  switch (p.type) {
  case PACKET_BEACON:
    if (m_state == STATE_JOINING && !m_rejoin && (!m_groupId || (m_hostRunning && p.command))) {
      // join the first host heard, but one that's pairing is better than one
      // that's running because that only takes back guests it knows
      m_groupId = p.groupId;
      m_hostRunning = !p.command;
      DEBUG_LOGF("[sync] found host %08lx group %08lx, joining", (unsigned long)p.senderId, (unsigned long)p.groupId);
    } else if (m_groupId && p.groupId == m_groupId && checkMembership(p) && m_state == STATE_JOINED) {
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
      bool changed = false;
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
        changed = true;
      }
      // a guest that didn't answer the pings doesn't get its old index back, it
      // gets the lowest one that's free. While still pinging it counts as an
      // answer instead
      if (index && !(m_active & (1 << index)) && !m_pinging) {
        const uint8_t oldIndex = index;
        index = reassignIndex(oldIndex);
        changed = changed || (index != oldIndex);
      }
      if (!index) {
        // a new guest, only while pairing and if there's room
        if (m_state != STATE_HOSTING || m_groupSize >= GROUP_SYNC_MAX_DEVICES) {
          DEBUG_LOGF("[sync] join from %08lx ignored (%s)", (unsigned long)p.senderId,
            (m_state != STATE_HOSTING) ? "not pairing" : "group full");
          break;
        }
        index = m_groupSize;
        m_members[m_groupSize++] = p.senderId;
      }
      m_active |= (1 << index);
      // it may have missed new modes, or its index changed so it shows other leds
      m_needModes |= (1 << index);
      if (m_txIndex == index) {
        // start over, the guest did too
        m_txIndex = 0;
        m_txModes.clear();
      }
      if (changed && m_state == STATE_PAIRED && Modes::load()) {
        // while pairing this is saved at the end
        Modes::saveHeader();
      }
      if (m_state == STATE_HOSTING) {
        m_flashUntil = millis() + JOIN_FLASH_MS;
      }
      DEBUG_LOGF("[sync] join from %08lx (had index %u), answered index %u",
        (unsigned long)p.senderId, p.senderIndex, index);
      Packet ack;
      initPacket(ack, PACKET_JOIN_ACK);
      ack.arg = p.senderId;
      ack.targetIndex = index;
      // still pairing: the guest waits for the host's long click like the rest
      ack.command = (m_state == STATE_HOSTING) ? 1 : 0;
      send(ack);
      if (m_state == STATE_PAIRED && Modes::load() && Modes::numModes()) {
        // it may have missed mode changes while it was gone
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
    DEBUG_LOGF("[sync] joined as index %u of %u%s", m_index, m_groupSize,
      p.command ? ", waiting for the host" : "");
    if (p.command) {
      // the host is still pairing, wait for its long click with the rest
      m_state = STATE_JOINED;
    } else {
      // the host is already running, back in right away
      finishPairing(true);
    }
    break;
  case PACKET_COMMAND:
    if (m_groupId && p.groupId == m_groupId && checkMembership(p)) {
      handleCommand(p);
    }
    break;
  case PACKET_PING:
    // any guest of this group that's on answers, even one that just turned on
    // and is still asking to come back
    if (m_index && m_groupId && p.groupId == m_groupId && (p.pending & (1 << m_index)) && !m_pongPending) {
      m_pongPending = true;
      m_pongAt = millis() + (esp_random() % (ACK_JITTER_MS + 1));
    }
    break;
  case PACKET_PONG:
    if (!m_pinging || p.groupId != m_groupId || !p.senderIndex || p.senderIndex >= m_groupSize) {
      break;
    }
    if (!m_members[p.senderIndex]) {
      // the host has no id for this one
      m_members[p.senderIndex] = p.senderId;
    }
    if (m_members[p.senderIndex] == p.senderId) {
      m_active |= (1 << p.senderIndex);
    }
    break;
  case PACKET_ACK:
    // only the host sends commands
    if (m_index == 0 && m_groupId && p.groupId == m_groupId && m_cmdPacket.pending &&
        p.seq == m_cmdPacket.seq && p.senderIndex < GROUP_SYNC_MAX_DEVICES) {
      m_cmdPacket.pending &= ~(1 << p.senderIndex);
#if LOGGING_LEVEL > 2
      if (!m_cmdPacket.pending) {
        DEBUG_LOGF("[sync] command %u seq:%u heard by every guest", m_cmdPacket.command, m_cmdPacket.seq);
      }
#endif
    }
    break;
  case PACKET_MODES:
    if (m_groupId && p.groupId == m_groupId) {
      handleModes(p);
    }
    break;
  case PACKET_MODES_ACK:
    if (m_groupId && p.groupId == m_groupId) {
      handleModesAck(p);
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
    DEBUG_LOGF("[sync] command %u arg:%lu seq:%u in %ums", p.command, (unsigned long)p.arg, p.seq, p.delayMs);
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
      m_lastModeIndex = Modes::curModeIndex();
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
  // a bit for each guest that's active
  m_cmdPacket.pending = guestBits() & m_active;
  m_cmdNextSend = now;
  m_cmdUntil = now + CMD_TIMEOUT_MS;
  m_cmdRunAt = now + delayMs;
  // the host runs it too
  m_schedCmd = cmd;
  m_schedArg = arg;
  m_schedAt = m_cmdRunAt;
  DEBUG_LOGF("[sync] sending command %u arg:%lu seq:%u to 0x%04x", cmd, (unsigned long)arg,
    m_cmdPacket.seq, m_cmdPacket.pending);
}

void GroupSync::finishPairing(bool celebrate)
{
  m_state = celebrate ? STATE_CELEBRATE : STATE_PAIRED;
  m_celebrateStart = millis();
  // the modes must be loaded first or the header saves zero modes
  Modes::load();
  Modes::saveHeader();
  if (m_index == 0) {
    // check that every guest has the modes, only if the editor has saved any
    m_needModes = guestBits();
  }
  DEBUG_LOGF("[sync] paired: group %08lx index %u of %u", (unsigned long)m_groupId, m_index, m_groupSize);
}

void GroupSync::becomeHost()
{
  do {
    m_groupId = esp_random();
  } while (!m_groupId);
  m_index = 0;
  m_rejoin = false;
  // the guests keep their own modes until the editor saves some
  holdModes();
  memset(m_members, 0, sizeof(m_members));
  m_members[0] = m_deviceId;
  m_active = 0;
  m_pinging = false;
  m_groupSize = 1;
  m_state = STATE_HOSTING;
  m_nextPairSend = millis();
  DEBUG_LOGF("[sync] hosting group %08lx", (unsigned long)m_groupId);
}

void GroupSync::startJoining()
{
  // a fresh join, look for a host
  m_groupId = 0;
  m_hostRunning = false;
  m_index = 0;
  m_rejoin = false;
  m_state = STATE_JOINING;
  m_joinDeadline = millis() + JOIN_TIMEOUT_MS;
}

void GroupSync::failJoin()
{
  DEBUG_LOGF("[sync] %s failed, nobody answered", m_rejoin ? "rejoin" : "join");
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
  DEBUG_LOG("[sync] pairing skipped, solo with the wireless off");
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
  bool longActs = (m_state == STATE_CHOOSE || (m_state == STATE_HOSTING && !m_pinging) || m_state == STATE_JOINING);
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
    if (m_pinging) {
      // still finding out who is on, pairing can't end until that's done
      Leds::blinkAll(100, 100, PAIR_COL_HOST);
      break;
    }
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
          m_lastModeIndex = Modes::curModeIndex();
          sendCommand(CMD_SET_MODE, m_lastModeIndex);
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
}

void GroupSync::send(const Packet &p)
{
  esp_err_t err = esp_now_send(s_broadcastAddr, (const uint8_t *)&p, packetSize(p.type));
#if LOGGING_LEVEL > 2
  if (err == ESP_OK) {
    m_statSent++;
  } else {
    m_statSendFails++;
  }
#else
  (void)err;
#endif
}

uint32_t GroupSync::jitter(uint32_t base, uint32_t range)
{
  // base +/- range
  return base - range + (esp_random() % (range * 2 + 1));
}

#if LOGGING_LEVEL > 2
void GroupSync::printStats()
{
  if (m_state == STATE_SOLO) {
    DEBUG_LOG("[sync] solo, wireless off");
    return;
  }
  if (!m_initialized) {
    DEBUG_LOGF("[sync] not running, failed at: %s (err 0x%x) free heap:%lu",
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
  DEBUG_LOGF("[sync] id:%08lx %s group:%08lx index:%u/%u mode:%u/%u active:0x%04x waiting:0x%04x sent:%lu sendfail:%lu onair:%lu airfail:%lu heard:%lu badlen:%lu rx:%lu rssi:%d ps:%d",
    (unsigned long)m_deviceId, stateNames[m_state], (unsigned long)m_groupId, m_index, m_groupSize,
    Modes::curModeIndex(), Modes::numModes(), m_active, m_cmdPacket.pending,
    (unsigned long)m_statSent, (unsigned long)m_statSendFails,
    (unsigned long)s_txOk, (unsigned long)s_txFail,
    (unsigned long)s_rawRx, (unsigned long)s_rawRxBadLen,
    (unsigned long)m_statRx, m_statRssi, (int)ps);
}
#endif

#else // GROUP_SYNC_ENABLE == 0

bool GroupSync::init() { return true; }
void GroupSync::cleanup() {}
void GroupSync::update() {}
void GroupSync::runPairing() {}
void GroupSync::goSolo() {}
void GroupSync::sendCommand(Command, uint32_t, uint16_t) {}
void GroupSync::onReceive(const uint8_t *, int, int8_t) {}

#endif
