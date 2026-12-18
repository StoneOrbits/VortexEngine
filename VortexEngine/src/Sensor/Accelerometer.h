#ifndef ACCELEROMETER_H
#define ACCELEROMETER_H

#include "../VortexConfig.h"

#if ACCELEROMETER_ENABLE == 1

#include <inttypes.h>

class VortexEngine;

// The desktop version of the accelerometer has no real sensor, instead the
// program using VortexLib feeds it a simulated reading (for example a motion
// control panel in lightshow.lol) with setSimulatedSample(). The simulated
// reading is held and sampled at the same rate as the real sensor so that the
// processing below behaves exactly like it does on the device.
class Accelerometer
{
public:
  Accelerometer(VortexEngine &engine);
  ~Accelerometer();

  struct Sample
  {
    int32_t x_mg;
    int32_t y_mg;
    int32_t z_mg;
  };

  // Lifecycle
  bool init();
  bool available();
  bool setRange(uint8_t g);
  void cleanup();

  // Sampling & Processing
  bool sample();  // read raw sensor (rate-limited)
  bool update();  // compute motion, vectors, tilt

  // Simulated input
  // Set the reading the simulated sensor reports (in mg), it is held until it
  // is changed so to simulate motion keep feeding new readings, and to come to
  // rest set it back to restSample() (1g straight down)
  void setSimulatedSample(int32_t x_mg, int32_t y_mg, int32_t z_mg);
  const Sample &simulatedSample() const { return m_simSample; }
  static Sample restSample() { return { 0, 0, 1000 }; }

  // Raw sensor data
  // Returns the last sampled raw accelerometer values (in mg)
  const Sample &raw() const { return m_lastSample; }

  // Overall magnitude of linear acceleration (gravity removed).
  // Unit: mg (milli-g, 1 g = 1000 mg)
  // Range: 0 to sensor-dependent maximum (e.g., ~2000 mg for quick hand swings)
  // Purpose: Represents how strongly the device is accelerating in 3D space
  //          ignoring gravity, useful for detecting motion intensity.
  float motion() const { return m_motion; }

  // Normalized motion [0..1], scaled relative to ~1000 mg threshold.
  // Unitless (dimensionless)
  // Range: 0.0 to 1.0
  // Purpose: Provides a convenient scale for visual effects,
  //          where 0 = no motion, 1 = strong motion. Values above 1.0
  //          are clamped to 1.0.
  float normalized() const { return m_normalized; }

  // Quadratically curved version of normalized motion.
  // Unitless
  // Range: 0.0 to 1.0
  // Purpose: Enhances sensitivity to small motions while preserving
  //          strong movements. Small gestures produce smaller outputs,
  //          giving a smoother, non-linear response for effects.
  float curved() const { return m_curved; }

  // Smoothed (low-pass filtered) version of curved motion.
  // Unitless
  // Range: 0.0 to 1.0
  // Purpose: Reduces jitter from sensor noise and sudden spikes,
  //          producing a more stable signal suitable for LEDs, audio,
  //          or other outputs that need smooth motion representation.
  float filtered() const { return m_filtered; }

  // Linear acceleration
  // Gravity-compensated acceleration along each axis (mg)
  float linX() const { return m_linX; }
  float linY() const { return m_linY; }
  float linZ() const { return m_linZ; }

  // Direction vector
  // Unit vector representing the direction of the last measured acceleration
  float dirX() const { return m_dirX; }
  float dirY() const { return m_dirY; }
  float dirZ() const { return m_dirZ; }

  // Tilt / orientation
  // Pitch: rotation around the X-axis (radians)
  float pitch() const { return m_pitch; }
  // Roll: rotation around the Y-axis (radians)
  float roll() const { return m_roll; }
  // Overall tilt magnitude in X-Y plane (radians)
  float tilt() const { return m_tilt; }

private:
  // reference to engine
  VortexEngine &m_engine;

  // Internal state
  bool m_initialized;
  Sample m_lastSample;

  // the held reading of the simulated sensor
  Sample m_simSample;

  // whether the gravity estimate has been seeded with a real sample yet
  bool m_gravSeeded;

  // Gravity estimate
  float m_gravX;
  float m_gravY;
  float m_gravZ;

  // Linear acceleration (gravity removed)
  float m_linX;
  float m_linY;
  float m_linZ;

  // Motion metrics
  float m_motion;
  float m_normalized;
  float m_curved;
  float m_filtered;

  // Direction vector
  float m_dirX;
  float m_dirY;
  float m_dirZ;

  // Tilt
  float m_pitch;
  float m_roll;
  float m_tilt;

  // Built-in sample interval
  uint32_t m_lastSampleTime;
};
#endif

#endif
