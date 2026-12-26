#include "EditorConnection.h"

#include "../../Behaviours/Behaviours.h"
#include "../../Patterns/PatternArgs.h"
#include "../../Serial/ByteStream.h"
#include "../../Serial/Serial.h"
#include "../../Storage/Storage.h"
#include "../../Wireless/VLSender.h"
#include "../../Wireless/VLReceiver.h"
#include "../../Wireless/Bluetooth.h"
#include "../../Wireless/GroupSync.h"
#include "../../Time/TimeControl.h"
#include "../../Time/Timings.h"
#include "../../Colors/Colorset.h"
#include "../../Modes/Modes.h"
#include "../../Modes/Mode.h"
#include "../../Leds/Leds.h"
#include "../../Log/Log.h"

#include <string.h>

EditorConnection::EditorConnection(const RGBColor &col, bool advanced) :
  Menu(col, advanced),
  m_state(STATE_DISCONNECTED),
  m_timeOutStartTime(0),
  m_allowReset(true),
  m_previousModeIndex(0),
  m_numModesToReceive(0),
  m_rv(RV_OK),
  m_isBluetooth(false)
{
}

EditorConnection::~EditorConnection()
{
  clearDemo();
}

bool EditorConnection::init()
{
  if (!Menu::init()) {
    return false;
  }
  // skip led selection
  m_ledSelected = true;
  clearDemo();
  DEBUG_LOG("Entering Editor Connection");
  return true;
}

Menu::MenuAction EditorConnection::run()
{
  MenuAction result = Menu::run();
  if (result != MENU_CONTINUE) {
    return result;
  }
  // TODO: auto leave the editor menu when unplugged
  // show the editor
  showEditor();
  // receive any data from serial into the receive buffer
  receiveData();
  // handle the current state
  handleState();
  return MENU_CONTINUE;
}

void EditorConnection::onShortClick()
{
  // if the device has received any commands do not reset!
  if (!m_allowReset) {
    return;
  }
  // reset, this won't actually disconnect the com port
  m_state = STATE_DISCONNECTED;
  // clear the demo
  clearDemo();
  // sent a reset, do not allow another
  m_allowReset = false;
}

void EditorConnection::onLongClick()
{
  leaveMenu(true);
}

void EditorConnection::leaveMenu(bool doSave)
{
  writeData(EDITOR_VERB_GOODBYE);
  Menu::leaveMenu(true);
}

void EditorConnection::clearDemo()
{
  Colorset set(RGB_WHITE0);
  PatternArgs args(1, 0, 0);
  m_previewMode.setPattern(PATTERN_STROBE, LED_ALL, &args, &set);
  m_previewMode.init();
}

void EditorConnection::handleErrors()
{
  if (m_rv == RV_FAIL) {
    // handle failure from before, reset rv
    m_rv = RV_OK;
    // clear the buffer I guess
    m_receiveBuffer.clear();
  }
  // TODO: Custom error codes?
}

const EditorConnection::CommandState EditorConnection::commands[] = {
  { EDITOR_VERB_PULL_MODES, STATE_PULL_MODES },
  { EDITOR_VERB_PUSH_MODES, STATE_PUSH_MODES },
  { EDITOR_VERB_DEMO_MODE, STATE_DEMO_MODE },
  { EDITOR_VERB_CLEAR_DEMO, STATE_CLEAR_DEMO },
  { EDITOR_VERB_PULL_EACH_MODE, STATE_PULL_EACH_MODE },
  { EDITOR_VERB_PUSH_EACH_MODE, STATE_PUSH_EACH_MODE },
  { EDITOR_VERB_TRANSMIT_VL, STATE_TRANSMIT_MODE_VL },
  { EDITOR_VERB_LISTEN_VL, STATE_LISTEN_MODE_VL },
  { EDITOR_VERB_SET_GLOBAL_BRIGHTNESS, STATE_SET_GLOBAL_BRIGHTNESS },
  { EDITOR_VERB_GET_GLOBAL_BRIGHTNESS, STATE_GET_GLOBAL_BRIGHTNESS },
  { EDITOR_VERB_SET_BEHAVIOUR, STATE_SET_BEHAVIOUR },
  { EDITOR_VERB_GET_NUM_DEVICES, STATE_GET_NUM_DEVICES },
};
#define NUM_COMMANDS (sizeof(commands) / sizeof(commands[0]))

