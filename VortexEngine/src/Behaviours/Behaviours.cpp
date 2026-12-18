#include "Behaviours.h"
#include "BehaviourNode.h"

#include "../VortexEngine.h"
#include "../Modes/Modes.h"
#include "../Storage/Storage.h"

#include <string.h>

Behaviours::Behaviours(VortexEngine &engine) :
  m_engine(engine),
  m_nodes(),
  m_nodeCount(0),
  m_otherMode(engine),
  m_modeLeds(engine),
  m_modeLedsTime(0),
  m_haveModeLeds(false),
  m_otherLeds(engine),
  m_haveOtherLeds(false)
{
}

Behaviours::~Behaviours()
{
  clear();
}

bool Behaviours::init()
{
  memset(m_nodes, 0, sizeof(m_nodes));

  //// create some default behaviour
  //uint8_t blendNode = create(NODE_MODE_BLEND,
  //  0.0f,   // threshold
  //  0.25f   // ramp
  //);
  //uint8_t filteredNode = create(NODE_INPUT_ACCEL_FILTERED);
  //connect(filteredNode, blendNode);

  //ByteStream test;
  //serialize(test);
  //unserialize(test);

  return true;
}

void Behaviours::cleanup()
{
  clear();
}

void Behaviours::update()
{
  bool anyFunctional = false;
  for (uint8_t i = 0; i < m_nodeCount; i++) {
    if (m_nodes[i] && isFunctional(m_nodes[i]->type())) {
      anyFunctional = true;
      break;
    }
  }
  if (!anyFunctional) {
    m_haveModeLeds = false;
    return;
  }
  // keep what the mode drew so it can be put back before it plays next tick
  m_modeLeds.resizeToLedCount();
  m_engine.leds().stashAll(m_modeLeds);
  m_modeLedsTime = m_engine.time().getCurtime();
  m_haveModeLeds = true;
  // the outputs that mix in the other mode go first, then the ones that change
  // the leds as they are (brightness, color, pattern shift) so those apply to
  // the mixed result. Otherwise a blend after a brightness shift would mix in
  // the other mode at full brightness
  for (uint8_t pass = 0; pass < 2; pass++) {
    bool mixing = (pass == 0);
    for (uint8_t i = 0; i < m_nodeCount; i++) {
      auto &node = m_nodes[i];
      if (node && isFunctional(node->type()) && isModeMixing(node->type()) == mixing) {
        node->evaluate();
      }
    }
  }
}

void Behaviours::restoreModeLeds()
{
  if (!m_haveModeLeds) {
    return;
  }
  m_haveModeLeds = false;
  // only if it was stashed on the tick right before this one, otherwise
  // something else (a menu) has drawn since and this would be stale
  if (m_engine.time().getCurtime() != m_modeLedsTime + 1) {
    return;
  }
  m_engine.leds().restoreAll(m_modeLeds);
}

void Behaviours::playOtherMode(LedStash &out)
{
  m_otherLeds.resizeToLedCount();
  if (m_haveOtherLeds) {
    m_engine.leds().restoreAll(m_otherLeds);
  } else {
    m_engine.leds().clearAll();
  }
  m_otherMode.play();
  m_engine.leds().stashAll(m_otherLeds);
  m_haveOtherLeds = true;
  out.resizeToLedCount();
  m_engine.leds().stashAll(out);
}

bool Behaviours::serialize(ByteStream &stream)
{
  stream.clear();

  // serialize the engine version into the modes buffer
  m_engine.serializeVersion(stream);

  if (!stream.serialize8(m_nodeCount)) {
    return false;
  }

  for (uint8_t i = 0; i < m_nodeCount; i++) {
    BehaviourNode *n = m_nodes[i];
    if (!stream.serialize8((uint8_t)n->type())) {
      return false;
    }
    if (!stream.serialize32(*(uint32_t *)&n->param1)) {
      return false;
    }
    if (!stream.serialize32(*(uint32_t *)&n->param2)) {
      return false;
    }
    if (!stream.serialize8(n->m_inputCount)) {
      return false;
    }
    for (uint8_t j = 0; j < n->m_inputCount; j++) {
      uint8_t index = 255;
      for (uint8_t k = 0; k < m_nodeCount; k++) {
        if (m_nodes[k] == n->m_inputs[j]) {
          index = k;
          break;
        }
      }
      if (!stream.serialize8(index)) {
        return false;
      }
    }
  }

  return true;
}

