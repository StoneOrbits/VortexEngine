#ifndef BEHAVIOURS_NODE_H
#define BEHAVIOURS_NODE_H

#include <stdint.h>
#include "../VortexConfig.h"
#include "../Random/Random.h"
#include "Behaviours.h"

class VortexEngine;

class BehaviourNode
{
public:
  BehaviourNode(VortexEngine &engine, Behaviours::NodeType type);
  virtual ~BehaviourNode();

  void addInput(BehaviourNode *n);
  BehaviourNode *input(uint8_t i) const;
  uint8_t inputCount() const;
  Behaviours::NodeType type() const;
  virtual float evaluate() = 0;

  float param1;
  float param2;

protected:
  // reference to engine
  VortexEngine &m_engine;

  BehaviourNode *m_inputs[MAX_BEHAVIOUR_INPUTS];
  uint8_t m_inputCount;
  Behaviours::NodeType m_type;
  float m_cached;

  friend class Behaviours;
};

/* ===== INPUT ===== */

class NodeTime : public BehaviourNode { public: NodeTime(VortexEngine &engine); float evaluate(); };
class NodeDeltaTime : public BehaviourNode { public: NodeDeltaTime(VortexEngine &engine); float evaluate(); };
class NodeRandom : public BehaviourNode { public: NodeRandom(VortexEngine &engine); float evaluate(); Random m_rand; };
class NodeConstant : public BehaviourNode { public: NodeConstant(VortexEngine &engine); float evaluate(); };

class NodeAccelMotion : public BehaviourNode { public: NodeAccelMotion(VortexEngine &engine); float evaluate(); };
class NodeAccelNormalized : public BehaviourNode { public: NodeAccelNormalized(VortexEngine &engine); float evaluate(); };
class NodeAccelCurved : public BehaviourNode { public: NodeAccelCurved(VortexEngine &engine); float evaluate(); };
class NodeAccelFiltered : public BehaviourNode { public: NodeAccelFiltered(VortexEngine &engine); float evaluate(); };
class NodeAccelDirX : public BehaviourNode { public: NodeAccelDirX(VortexEngine &engine); float evaluate(); };
class NodeAccelDirY : public BehaviourNode { public: NodeAccelDirY(VortexEngine &engine); float evaluate(); };
class NodeAccelDirZ : public BehaviourNode { public: NodeAccelDirZ(VortexEngine &engine); float evaluate(); };
class NodeAccelPitch : public BehaviourNode { public: NodeAccelPitch(VortexEngine &engine); float evaluate(); };
class NodeAccelRoll : public BehaviourNode { public: NodeAccelRoll(VortexEngine &engine); float evaluate(); };
class NodeAccelTilt : public BehaviourNode { public: NodeAccelTilt(VortexEngine &engine); float evaluate(); };

/* ===== MODIFIER ===== */

class NodeAbs : public BehaviourNode { public: NodeAbs(VortexEngine &engine); float evaluate(); };
class NodeAdd : public BehaviourNode { public: NodeAdd(VortexEngine &engine); float evaluate(); };
class NodeSubtract : public BehaviourNode { public: NodeSubtract(VortexEngine &engine); float evaluate(); };
class NodeMultiply : public BehaviourNode { public: NodeMultiply(VortexEngine &engine); float evaluate(); };
class NodeDivide : public BehaviourNode { public: NodeDivide(VortexEngine &engine); float evaluate(); };

class NodeMin : public BehaviourNode { public: NodeMin(VortexEngine &engine); float evaluate(); };
class NodeMax : public BehaviourNode { public: NodeMax(VortexEngine &engine); float evaluate(); };

class NodeClamp : public BehaviourNode { public: NodeClamp(VortexEngine &engine); float evaluate(); };
class NodeRemap : public BehaviourNode { public: NodeRemap(VortexEngine &engine); float evaluate(); };

class NodeCurve : public BehaviourNode { public: NodeCurve(VortexEngine &engine); float evaluate(); };
class NodeSmoothstep : public BehaviourNode { public: NodeSmoothstep(VortexEngine &engine); float evaluate(); };

class NodeSin : public BehaviourNode { public: NodeSin(VortexEngine &engine); float evaluate(); };
class NodeCos : public BehaviourNode { public: NodeCos(VortexEngine &engine); float evaluate(); };

class NodeThreshold : public BehaviourNode { public: NodeThreshold(VortexEngine &engine); float evaluate(); };
class NodeGreater : public BehaviourNode { public: NodeGreater(VortexEngine &engine); float evaluate(); };
class NodeLess : public BehaviourNode { public: NodeLess(VortexEngine &engine); float evaluate(); };

class NodeLerp : public BehaviourNode { public: NodeLerp(VortexEngine &engine); float evaluate(); };
class NodeSelect : public BehaviourNode { public: NodeSelect(VortexEngine &engine); float evaluate(); };

/* ===== FUNCTIONAL ===== */

class NodeModeBlend : public BehaviourNode { public: NodeModeBlend(VortexEngine &engine); float evaluate(); };
class NodeModeAdd : public BehaviourNode { public: NodeModeAdd(VortexEngine &engine); float evaluate(); };

class NodeBrightnessShift : public BehaviourNode { public: NodeBrightnessShift(VortexEngine &engine); float evaluate(); };
class NodeColorShift : public BehaviourNode { public: NodeColorShift(VortexEngine &engine); float evaluate(); };
class NodePatternShift : public BehaviourNode { public: NodePatternShift(VortexEngine &engine); float evaluate(); };

#endif