void EditorConnection::handleCommand()
{
  if (m_receiveBuffer.size() < 1) {
    return;
  }
  for (uint32_t i = 0; i < NUM_COMMANDS; ++i) {
    // commands are just one letter, don't consume it yet so we can compare
    // each cmd in the list, this probably should be a lookup table
    char receiveCmd = m_receiveBuffer.data()[0];
    // if the command matches
    if (receiveCmd != commands[i].cmd[0]) {
      continue;
    }
    // then consume the data from the receive buffer and update the state
    m_receiveBuffer.consume8();
    m_state = commands[i].cmdState;
    // we have now received at least one command, do not allow resetting
    m_allowReset = false;
    // don't need to check any more commands
    break;
  }
}

void EditorConnection::handleState()
{
  // operate on the state of the editor connection
  switch (m_state) {
  // -------------------------------
  //  Disconnected
  case STATE_DISCONNECTED:
  default:
    // not connected yet so check for connections
    if (!detectConnection()) {
      break;
    }
    // a connection was found, say hello
    m_state = STATE_GREETING;
    break;

  // -------------------------------
  //  Send Greeting
  case STATE_GREETING:
    if (Bluetooth::isConnected()) {
      // must give bluetooth a second befoore sending the hello
      Time::delayMilliseconds(2000);
    }
    // send the hello greeting with our version number and build time
    writeData(EDITOR_VERB_GREETING);
    m_state = STATE_IDLE;
    break;

  // -------------------------------
  //  Chillin
  case STATE_IDLE:
    // handle any errors that may have occurred last run
    handleErrors();
    // parse the receive buffer for any commands from the editor
    handleCommand();
    // watch for disconnects
    if (!isConnectedReal()) {
      Leds::holdAll(RGB_RED);
      leaveMenu(true);
    }
    break;

  // -------------------------------
  //  Send Modes to PC
  case STATE_PULL_MODES:
    // editor requested pull modes, send the modes
    sendModes();
    m_state = STATE_PULL_MODES_SEND;
    break;
  case STATE_PULL_MODES_SEND:
    // recive the send modes ack from the editor
    if (receiveMessage(EDITOR_VERB_PULL_MODES_DONE) == RV_WAIT) {
      // just wait
      break;
    }
    m_state = STATE_PULL_MODES_DONE;
    break;
  case STATE_PULL_MODES_DONE:
    // send our acknowledgement that the modes were sent
    writeData(EDITOR_VERB_PULL_MODES_ACK);
    // go idle
    m_state = STATE_IDLE;
    break;

  // -------------------------------
  //  Receive Modes from PC
  case STATE_PUSH_MODES:
    // now say we are ready
    writeData(EDITOR_VERB_READY);
    // move to receiving
    m_state = STATE_PUSH_MODES_RECEIVE;
    break;
  case STATE_PUSH_MODES_RECEIVE:
    // receive the modes into the receive buffer
    if (receiveModes() == RV_WAIT) {
      // just keep waiting
      break;
    }
    // success modes were received send the done
    m_state = STATE_PUSH_MODES_DONE;
    break;
  case STATE_PUSH_MODES_DONE:
    writeData(EDITOR_VERB_PUSH_MODES_ACK);
    m_state = STATE_IDLE;
    break;

  // -------------------------------
  //  Demo Mode from PC
  case STATE_DEMO_MODE:
    // now say we are ready
    writeData(EDITOR_VERB_READY);
    // move to receiving
    m_state = STATE_DEMO_MODE_RECEIVE;
    break;
  case STATE_DEMO_MODE_RECEIVE:
    // receive the modes into the receive buffer
    if (receiveDemoMode() == RV_WAIT) {
      // just wait
      break;
    }
    // success modes were received send the done
    m_state = STATE_DEMO_MODE_DONE;
    break;
  case STATE_DEMO_MODE_DONE:
    // say we are done
    writeData(EDITOR_VERB_DEMO_MODE_ACK);
    m_state = STATE_IDLE;
    break;

  // -------------------------------
  //  Reset Demo to Nothing
  case STATE_CLEAR_DEMO:
    clearDemo();
    writeData(EDITOR_VERB_CLEAR_DEMO_ACK);
    m_state = STATE_IDLE;
    break;

  // -------------------------------
  //  Send Mode to Duo
  case STATE_TRANSMIT_MODE_VL:
#if VL_ENABLE_SENDER == 1
    // immediately load the mode and send it now
    VLSender::send(&m_previewMode);
#endif
    m_state = STATE_TRANSMIT_MODE_VL_DONE;
    break;
  case STATE_TRANSMIT_MODE_VL_DONE:
    // done transmitting
    writeData(EDITOR_VERB_TRANSMIT_VL_ACK);
    m_state = STATE_IDLE;
    break;

  // -------------------------------
  //  Receive Mode from Duo
  case STATE_LISTEN_MODE_VL:
#if VL_ENABLE_RECEIVER == 1
    // immediately load the mode and send it now
    VLReceiver::beginReceiving();
#endif
    m_state = STATE_LISTEN_MODE_VL_LISTEN;
    break;
  case STATE_LISTEN_MODE_VL_LISTEN:
    // immediately load the mode and send it now
    showReceiveModeVL();
    if (receiveModeVL() == RV_WAIT) {
      break;
    }
    m_state = STATE_LISTEN_MODE_VL_DONE;
    break;
  case STATE_LISTEN_MODE_VL_DONE:
    // done transmitting
    m_state = STATE_IDLE;
    break;

  // -------------------------------
  //  Send Modes to PC Safer
  case STATE_PULL_EACH_MODE:
    // editor requested pull modes, send the modes
    sendModeCount();
    m_state = STATE_PULL_EACH_MODE_COUNT;
    break;
  case STATE_PULL_EACH_MODE_COUNT:
    if (receiveMessage(EDITOR_VERB_PULL_EACH_MODE_ACK) == RV_WAIT) {
      // just wait
      break;
    }
    if (Modes::numModes() == 0) {
      m_state = STATE_PULL_EACH_MODE_DONE;
    } else {
      // backup the old mode index so we can return to it
      m_previousModeIndex = Modes::curModeIndex();
      // switch to mode 0 to ensure we start at the beginning
      Modes::setCurMode(0);
      m_state = STATE_PULL_EACH_MODE_SEND;
    }
    break;
  case STATE_PULL_EACH_MODE_SEND:
    // send the current mode
    sendCurMode();
    // wait for the ack
    m_state = STATE_PULL_EACH_MODE_WAIT;
    break;
  case STATE_PULL_EACH_MODE_WAIT:
    // recive the ack from the editor to send next mode
    if (receiveMessage(EDITOR_VERB_PULL_EACH_MODE_ACK) == RV_WAIT) {
      // just wait
      break;
    }
    // if there is still more modes
    if (Modes::curModeIndex() < (Modes::numModes() - 1)) {
      // then iterate to the next mode and send
      Modes::nextMode();
      m_state = STATE_PULL_EACH_MODE_SEND;
    } else {
      // otherwise done sending modes
      m_state = STATE_PULL_EACH_MODE_DONE;
    }
    break;
  case STATE_PULL_EACH_MODE_DONE:
    // send our acknowledgement that the modes were sent
    writeData(EDITOR_VERB_PULL_EACH_MODE_DONE);
    // switch back to the previous mode
    Modes::setCurMode(m_previousModeIndex);
    // go idle
    m_state = STATE_IDLE;
    break;

  // -------------------------------
  //  Receive Modes from PC Safer
  case STATE_PUSH_EACH_MODE:
    // editor requested to push modes, find out how many
    // ack the command and wait for the amount of modes
    writeData(EDITOR_VERB_PUSH_EACH_MODE_ACK);
    m_state = STATE_PUSH_EACH_MODE_COUNT;
    break;
  case STATE_PUSH_EACH_MODE_COUNT:
    if (receiveModeCount() == RV_WAIT) {
      // just wait
      break;
    }
    // the linked devices shouldn't get a half finished list
    GroupSync::holdModes();
    // clear modes and start receiving
    Modes::clearModes();
    // write out an ack
    writeData(EDITOR_VERB_PUSH_EACH_MODE_ACK);
    // ready to receive a mode
    m_state = STATE_PUSH_EACH_MODE_RECEIVE;
    break;
  case STATE_PUSH_EACH_MODE_RECEIVE:
    // receive the modes into the receive buffer
    if (receiveMode() == RV_WAIT) {
      // just wait
      break;
    }
    writeData(EDITOR_VERB_PUSH_EACH_MODE_ACK);
    if (m_numModesToReceive > 0) {
      m_numModesToReceive--;
    }
    if (!m_numModesToReceive) {
      // success modes were received send the done
      m_state = STATE_PUSH_EACH_MODE_DONE;
    }
    break;
  case STATE_PUSH_EACH_MODE_DONE:
    // the new list could be shorter
    if (Modes::curModeIndex() >= Modes::numModes()) {
      Modes::setCurMode(0);
    }
    // send the new modes to the linked devices too
    GroupSync::shareModes();
    // save the new modes
    Modes::saveStorage();
    // did originally receive/send a DONE message here but it wasn't working
    // on lightshow.lol so just skip to IDLE
    m_state = STATE_IDLE;
    break;

  // -------------------------------
  //  Set Global Brightness
  case STATE_SET_GLOBAL_BRIGHTNESS:
    writeData(EDITOR_VERB_READY);
    m_state = STATE_SET_GLOBAL_BRIGHTNESS_RECEIVE;
    break;
  case STATE_SET_GLOBAL_BRIGHTNESS_RECEIVE:
    // set the brightness of the device
    if (receiveBrightness() == RV_WAIT) {
      // just keep waiting
      break;
    }
    m_state = STATE_IDLE;
    break;

  // -------------------------------
  //  Get Global Brightness
  case STATE_GET_GLOBAL_BRIGHTNESS:
    sendBrightness();
    m_state = STATE_IDLE;
    break;

  // -------------------------------
  //  Set Behaviour
  case STATE_SET_BEHAVIOUR:
    writeData(EDITOR_VERB_READY);
    m_state = STATE_SET_BEHAVIOUR_RECEIVE;
    break;
  case STATE_SET_BEHAVIOUR_RECEIVE:
    // set the brightness of the device
    if (receiveBehaviour() == RV_WAIT) {
      // just keep waiting
      break;
    }
    m_state = STATE_IDLE;
    break;

  // -------------------------------
  //  Get Number of Linked Devices
  case STATE_GET_NUM_DEVICES:
    sendNumDevices();
    m_state = STATE_IDLE;
    break;
  }
}