bool Behaviours::unserialize(ByteStream &stream)
{
  clear();

  uint8_t major = 0;
  uint8_t minor = 0;
  // unserialize the vortex version
  if (!stream.unserialize8(&major)) {
    return false;
  }
  if (!stream.unserialize8(&minor)) {
    return false;
  }
  // check the version for incompatibility
  if (!m_engine.checkVersion(major, minor)) {
    // incompatible version
    ERROR_LOGF("Incompatible savefile version: %u.%u", major, minor);
    return false;
  }

  uint8_t count;
  if (!stream.unserialize8(&count)) {
    return false;
  }
  if (count > MAX_BEHAVIOUR_NODES) {
    return false;
  }

  BehaviourNode *tempInputs[MAX_BEHAVIOUR_NODES][MAX_BEHAVIOUR_INPUTS];
  uint8_t tempCounts[MAX_BEHAVIOUR_NODES];

  for (uint8_t i = 0; i < count; i++) {
    uint8_t typeVal;
    if (!stream.unserialize8(&typeVal)) {
      return false;
    }
    BehaviourNode *n = createNodeByType((NodeType)typeVal);
    if (!n) {
      return false;
    }
    if (!stream.unserialize32((uint32_t *)&n->param1)) {
      return false;
    }
    if (!stream.unserialize32((uint32_t *)&n->param2)) {
      return false;
    }

    uint8_t inputCount;
    if (!stream.unserialize8(&inputCount)) {
      return false;
    }
    tempCounts[i] = inputCount;
    for (uint8_t j = 0; j < inputCount; j++) {
      uint8_t idx;
      if (!stream.unserialize8(&idx)) {
        return false;
      }
      tempInputs[i][j] = (BehaviourNode *)(uintptr_t)idx;
    }
    m_nodes[i] = n;
  }
  m_nodeCount = count;
  for (uint8_t i = 0; i < count; i++) {
    BehaviourNode *n = m_nodes[i];
    for (uint8_t j = 0; j < tempCounts[i]; j++) {
      uint8_t idx = (uint8_t)(uintptr_t)tempInputs[i][j];
      if (idx >= m_nodeCount) {
        return false;
      }
      n->addInput(m_nodes[idx]);
    }
  }
  return true;
}

void Behaviours::clear()
{
  for (uint8_t i = 0; i < m_nodeCount; i++) {
    delete m_nodes[i];
  }
  m_nodeCount = 0;
}

void Behaviours::copyNextMode()
{
  uint8_t numModes = m_engine.modes().numModes();
  if (!numModes) {
    return;
  }
  // take copy of next mode, the device does this by switching to the next mode
  // and back but here that would change the mode switch time and state that the
  // tests record, so just copy it out of storage without switching
  uint8_t nextIndex = (m_engine.modes().curModeIndex() + 1) % numModes;
  m_engine.modes().copyMode(nextIndex, m_otherMode);
  // it starts over so it hasn't drawn anything yet
  m_haveOtherLeds = false;
}

uint8_t Behaviours::nodeCount()
{
  return m_nodeCount;
}

BehaviourNode *Behaviours::node(uint8_t index)
{
  if (index >= m_nodeCount)
    return nullptr;

  return m_nodes[index];
}

uint8_t Behaviours::create(NodeType type, float param1, float param2)
{
  if (m_nodeCount >= MAX_BEHAVIOUR_NODES)
    return 255;

  BehaviourNode *n = createNodeByType(type);
  if (!n)
    return 255;

  n->param1 = param1;
  n->param2 = param2;

  m_nodes[m_nodeCount] = n;

  return m_nodeCount++;
}

