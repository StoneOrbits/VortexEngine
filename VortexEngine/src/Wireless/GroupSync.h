#ifndef GROUP_SYNC_H
#define GROUP_SYNC_H

#include <inttypes.h>

#include "../VortexConfig.h"

class ByteStream;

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
// (even if they join like they're new) and gives them their old index. A
// saved guest asks its host to take it back, if the host doesn't answer it
// fails like above. Returning and new guests wait for the host's long click,
// then the whole group runs the wave together. A guest coming back to a host
// that's already running goes straight back in.
//
// Solo: holding as long as it takes to open the menus during pairing skips
// pairing for good, the device runs on its own with the wireless off.
//
// Commands: after pairing the host sends commands to the guests. Each command
// carries a bit for every guest the host hasn't heard back from, the host
// keeps sending it until every bit is cleared (it never gives up, only a newer
// command replaces it) and each guest keeps answering for as long as its bit
// is still set. A command can be delayed so every device runs it at the same
// moment.
//
// Inputs: after pairing the host's button controls every device. The host sends
// each press and release along with the exact number of ticks since the one
// before it, every device (host included) plays them back a moment later so
// they all see the same clicks and holds at the same time. That keeps the
// modes and the menus together as long as the devices have the same modes
// saved. Going to sleep and forgetting the group are clicks too so they also
// happen on every device. A guest's own button still works but only on that
// guest.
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

  // the state of the button after group sync, takes whether the button is
  // really pressed, called once each tick by the button. When a release is
  // played back later than it should be lateTicks is how late it was
  static bool pollButton(bool pressed, uint32_t &lateTicks);

  // which slice of the leds this device shows
  static uint8_t ledSlice();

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
    // host -> all: the group id and the ids of every device that joined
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
    // host -> guests: the latest button inputs, seq is the newest one and
    // pending has a bit for each guest that doesn't have them all
    PACKET_INPUT,
    // guest -> host: has every input up to seq
    PACKET_INPUT_ACK,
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

  // how many of the latest inputs are in each input packet, a guest can miss
  // this many in a row and still catch up
  static const uint8_t INPUT_HISTORY = 16;
  // the most inputs waiting to be played back
  static const uint8_t INPUT_QUEUE_SIZE = 32;
  // the bit of an input that is set for a press, the rest is the number of
  // ticks since the input before it
  static const uint32_t INPUT_PRESSED = 0x80000000;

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
    // command: a bit for each guest index the host hasn't heard from
    uint16_t pending;
    // command: what to do, when (ms from now) and its argument
    uint8_t command;
    // join ack: the index the guest was given
    uint8_t targetIndex;
    uint16_t delayMs;
    uint32_t arg;
    // input: which run of the host the input seqs belong to, they start over
    // each time it turns on. A join ack has this too, with the seq of the
    // newest input so that a guest coming back doesn't play old ones
    uint32_t inputSession;
    // input: the latest inputs, oldest first. delayMs is for the newest
    uint8_t numInputs;
    uint32_t inputs[INPUT_HISTORY];
  };

  // a button input waiting to be played back, times are in ticks
  struct QueuedInput {
    bool pressed;
    // whether the input before it was played back too
    bool chained;
    // ticks since the input before it
    uint32_t delta;
    // when to play it if it isn't timed from the input before it
    uint32_t playAt;
  };

  // a received packet waiting to be handled in update()
  struct Received {
    Packet packet;
    int8_t rssi;
  };

  static bool popReceived(Received &out);
  static void handlePacket(const Received &rx);
  static void handleCommand(const Packet &p);
  static void runCommand(Command cmd, uint32_t arg);
  static bool linked();
  static void resetInputs(uint32_t session, uint16_t seq);
  static void captureInput(bool pressed);
  static bool queueInput(bool pressed, bool chained, uint32_t delta, uint32_t playAt);
  static void playInput(uint32_t &lateTicks);
  static uint16_t pendingInputs();
  static void sendInputs();
  static void sendInputAck();
  static void handleInputs(const Packet &p);
  static void flushInputs();
  static void finishPairing(bool celebrate);
  static void becomeHost();
  static void startJoining();
  static void failJoin();
  static void showHost();
  static void showGuest();
  static void initPacket(Packet &p, PacketType type);
  static void send(const Packet &p);
  static uint32_t jitter(uint32_t base, uint32_t range);
  static bool initFailed(const char *step, int err);
  static void printStats();

  // packets queued by the receive callback for update(), the oldest is
  // dropped if it fills up
  static Received m_rxQueue[8];
  static uint8_t m_rxHead;
  static uint8_t m_rxCount;

  // whether the radio is up
  static bool m_initialized;
  // why init failed, for the debug stats
  static const char *m_initError;
  static int m_initErrorCode;
  // the result of turning off wifi power saving, for the debug stats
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
  // guest: asking the saved host to take it back, and when to give up joining
  static bool m_rejoin;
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

  // the button inputs waiting to be played back on this device
  static QueuedInput m_inputQueue[INPUT_QUEUE_SIZE];
  static uint8_t m_inputHead;
  static uint8_t m_inputCount;
  // the played back state of the button, and the tick it last changed
  static bool m_inputState;
  static uint32_t m_lastPlayed;
  // whether the button was really pressed last tick
  static bool m_lastPhysical;
  // the host's session and the newest input (host: sent, guest: received)
  static uint32_t m_inputSession;
  static uint16_t m_inputSeq;

  // host: the latest inputs by seq, and how many there are
  static uint32_t m_inputHistory[INPUT_HISTORY];
  static uint8_t m_historyCount;
  // host: the newest input each guest has
  static uint16_t m_inputAcked[GROUP_SYNC_MAX_DEVICES];
  // host: whether the current press is sent to the guests
  static bool m_shareInput;
  // host: the tick of the last input, the last one sent to the guests, and
  // when the newest one plays back
  static uint32_t m_lastCaptured;
  static uint32_t m_lastShared;
  static uint32_t m_newestPlayAt;
  // host: when to send the inputs next, and until when to send them fast
  static uint32_t m_inputNextSend;
  static uint32_t m_inputFastUntil;

  // guest: whether the newest input was received (not skipped by joining)
  static bool m_inputChain;
  // guest: the answer waiting to go out
  static bool m_inputAckPending;
  static uint32_t m_inputAckAt;

  // stats for testing, the last print time is in millis()
  static uint32_t m_lastStatsTime;
  static uint32_t m_statSent;
  static uint32_t m_statSendFails;
  static uint32_t m_statRx;
  static int8_t m_statRssi;
};

#endif
