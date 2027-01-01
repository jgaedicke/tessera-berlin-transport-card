#pragma once

#include "esphome/components/smart_display/plugin_api.h"
#include "esphome/core/component.h"

namespace esphome::departure_board {

class DepartureBoard : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
};

}  // namespace esphome::departure_board
