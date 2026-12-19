#include "GroupSync.h"

#include "../Menus/Menus.h"
#include "../Modes/Modes.h"
#include "../Buttons/Button.h"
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
#define GROUP_SYNC_VERSION          3

// broadcasts aren't acknowledged so each switch is sent this many times, the
// receivers skip the repeats
#define SEND_REPEATS                10
// the copies are spread out over about a quarter second so one burst of
// interference (or a receiver being busy) can't take out all of them. The
// first copy goes right away so most devices switch instantly, the rest are
// for any that missed it
#define SEND_SPACING_MS             25
// each gap is randomly up to this much longer or shorter so the copies don't
// keep landing on top of something periodic like wifi beacons
#define SEND_JITTER_MS              10
// how long to wait for the wifi station to start
#define WIFI_START_TIMEOUT_MS       2000
// how often to print the stats
#define STATS_INTERVAL_MS           2000

GroupSync::Received GroupSync::m_rxQueue[8];
uint8_t GroupSync::m_rxHead = 0;
uint8_t GroupSync::m_rxCount = 0;
GroupSync::SeenSender GroupSync::m_seen[8];
uint8_t GroupSync::m_seenNext = 0;
bool GroupSync::m_initialized = false;
const char *GroupSync::m_initError = nullptr;
int GroupSync::m_initErrorCode = 0;
int GroupSync::m_powerSaveErr = 0;
uint32_t GroupSync::m_deviceId = 0;
uint32_t GroupSync::m_groupId = GROUP_SYNC_DEFAULT_GROUP;
uint16_t GroupSync::m_seq = 0;
GroupSync::Packet GroupSync::m_sendPacket;
uint8_t GroupSync::m_sendsLeft = 0;
uint32_t GroupSync::m_nextSendTime = 0;
uint8_t GroupSync::m_lastModeIndex = 0xFF;
uint32_t GroupSync::m_lastStatsTime = 0;
uint32_t GroupSync::m_statSent = 0;
uint32_t GroupSync::m_statSendFails = 0;
uint32_t GroupSync::m_statRx = 0;
uint32_t GroupSync::m_statCycled = 0;
int8_t GroupSync::m_statRssi = 0;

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

  // the device id is the end of the MAC address, it only has to be unique
  // within a group
  uint8_t mac[6] = { 0 };
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  m_deviceId = ((uint32_t)mac[2] << 24) | ((uint32_t)mac[3] << 16) | ((uint32_t)mac[4] << 8) | mac[5];
  memset(m_seen, 0, sizeof(m_seen));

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
  esp_now_deinit();
  WiFi.mode(WIFI_OFF);
  m_initialized = false;
}