void EditorConnection::showEditor()
{
  switch (m_state) {
  case STATE_DISCONNECTED:
    Leds::clearAll();
    Leds::blinkAll(250, 150, RGB_WHITE0);
    break;
  case STATE_IDLE:
    // undo the behaviours of last tick, see Behaviours::restoreModeLeds
    Behaviours::restoreModeLeds();
    m_previewMode.play();
    Behaviours::update();
    break;
  default:
    // do nothing!
    // Note if you clear the leds while selecting color
    // it may make the color selection choppy
    break;
  }
}

void EditorConnection::receiveData()
{
  // there must be room for a whole mode or it would never finish arriving
  if (m_receiveBuffer.size() >= (MAX_MODE_SIZE * 2)) {
    return;
  }
  // Otherwise, read more from Serial
  readData(m_receiveBuffer);
}

void EditorConnection::sendModes()
{
  ByteStream modesBuffer;
  Modes::saveToBuffer(modesBuffer);
  writeData(modesBuffer);
}

void EditorConnection::sendModeCount()
{
  ByteStream buffer;
  buffer.serialize8(Modes::numModes());
  writeData(buffer);
}

void EditorConnection::sendCurMode()
{
  ByteStream modeBuffer;
  Mode *cur = Modes::curMode();
  if (!cur) {
    // ??
    return;
  }
  if (!cur->saveToBuffer(modeBuffer)) {
    // ??
    return;
  }
  writeData(modeBuffer);
}

