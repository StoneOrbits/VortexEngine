#include "Accelerometer.h"

#if ACCELEROMETER_ENABLE == 1
#include "../VortexEngine.h"

#include <math.h>

// Sampling Rate
//
// The real sensor produces new data at 100hz, the simulated sensor is sampled
// at the same rate so the filters below behave the same as on the device
#define SAMPLE_RATE_HZ 100

Accelerometer::Accelerometer(VortexEngine &engine) :
  m_engine(engine),
  m_initialized(false),
  m_lastSample({ 0, 0, 0 }),
  m_simSample(restSample()),
  m_gravSeeded(false),
  // gravity estimate in mg, starts as 1g straight down but is replaced by the
  // first real sample so the device doesn't report motion while it settles
  m_gravX(0.0f),
  m_gravY(0.0f),
  m_gravZ(1000.0f),
  m_linX(0.0f),
  m_linY(0.0f),
  m_linZ(0.0f),
  m_motion(0.0f),
  m_normalized(0.0f),
  m_curved(0.0f),
  m_filtered(0.0f),
  m_dirX(0.0f),
  m_dirY(0.0f),
  m_dirZ(1.0f),
  m_pitch(0.0f),
  m_roll(0.0f),
  m_tilt(0.0f),
  m_lastSampleTime(0)
{
}

Accelerometer::~Accelerometer()
{
}

bool Accelerometer::init()
{
  m_initialized = true;
  return true;
}

bool Accelerometer::available()
{
  return m_initialized;
}

bool Accelerometer::setRange(uint8_t g)
{
  // the simulated sensor has no range, readings are given in mg directly
  (void)g;
  return false;
}

void Accelerometer::cleanup()
{
  m_initialized = false;
  m_gravSeeded = false;
}

void Accelerometer::setSimulatedSample(int32_t x_mg, int32_t y_mg, int32_t z_mg)
{
  m_simSample.x_mg = x_mg;
  m_simSample.y_mg = y_mg;
  m_simSample.z_mg = z_mg;
}

// SAMPLE FUNCTION
bool Accelerometer::sample()
{
  if (!m_initialized) {
    return false;
  }

  // sample the held simulated reading at the real sensor's data rate
  uint32_t interval = m_engine.time().getTickrate() / SAMPLE_RATE_HZ;
  if (!interval) {
    interval = 1;
  }
  uint32_t now = m_engine.time().getCurtime();
  if (m_lastSampleTime && (now - m_lastSampleTime) < interval) {
    return false;
  }
  m_lastSampleTime = now;

  m_lastSample = m_simSample;
  return true;
}

// Update function to sample the sensor and calculate the values for this tick
bool Accelerometer::update()
{
  // attempt to sample the sensor each update, new data only arrives at the
  // sensor's data rate (100hz) which is much slower than the engine ticks, so
  // only run the filters when there is a new sample. Otherwise the filters
  // would be fed the same sample many times and their timing would depend on
  // the engine tickrate instead of the sample rate
  // TODO: Create sampling rate constant to allow configuring sample rate
  if (!sample()) {
    return false;
  }

  // Convert to float
  float fx = (float)m_lastSample.x_mg;
  float fy = (float)m_lastSample.y_mg;
  float fz = (float)m_lastSample.z_mg;

  // seed the gravity estimate with the first real sample so there is no
  // false burst of motion at startup while the estimate converges
  if (!m_gravSeeded) {
    m_gravX = fx;
    m_gravY = fy;
    m_gravZ = fz;
    m_gravSeeded = true;
  }

  // Direction vector
  float mag = sqrtf(fx * fx + fy * fy + fz * fz);
  if (mag > 0.0001f) {
    float inv = 1.0f / mag;
    m_dirX = fx * inv;
    m_dirY = fy * inv;
    m_dirZ = fz * inv;
  } else {
    m_dirX = 0.0f;
    m_dirY = 0.0f;
    m_dirZ = 0.0f;
  }

  // Gravity estimation (low-pass), per sample at 100hz this has a time
  // constant of about half a second
  const float alpha = 0.98f;
  m_gravX = m_gravX * alpha + fx * (1.0f - alpha);
  m_gravY = m_gravY * alpha + fy * (1.0f - alpha);
  m_gravZ = m_gravZ * alpha + fz * (1.0f - alpha);

  // Linear acceleration
  m_linX = fx - m_gravX;
  m_linY = fy - m_gravY;
  m_linZ = fz - m_gravZ;

  // Motion magnitude
  m_motion = sqrtf(m_linX * m_linX + m_linY * m_linY + m_linZ * m_linZ);
  m_normalized = m_motion / 1000.0f;
  if (m_normalized > 1.0f) m_normalized = 1.0f;
  m_curved = m_normalized * m_normalized;

  // Low-pass filter, per sample at 100hz this settles in about 70ms
  m_filtered = m_filtered * 0.85f + m_curved * 0.15f;

  // Tilt calculation
  float gMag = sqrtf(m_gravX * m_gravX + m_gravY * m_gravY + m_gravZ * m_gravZ);
  if (gMag > 0.0001f) {
    float nx = m_gravX / gMag;
    float ny = m_gravY / gMag;
    float nz = m_gravZ / gMag;
    m_roll = atan2f(ny, nz);
    m_pitch = atan2f(-nx, sqrtf(ny * ny + nz * nz));
    m_tilt = sqrtf(nx * nx + ny * ny);
  } else {
    m_roll = 0.0f;
    m_pitch = 0.0f;
    m_tilt = 0.0f;
  }
  return true;
}

#endif