bool Behaviours::connect(uint8_t from, uint8_t to)
{
  if (from >= m_nodeCount || to >= m_nodeCount)
    return false;

  m_nodes[to]->addInput(m_nodes[from]);

  return true;
}

BehaviourNode *Behaviours::createNodeByType(NodeType type)
{
  switch (type) {

    // ===== INPUT =====
  case NODE_INPUT_TIME: return new NodeTime(m_engine);
  case NODE_INPUT_DELTA_TIME: return new NodeDeltaTime(m_engine);
  case NODE_INPUT_RANDOM: return new NodeRandom(m_engine);
  case NODE_INPUT_CONSTANT: return new NodeConstant(m_engine);

  case NODE_INPUT_ACCEL_MOTION: return new NodeAccelMotion(m_engine);
  case NODE_INPUT_ACCEL_NORMALIZED: return new NodeAccelNormalized(m_engine);
  case NODE_INPUT_ACCEL_CURVED: return new NodeAccelCurved(m_engine);
  case NODE_INPUT_ACCEL_FILTERED: return new NodeAccelFiltered(m_engine);
  case NODE_INPUT_ACCEL_DIR_X: return new NodeAccelDirX(m_engine);
  case NODE_INPUT_ACCEL_DIR_Y: return new NodeAccelDirY(m_engine);
  case NODE_INPUT_ACCEL_DIR_Z: return new NodeAccelDirZ(m_engine);
  case NODE_INPUT_ACCEL_PITCH: return new NodeAccelPitch(m_engine);
  case NODE_INPUT_ACCEL_ROLL: return new NodeAccelRoll(m_engine);
  case NODE_INPUT_ACCEL_TILT: return new NodeAccelTilt(m_engine);

    // ===== MODIFIER =====
  case NODE_MODIFIER_ABS: return new NodeAbs(m_engine);
  case NODE_MODIFIER_ADD: return new NodeAdd(m_engine);
  case NODE_MODIFIER_SUBTRACT: return new NodeSubtract(m_engine);
  case NODE_MODIFIER_MULTIPLY: return new NodeMultiply(m_engine);
  case NODE_MODIFIER_DIVIDE: return new NodeDivide(m_engine);

  case NODE_MODIFIER_MIN: return new NodeMin(m_engine);
  case NODE_MODIFIER_MAX: return new NodeMax(m_engine);

  case NODE_MODIFIER_CLAMP: return new NodeClamp(m_engine);
  case NODE_MODIFIER_REMAP: return new NodeRemap(m_engine);

  case NODE_MODIFIER_CURVE: return new NodeCurve(m_engine);
  case NODE_MODIFIER_SMOOTHSTEP: return new NodeSmoothstep(m_engine);

  case NODE_MODIFIER_SIN: return new NodeSin(m_engine);
  case NODE_MODIFIER_COS: return new NodeCos(m_engine);

  case NODE_MODIFIER_THRESHOLD: return new NodeThreshold(m_engine);
  case NODE_MODIFIER_GREATER: return new NodeGreater(m_engine);
  case NODE_MODIFIER_LESS: return new NodeLess(m_engine);

  case NODE_MODIFIER_LERP: return new NodeLerp(m_engine);
  case NODE_MODIFIER_SELECT: return new NodeSelect(m_engine);

    // ===== FUNCTIONAL =====
  case NODE_FUNCTIONAL_MODE_BLEND: return new NodeModeBlend(m_engine);
  case NODE_FUNCTIONAL_MODE_ADD: return new NodeModeAdd(m_engine);

  case NODE_FUNCTIONAL_BRIGHTNESS_SHIFT: return new NodeBrightnessShift(m_engine);
  case NODE_FUNCTIONAL_COLOR_SHIFT: return new NodeColorShift(m_engine);
  case NODE_FUNCTIONAL_PATTERN_SHIFT: return new NodePatternShift(m_engine);

  default: return nullptr;
  }
}