void EditorConnection::sendCurModeVL()
{
#if VL_ENABLE_SENDER == 1
  m_state = STATE_TRANSMIT_MODE_VL;
#endif
}

void EditorConnection::listenModeVL()
{
#if VL_ENABLE_RECEIVER == 1
  m_state = STATE_LISTEN_MODE_VL;
#endif
}

ReturnCode EditorConnection::sendBrightness()
{
  ByteStream brightnessBuf;
  if (!brightnessBuf.serialize8(Leds::getBrightness())) {
    return RV_FAIL;
  }
  writeData(brightnessBuf);
  return RV_OK;
}

ReturnCode EditorConnection::sendNumDevices()
{
  ByteStream devicesBuf;
  if (!devicesBuf.serialize8(GroupSync::numDevices())) {
    return RV_FAIL;
  }
  writeData(devicesBuf);
  return RV_OK;
}

ReturnCode EditorConnection::receiveBuffer(ByteStream &buffer)
{
  // need at least the buffer size first
  uint32_t size = 0;
  if (m_receiveBuffer.size() < sizeof(size)) {
    // wait, not enough data available yet
    return RV_WAIT;
  }
  // grab the size out of the start
  m_receiveBuffer.resetUnserializer();
  size = m_receiveBuffer.peek32();
  if (m_receiveBuffer.size() < (size + sizeof(size))) {
    // don't unserialize yet, not ready
    return RV_WAIT;
  }
  // okay unserialize now, first unserialize the size
  if (!m_receiveBuffer.consume32(&size)) {
    // this shouldn't fail!
    return RV_FAIL;
  }
  // create a new ByteStream that will hold the full buffer of data
  if (!buffer.init(size)) {
    return RV_FAIL;
  }
  // then copy everything from the receive buffer into the rawdata
  // which is going to overwrite the crc/size/flags of the ByteStream
  if (!m_receiveBuffer.consume(size, buffer.rawData())) {
    return RV_FAIL;
  }
  buffer.sanity();
  if (!buffer.checkCRC()) {
    buffer.clear();
    // return true otherwise we'll get locked in this state forever
    return RV_FAIL;
  }
  return RV_OK;
}