void GroupSync::onReceive(const uint8_t *data, int len, int8_t rssi)
{
#if GROUP_SYNC_ENABLE == 1
  s_rawRx = s_rawRx + 1;
#endif
  if (!data || len != (int)sizeof(Packet)) {
#if GROUP_SYNC_ENABLE == 1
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
#if GROUP_SYNC_DEBUG == 1
  uint32_t ms = millis();
  if ((ms - m_lastStatsTime) >= STATS_INTERVAL_MS) {
    m_lastStatsTime = ms;
    printStats();
  }
#endif

#if GROUP_SYNC_DEBUG == 1
  // log every click, the mode change it causes shows up next tick
  if (g_pButton->onShortClick()) {
    Serial.printf("[sync] click: mode %u/%u menu:%d%s\n", Modes::curModeIndex(), Modes::numModes(),
      (int)Menus::curMenuID(), Menus::checkInMenu() ? " (paused, won't send)" : "");
  }
#endif

  if (!m_initialized) {
    return;
  }

  // power saving can't be turned off while bluetooth is running, keep trying
  // until it shuts down (or the editor is done with it)
  if (m_powerSaveErr != ESP_OK) {
    static uint32_t lastTry = 0;
    uint32_t nowMs = millis();
    if ((nowMs - lastTry) >= 1000) {
      lastTry = nowMs;
      m_powerSaveErr = esp_wifi_set_ps(WIFI_PS_NONE);
#if GROUP_SYNC_DEBUG == 1
      if (m_powerSaveErr == ESP_OK) {
        Serial.printf("[sync] wifi power saving turned off\n");
      }
#endif
    }
  }

  // handle everything that arrived since last tick
  Received rx;
  while (popReceived(rx)) {
    handlePacket(rx);
  }

  // keep sending the copies of the latest switch, even if a menu opened
  sendNext();

  // nothing to do in a menu or before the modes are loaded
  if (Menus::checkInMenu() || !Modes::numModes()) {
    return;
  }

  // if the mode changed and it wasn't from a packet then the user changed it,
  // tell the group
  uint8_t curMode = Modes::curModeIndex();
  if (m_lastModeIndex == 0xFF) {
    // first look at the mode since starting, nothing changed
    m_lastModeIndex = curMode;
  } else if (curMode != m_lastModeIndex) {
#if GROUP_SYNC_DEBUG == 1
    Serial.printf("[sync] mode changed %u -> %u, sending it\n", m_lastModeIndex, curMode);
#endif
    m_lastModeIndex = curMode;
    startSend(PACKET_SET_MODE);
  }
}

void GroupSync::handlePacket(const Received &rx)
{
  const Packet &p = rx.packet;
  if (p.magic != GROUP_SYNC_MAGIC || p.version != GROUP_SYNC_VERSION) {
    return;
  }
  if (p.groupId != m_groupId || p.senderId == m_deviceId) {
    return;
  }
  m_statRx++;
  m_statRssi = rx.rssi;
  if (isRepeat(p)) {
    return;
  }
  switch (p.type) {
  case PACKET_SET_MODE:
    {
      // ignored in a menu, the user is doing something else
      uint8_t numModes = Modes::numModes();
      if (Menus::checkInMenu() || !numModes) {
#if GROUP_SYNC_DEBUG == 1
        Serial.printf("[sync] received mode %u from %08lx seq:%u rssi:%d, ignored (in menu or no modes)\n",
          p.modeIndex, (unsigned long)p.senderId, p.seq, rx.rssi);
#endif
        break;
      }
      // the sender's mode list could be longer than this one
      uint8_t modeIndex = p.modeIndex % numModes;
      if (modeIndex == Modes::curModeIndex()) {
        // already on it, nothing to do
#if GROUP_SYNC_DEBUG == 1
        Serial.printf("[sync] received mode %u from %08lx seq:%u rssi:%d, already on it\n",
          p.modeIndex, (unsigned long)p.senderId, p.seq, rx.rssi);
#endif
        break;
      }
      Modes::setCurMode(modeIndex);
      // this wasn't the user changing the mode, don't send it back out
      m_lastModeIndex = Modes::curModeIndex();
      m_statCycled++;
#if GROUP_SYNC_DEBUG == 1
      Serial.printf("[sync] received mode %u from %08lx seq:%u rssi:%d, switched to it\n",
        p.modeIndex, (unsigned long)p.senderId, p.seq, rx.rssi);
#endif
    }
    break;
  default:
    break;
  }
}

bool GroupSync::isRepeat(const Packet &p)
{
  const uint8_t numSeen = sizeof(m_seen) / sizeof(m_seen[0]);
  for (uint8_t i = 0; i < numSeen; ++i) {
    if (m_seen[i].senderId != p.senderId) {
      continue;
    }
    if (m_seen[i].seq == p.seq) {
      return true;
    }
    m_seen[i].seq = p.seq;
    return false;
  }
  // a new sender, replace the oldest one
  m_seen[m_seenNext].senderId = p.senderId;
  m_seen[m_seenNext].seq = p.seq;
  m_seenNext = (m_seenNext + 1) % numSeen;
  return false;
}

void GroupSync::startSend(PacketType type)
{
  // a new switch replaces any copies of the last one still being sent
  memset(&m_sendPacket, 0, sizeof(m_sendPacket));
  m_sendPacket.magic = GROUP_SYNC_MAGIC;
  m_sendPacket.version = GROUP_SYNC_VERSION;
  m_sendPacket.type = type;
  m_sendPacket.groupId = m_groupId;
  m_sendPacket.senderId = m_deviceId;
  m_sendPacket.seq = m_seq++;
  m_sendPacket.modeIndex = Modes::curModeIndex();
  m_sendsLeft = SEND_REPEATS;
  // send the first copy right away
  m_nextSendTime = millis();
  sendNext();
}

void GroupSync::sendNext()
{
  uint32_t now = millis();
  // signed compare so it still works when millis wraps
  if (!m_sendsLeft || (int32_t)(now - m_nextSendTime) < 0) {
    return;
  }
  // gap of SEND_SPACING_MS +/- SEND_JITTER_MS
  m_nextSendTime = now + SEND_SPACING_MS - SEND_JITTER_MS + (esp_random() % (SEND_JITTER_MS * 2 + 1));
  m_sendsLeft--;
  esp_err_t err = esp_now_send(s_broadcastAddr, (const uint8_t *)&m_sendPacket, sizeof(m_sendPacket));
  if (err == ESP_OK) {
    m_statSent++;
  } else {
    m_statSendFails++;
  }
#if GROUP_SYNC_DEBUG == 1
  Serial.printf("[sync] send mode %u seq:%u copy %u/%u: %s\n", m_sendPacket.modeIndex, m_sendPacket.seq,
    SEND_REPEATS - m_sendsLeft, SEND_REPEATS, esp_err_to_name(err));
#endif
}

void GroupSync::printStats()
{
  // NOTE: this prints even in the editor menu, which plugging into a computer
  //       opens, so a device on USB can report what it hears. Don't connect
  //       the editor while these prints are enabled, they'll confuse it
  if (!m_initialized) {
    Serial.printf("[sync] not running, failed at: %s (err 0x%x) free heap:%lu\n",
      m_initError ? m_initError : "not started", m_initErrorCode, (unsigned long)ESP.getFreeHeap());
    return;
  }
  // rx counts every packet from the group even while paused in a menu
  // sent/sendfail: queued or refused by esp_now_send
  // onair/airfail: reported by the radio once the packet went out (or didn't)
  // heard: everything the radio received, badlen: wrong size so not ours
  // rx: valid packets from this group
  wifi_ps_type_t ps = WIFI_PS_NONE;
  esp_wifi_get_ps(&ps);
  // in steps of 0.25dBm
  int8_t txPower = 0;
  esp_wifi_get_max_tx_power(&txPower);
  Serial.printf("[sync] id:%08lx mode:%u/%u menu:%d%s sent:%lu sendfail:%lu onair:%lu airfail:%lu heard:%lu badlen:%lu rx:%lu cycled:%lu rssi:%d ch:%d ps:%d (set err 0x%x) tx:%d.%02ddBm\n",
    (unsigned long)m_deviceId, Modes::curModeIndex(), Modes::numModes(),
    (int)Menus::curMenuID(), Menus::checkInMenu() ? " (paused)" : "",
    (unsigned long)m_statSent, (unsigned long)m_statSendFails,
    (unsigned long)s_txOk, (unsigned long)s_txFail,
    (unsigned long)s_rawRx, (unsigned long)s_rawRxBadLen,
    (unsigned long)m_statRx, (unsigned long)m_statCycled, m_statRssi, (int)WiFi.channel(),
    (int)ps, m_powerSaveErr, txPower / 4, (txPower % 4) * 25);
}

#else // GROUP_SYNC_ENABLE == 0

bool GroupSync::init() { return true; }
void GroupSync::cleanup() {}
void GroupSync::update() {}
void GroupSync::onReceive(const uint8_t *, int, int8_t) {}

#endif
