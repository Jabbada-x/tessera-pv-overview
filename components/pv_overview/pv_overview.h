#pragma once
#include <memory>
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::pv_overview {

class SolarHistory;

// The plugin: an ESPHome component and a tessera::Plugin. It registers its tile types in setup().
class PvOverview : public Component, public tessera::Plugin {
 public:
  void on_message(JsonObjectConst message) override;
  void show_statistics(const std::shared_ptr<SolarHistory> &source, int tile);
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
 private:
  friend class SolarHistory;
  SolarHistory *histories_ = nullptr;
  std::weak_ptr<SolarHistory> opening_;
};

}  // namespace esphome::pv_overview