ReturnCode EditorConnection::receiveModes()
{
  // create a new ByteStream that will hold the full buffer of data
  ByteStream buf;
  m_rv = receiveBuffer(buf);
  if (m_rv != RV_OK) {
    return m_rv;
  }
  GroupSync::holdModes();
  if (!Modes::loadFromBuffer(buf)) {
    return RV_FAIL;
  }
  // send the new modes to the linked devices too
  GroupSync::shareModes();
  if (!Modes::saveStorage()) {
    return RV_FAIL;
  }
  return RV_OK;
}

ReturnCode EditorConnection::receiveModeCount()
{
  ByteStream buf;
  m_rv = receiveBuffer(buf);
  if (m_rv != RV_OK) {
    return m_rv;
  }
  // unserialize the mode count
  if (!buf.consume8(&m_numModesToReceive)) {
    return RV_FAIL;
  }
  if (m_numModesToReceive > MAX_MODES) {
    return RV_FAIL;
  }
  // good mode count
  return RV_OK;
}

ReturnCode EditorConnection::receiveMode()
{
  ByteStream buf;
  m_rv = receiveBuffer(buf);
  if (m_rv != RV_OK) {
    return m_rv;
  }
  // unserialize the mode into the demo mode
  if (!Modes::addModeFromBuffer(buf)) {
    return RV_FAIL;
  }
  return RV_OK;
}

ReturnCode EditorConnection::receiveDemoMode()
{
  // create a new ByteStream that will hold the full buffer of data
  ByteStream buf;
  m_rv = receiveBuffer(buf);
  if (m_rv != RV_OK) {
    return m_rv;
  }
  // unserialize the mode into the demo mode
  if (!m_previewMode.loadFromBuffer(buf)) {
    // failure
    return RV_FAIL;
  }
  return RV_OK;
}

ReturnCode EditorConnection::receiveMessage(const char *message)
{
  size_t len = strlen(message);
  // wait for the editor to ack the idle
  if (m_receiveBuffer.size() < len) {
    return RV_WAIT;
  }
  if (memcmp(m_receiveBuffer.data(), message, len) != 0) {
    return RV_FAIL;
  }
  if (!m_receiveBuffer.consume((uint32_t)len)) {
    return RV_FAIL;
  }
  // we have now received at least one command, do not allow resetting
  m_allowReset = false;
  return RV_OK;
}

