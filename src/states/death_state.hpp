#pragma once

#include "states/game_state.hpp"
#include "states/run.hpp"

// ============================================================================
// DeathState — what the run came to, and the way into the next
// ============================================================================
// Permadeath: nothing carries over. The state reads the finished Run and asks
// for a new one (GameState::requestNewRun); Application throws this one away
// and builds the next from another seed.
// ============================================================================
class DeathState : public GameState {
public:
  DeathState(const Run &run, CaptureSink *capture);

  void update(float dt, const InputState &in) override;
  void render(const InputState &in) override;
  void snapshot(Telemetry &out) const override;

private:
  const Run &m_run;
  CaptureSink *m_capture;
  float m_time = 0.0f;
};
