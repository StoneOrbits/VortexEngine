#ifndef GROUP_SYNC_H
#define GROUP_SYNC_H

#include <inttypes.h>

#include "../VortexConfig.h"
#include "../Serial/ByteStream.h"

// PROTOTYPE: Group Sync
//
// Links a group of devices over ESP-NOW broadcasts (no connections, no access
// point, any number of listeners).
//
// Pairing: an unpaired device starts in the pairing state before anything
// else runs (holding to sleep still works). A long click makes it the host, a
// short click makes it a guest. The host broadcasts a beacon, a guest asks to
// join the first host it hears and the host answers with the guest's index
// (the order they joined, the host is 0). A guest that doesn't get an answer
// flashes red and goes back to the start of pairing. A long click on the host
// ends pairing, a wave runs across the whole group and it saves. While the
// button is held the leds show what letting go will do.
//
// Turning on again: a saved host starts in pairing already hosting its saved
// group, it saves the id of every guest so it knows them when they come back
// (even if they join like they're new). First it blinks and pings the group
// for a couple seconds, guests that answer keep their index and the rest are
// marked inactive. An inactive guest that joins again gets the lowest inactive
// index instead of its old one, so guests can be put in a new order by turning
// them off and joining them one by one. A saved guest asks its host to take it
// back, if the host doesn't answer it fails like above. Returning and new guests wait for the host's long click,
// then the whole group runs the wave together. A guest coming back to a host
// that's already running goes straight back in.
//
// Solo: holding as long as it takes to open the menus during pairing skips
// pairing for good, the device runs on its own with the wireless off.
//
// The host's beacons and commands list the active guests, a guest that isn't in
// its place on the list (it was out of range for the pings) joins again.
//
// Commands: after pairing the host sends commands to the guests. Each command
// carries a bit for every active guest the host hasn't heard back from, the host
// keeps sending it until every bit is cleared, a newer command replaces it or
// it times out after a couple seconds, and each guest keeps answering for as
// long as its bit is still set. Guests that didn't answer by the timeout are
// marked inactive until they join again, while there are any the host keeps
// sending a slow beacon so they can. A guest that joins while the host is running
// is sent the current mode, in case it missed a command. A command can be delayed so every device runs it at the same
// moment.
//
// Modes: once the editor saves modes on the host it also sends them to every
// guest, so they all have the same number of modes. The host keeps the whole
// list, a guest only gets the leds it shows (a 2 led mode repeats across all of
// the leds when it loads so any index shows the right ones) and a full copy of
// each multi-led pattern. They go to one guest at a time in chunks, the guest
// answers each chunk with where to continue from. A guest checks for the modes
// again each time it joins, it remembers the crc of the last list it got so it
// can skip the rest if it already has them.
//
// Re-pairing: holding the button for GROUP_SYNC_RESET_TIME forgets the group
// (or solo) and turns the device off, it pairs again when it turns on. To add
// guests that didn't make it every device has to re-pair.
//
// Leds: a paired device plays modes on all LED_COUNT leds but only shows the
// GROUP_SYNC_PHYSICAL_LEDS at its index, so each device is a slice of the
// whole picture.
class GroupSync
{
  // private unimplemented constructor
  GroupSync();

public:
  // opting for static class here because there should only ever be one
  static bool init();
  static void cleanup();

  // handle the radio, run commands and send the host's commands, this runs
  // each tick before the main logic
  static void update();

  // whether the device is in the pairing state, it takes over the device
  // until pairing is done (only if the radio is working)
  static bool pairing();
  // run the pairing state, handles the clicks and leds
  static void runPairing();
  // forget the group and go back to pairing, for factory reset
  static void unpair();
  // skip pairing for good, the device runs on its own with the wireless off
  static void goSolo();

  // which slice of the leds this device shows
  static uint8_t ledSlice();

  // the number of devices in the group including this one, 1 if it isn't in a
  // group. Guests that are off still count because they keep their index
  static uint8_t numDevices() { return m_groupSize ? m_groupSize : 1; }

  // the modes are about to change, stop sending them to the guests
  static void holdModes();
  // the editor finished changing the modes, send them to every guest. Call this
  // before saving because it changes what is saved with the group
  static void shareModes();

  // the saved group, stored in the global storage after the save header
  static bool serialize(ByteStream &buffer);
  static bool unserialize(ByteStream &buffer);
  static bool serializeMembers(ByteStream &buffer, bool paired);
  // clear the saved group (and solo) in storage without saving anything
  // else, the device pairs fresh the next time it turns on
  static bool clearSaved();