ReturnCode EditorConnection::receiveBrightness()
{
  // create a new ByteStream that will hold the full buffer of data
  ByteStream buf;
  m_rv = receiveBuffer(buf);
  if (m_rv != RV_OK) {
    // RV_WAIT or RV_FAIL
    return m_rv;
  }
  if (!buf.size()) {
    // failure
    return RV_FAIL;
  }
  uint8_t brightness = 255;
  if (!buf.consume8(&brightness) || brightness == 0) {
    // they should never send 0 brightness
    return RV_FAIL;
  }
  if (brightness > 0) {
    Leds::setBrightness(brightness);
    Modes::saveHeader();
  }
  return RV_OK;
}

ReturnCode EditorConnection::receiveBehaviour()
{
  // create a new ByteStream that will hold the full buffer of data
  ByteStream buf;
  m_rv = receiveBuffer(buf);
  if (m_rv != RV_OK) {
    // RV_WAIT or RV_FAIL
    return m_rv;
  }
  if (!buf.size()) {
    // failure
    return RV_FAIL;
  }
  // load the behaviours
  if (!Behaviours::unserialize(buf)) {
    return RV_FAIL;
  }
  return RV_OK;
}

ReturnCode EditorConnection::receiveModeVL()
{
#if VL_ENABLE_RECEIVER == 1
  // if reveiving new data set our last data time
  if (VLReceiver::onNewData()) {
    m_timeOutStartTime = Time::getCurtime();
    // if our last data was more than time out duration reset the recveiver
  } else if (m_timeOutStartTime > 0 && (m_timeOutStartTime + MAX_TIMEOUT_DURATION) < Time::getCurtime()) {
    VLReceiver::resetVLState();
    m_timeOutStartTime = 0;
    return RV_WAIT;
  }
  // check if the VLReceiver has a full packet available
  if (!VLReceiver::dataReady()) {
    // nothing available yet
    return RV_WAIT;
  }
  DEBUG_LOG("Mode ready to receive! Receiving...");
  // receive the VL mode into the current mode
  if (!VLReceiver::receiveMode(&m_previewMode)) {
    ERROR_LOG("Failed to receive mode");
    return RV_FAIL;
  }
  DEBUG_LOGF("Success receiving mode: %u", m_previewMode.getPatternID());
  if (!Modes::updateCurMode(&m_previewMode)) {
    return RV_FAIL;
  }
#endif
  ByteStream modeBuffer;
  if (!m_previewMode.saveToBuffer(modeBuffer)) {
    return RV_FAIL;
  }
  writeData(modeBuffer);
  return RV_OK;
}

void EditorConnection::showReceiveModeVL()
{
#if VL_ENABLE_RECEIVER == 1
  if (VLReceiver::isReceiving()) {
    // using uint32_t to avoid overflow, the result should be within 10 to 255
    //Leds::setAll(RGBColor(0, VLReceiver::percentReceived(), 0));
    Leds::setRange(LED_0, (LedPos)(((uint32_t)VLReceiver::percentReceived() * LED_COUNT) / 100), RGB_GREEN6);
  } else {
    Leds::setAll(RGB_WHITE0);
  }
#endif
}

bool EditorConnection::detectConnection()
{
  if (Bluetooth::isConnected() || Bluetooth::checkBluetooth()) {
    // detected bluetooth
    m_isBluetooth = true;
    return true;
  }
  if (SerialComs::isConnected() || SerialComs::checkSerial()) {
    // detected serial
    m_isBluetooth = false;
    // shut bluetooth down
    Bluetooth::cleanup();
    return true;
  }
  return false;
}

bool EditorConnection::isConnected()
{
  return m_isBluetooth ? Bluetooth::isConnected() : SerialComs::isConnected();
}

bool EditorConnection::isConnectedReal()
{
  return m_isBluetooth ? Bluetooth::isConnected() : SerialComs::isConnectedReal();
}

void EditorConnection::readData(ByteStream &buffer)
{
  if (m_isBluetooth) {
    Bluetooth::read(buffer);
  } else {
    SerialComs::read(buffer);
  }
}

void EditorConnection::writeData(ByteStream &buffer)
{
  if (m_isBluetooth) {
    Bluetooth::write(buffer);
  } else {
    SerialComs::write(buffer);
  }
}

void EditorConnection::writeData(const char *message)
{
  if (m_isBluetooth) {
    Bluetooth::write(message);
  } else {
    SerialComs::write(message);
  }
}
