#ifndef GROUP_SYNC_H
#define GROUP_SYNC_H

#include <inttypes.h>

#include "../VortexConfig.h"

// PROTOTYPE: Group Sync
//
// The first step towards syncing a group of devices: when the mode on one
// device changes, it broadcasts the index of its new mode over ESP-NOW (no
// connections, no access point, any number of listeners) and every other
// device in the group that hears it switches to that mode too. Each switch is
// broadcast several times because broadcasts aren't acknowledged, a device
// already on the mode ignores it so a dropped packet rarely matters.
//
// Prototype limits:
//  - all devices are in GROUP_SYNC_DEFAULT_GROUP, there is no pairing yet
//  - the devices only cycle together, their patterns are not kept in step
//  - a device in a menu ignores the packets
class GroupSync
{
  // private unimplemented constructor
  GroupSync();

public:
  // opting for static class here because there should only ever be one
  static bool init();
  static void cleanup();

  // handle received packets and broadcast this device's mode changes, this
  // runs each tick before the main logic
  static void update();

  // the group to sync with, devices ignore every other group
  static void setGroup(uint32_t groupId) { m_groupId = groupId; }
  static uint32_t group() { return m_groupId; }

  // INTERNAL: called by the ESP-NOW receive callback in the wifi task, it
  // only queues the packet for update() to handle
  static void onReceive(const uint8_t *data, int len, int8_t rssi);

private:
  // packet types
  enum PacketType : uint8_t {
    // the sender switched to the mode in modeIndex
    PACKET_SET_MODE = 1,
  };

  // the packet broadcast between devices, it is plain bytes on the air so the
  // devices must all be little endian (they are, they're all ESP32s)
  struct __attribute__((packed)) Packet {
    // identifies a group sync packet and its version
    uint16_t magic;
    uint8_t version;
    uint8_t type;
    // the group this packet belongs to
    uint32_t groupId;
    // the device that sent it
    uint32_t senderId;
    // counts up with each switch the sender sends, each switch is sent a few
    // times because broadcasts aren't acknowledged, this skips the repeats
    uint16_t seq;
    // the mode the sender switched to
    uint8_t modeIndex;
  };

  // a received packet waiting to be handled in update()
  struct Received {
    Packet packet;
    int8_t rssi;
  };

  // the last event seen from a sender, to skip the repeats
  struct SeenSender {
    uint32_t senderId;
    uint16_t seq;
  };

  static bool popReceived(Received &out);
  static void handlePacket(const Received &rx);
  static bool isRepeat(const Packet &p);
  static void startSend(PacketType type);
  static void sendNext();
  static bool initFailed(const char *step, int err);
  static void printStats();

  // packets queued by the receive callback for update(), the oldest is
  // dropped if it fills up
  static Received m_rxQueue[8];
  static uint8_t m_rxHead;
  static uint8_t m_rxCount;

  // the last event from each recent sender
  static SeenSender m_seen[8];
  static uint8_t m_seenNext;

  // whether the radio is up
  static bool m_initialized;
  // why init failed, for the debug stats
  static const char *m_initError;
  static int m_initErrorCode;
  // the result of turning off wifi power saving, for the debug stats
  static int m_powerSaveErr;
  // this device's id, from its MAC address
  static uint32_t m_deviceId;
  // the group to sync with
  static uint32_t m_groupId;
  // counts up with each switch this device sends
  static uint16_t m_seq;
  // the packet being repeated, how many copies are left to send and when the
  // next one goes (millis)
  static Packet m_sendPacket;
  static uint8_t m_sendsLeft;
  static uint32_t m_nextSendTime;

  // the mode index last seen, to tell when the user changed the mode
  static uint8_t m_lastModeIndex;

  // stats for testing, the last print time is in millis()
  static uint32_t m_lastStatsTime;
  static uint32_t m_statSent;
  static uint32_t m_statSendFails;
  static uint32_t m_statRx;
  static uint32_t m_statCycled;
  static int8_t m_statRssi;
};

#endif