  // INTERNAL: called by the ESP-NOW receive callback in the wifi task, it
  // only queues the packet for update() to handle
  static void onReceive(const uint8_t *data, int len, int8_t rssi);

  // the commands a host can send, add new ones at the end and handle them in
  // runCommand()
  enum Command : uint8_t {
    CMD_NONE = 0,
    // pairing is over, save the group and run the wave
    CMD_PAIR_DONE,
    // switch to the mode index in arg
    CMD_SET_MODE,
  };

  // send a command to every guest, it runs on every device (host included)
  // after delayMs. A new command replaces one that is still being sent
  static void sendCommand(Command cmd, uint32_t arg = 0, uint16_t delayMs = 0);

private:
  enum PacketType : uint8_t {
    // host -> all: the group id and the ids of every active device, command is
    // 1 if the host is pairing (new guests can join) or 0 if it's running and
    // only waiting for its inactive guests
    PACKET_BEACON = 1,
    // guest -> host: add me to the group (senderIndex 0) or take me back
    // after turning on again (senderIndex is the saved index)
    PACKET_JOIN,
    // host -> guest: joined, arg is the guest's id, targetIndex its index and
    // command is 1 if the host is still pairing (wait for it to end)
    PACKET_JOIN_ACK,
    // host -> guests: a command, pending has a bit for each guest to answer
    PACKET_COMMAND,
    // guest -> host: heard the command in seq
    PACKET_ACK,
    // host -> guests: who is on, pending has a bit for each guest that hasn't
    // answered yet
    PACKET_PING,
    // guest -> host: still on
    PACKET_PONG,
    // host -> guest: a chunk of the guest's mode list, arg is the guest's id,
    // targetIndex its index, seq the transfer, command the mode to be on and
    // pending is 1 if the guest should take them even if it has the same crc
    PACKET_MODES,
    // guest -> host: seq is the transfer, arg the offset to continue from (the
    // total if it's done), command is 1 if the modes couldn't be loaded
    PACKET_MODES_ACK,
  };

  enum State : uint8_t {
    // waiting for a long click (host) or short click (guest)
    STATE_CHOOSE,
    // the host, collecting guests
    STATE_HOSTING,
    // a guest looking for a host to join
    STATE_JOINING,
    // a guest in the host's list, waiting for pairing to end
    STATE_JOINED,
    // pairing ended, running the wave across the group
    STATE_CELEBRATE,
    // paired, the device runs normally
    STATE_PAIRED,
    // pairing was skipped, the wireless is off
    STATE_SOLO,
  };

  // how much of the mode list is in each packet
  static const uint8_t MODES_CHUNK_SIZE = 200;

  // the one packet layout for everything, fields a type doesn't use are 0.
  // It is plain bytes on the air so every device must be little endian (they
  // are, they're all ESP32s)
  struct __attribute__((packed)) Packet {
    // identifies a group sync packet and its version
    uint16_t magic;
    uint8_t version;
    uint8_t type;
    // the group this packet belongs to
    uint32_t groupId;
    // the device that sent it and its index in the group
    uint32_t senderId;
    uint8_t senderIndex;
    // the number of devices in the group (from the host)
    uint8_t groupSize;
    // command: the command id, ack: the command being answered
    uint16_t seq;
    // command, ping: a bit for each guest index the host hasn't heard from
    uint16_t pending;
    // command: what to do, when (ms from now) and its argument
    uint8_t command;
    // join ack: the index the guest was given
    uint8_t targetIndex;
    uint16_t delayMs;
    uint32_t arg;
    union {
      // beacon, command: the id of each device by index, 0 if it's inactive
      uint32_t members[GROUP_SYNC_MAX_DEVICES];
      // modes: a chunk of the list, crc and total are for all of it
      struct __attribute__((packed)) {
        uint32_t crc;
        uint16_t total;
        uint16_t offset;
        uint8_t len;
        uint8_t data[MODES_CHUNK_SIZE];
      } modes;
    };
  };
  static_assert(sizeof(Packet) <= 250, "ESP-NOW packets can't be larger than 250 bytes");

  // a received packet waiting to be handled in update()
  struct Received {
    Packet packet;
    int8_t rssi;
  };

  static bool popReceived(Received &out);
  static void handlePacket(const Received &rx);
  static void handleCommand(const Packet &p);
  static void runCommand(Command cmd, uint32_t arg);
  static void finishPairing(bool celebrate);
  static uint16_t guestBits();
  static void updatePing();
  static uint8_t reassignIndex(uint8_t index);
  static bool checkMembership(const Packet &p);
  static void fillMembers(Packet &p);
  static uint32_t packetSize(uint8_t type);
  static void updateModes();
  static bool startModes(uint8_t index);
  static void sendModesChunk();
  static void resetModesTimeout();
  static void handleModes(const Packet &p);
  static void handleModesAck(const Packet &p);
  static bool loadModes(uint8_t curMode);
  static void becomeHost();
  static void startJoining();
  static void failJoin();
  static void showHost();
  static void showGuest();
  static void initPacket(Packet &p, PacketType type);
  static void send(const Packet &p);
  static uint32_t jitter(uint32_t base, uint32_t range);
  static bool initFailed(const char *step, int err);
#if LOGGING_LEVEL > 2
  static void printStats();
#endif

  // packets queued by the receive callback for update(), the oldest is
  // dropped if it fills up
  static Received m_rxQueue[8];
  static uint8_t m_rxHead;
  static uint8_t m_rxCount;

  // whether the radio is up
  static bool m_initialized;
  // the result of turning off wifi power saving, retried until it works
  static int m_powerSaveErr;
  // this device's id, from its MAC address
  static uint32_t m_deviceId;

  // the saved group: a random id picked by the host (0 is unpaired), this
  // device's index and the number of devices
  static uint32_t m_groupId;
  static uint8_t m_index;
  static uint8_t m_groupSize;

  // pairing
  static State m_state;
  // host: the id of each device by index
  static uint32_t m_members[GROUP_SYNC_MAX_DEVICES];
  // host: a bit for each guest index that is active, the rest didn't answer
  // the pings and their indexes are free for the next inactive guest to join
  static uint16_t m_active;
  // host: whether it's pinging the saved group, whether the first ping went
  // out yet, and when to stop
  static bool m_pinging;
  static bool m_pingStarted;
  static uint32_t m_pingUntil;
  // guest: the answer to a ping waiting to go out
  static bool m_pongPending;
  static uint32_t m_pongAt;
  // guest: asking the saved host to take it back, and when to give up joining
  static bool m_rejoin;
  // guest: the host it's trying to join is already running, it only takes back
  // guests it knows so keep looking for one that's pairing
  static bool m_hostRunning;
  static uint32_t m_joinDeadline;
  // when the red failed-to-join flash ends, in millis
  static uint32_t m_failUntil;
  // when to send the next beacon (host) or join (guest), in millis
  static uint32_t m_nextPairSend;
  // the time the leds flash something until, in millis
  static uint32_t m_flashUntil;
  // when the celebrate flash started, in millis
  static uint32_t m_celebrateStart;

  // host: the command being sent until every guest answers
  static Packet m_cmdPacket;
  static uint32_t m_cmdNextSend;
  static uint32_t m_cmdUntil;
  static uint32_t m_cmdRunAt;
  static uint16_t m_cmdSeq;

  // guest: the last command run and the answer waiting to go out
  static uint16_t m_lastCmdSeq;
  static bool m_haveLastCmd;
  static bool m_ackPending;
  static uint16_t m_ackSeq;
  static uint32_t m_ackAt;

  // a command waiting for its delay to pass
  static Command m_schedCmd;
  static uint32_t m_schedArg;
  static uint32_t m_schedAt;

  // host: whether the editor has saved modes for this group, before that each
  // device keeps the modes it already had
  static bool m_shareModes;
  // host: a bit for each guest that might not have the latest modes
  static uint16_t m_needModes;
  // host: a bit for each guest that takes the modes even if it already got the
  // same ones, they could have been changed on the guest since
  static uint16_t m_forceModes;
  // host: the guest being sent its modes (0 is none), the list and how much of
  // it the guest has
  static uint8_t m_txIndex;
  static ByteStream m_txModes;
  static uint32_t m_txOffset;
  static uint16_t m_txSeq;
  static uint32_t m_txNextSend;
  static uint32_t m_txUntil;

  // guest: the crc of the last mode list it got from a host
  static uint32_t m_modesCrc;
  // guest: the list being received and how much of it there is
  static uint8_t *m_rxModes;
  static uint32_t m_rxTotal;
  static uint32_t m_rxOffset;
  static uint16_t m_rxSeq;
  static bool m_haveRxSeq;
  static bool m_rxFailed;

  // host: the mode index last seen, to tell when the user changed it
  static uint8_t m_lastModeIndex;

#if LOGGING_LEVEL > 2
  // why init failed
  static const char *m_initError;
  static int m_initErrorCode;
  // stats for testing, the last print time is in millis()
  static uint32_t m_lastStatsTime;
  static uint32_t m_statSent;
  static uint32_t m_statSendFails;
  static uint32_t m_statRx;
  static int8_t m_statRssi;
#endif
};

#endif
