#pragma once
#include "solar_history.h"

namespace esphome::pv_overview {
namespace ui = tessera::ui;
using tessera::Font;

inline std::string amount(PvOverview *owner, double value, model::Kind kind) {
  if (!std::isfinite(value)) return "—";
  if (kind == model::Kind::POWER) {
    char watts[40];
    std::snprintf(watts, sizeof(watts), "%.0f W", value);
    return watts;
  }
  std::string text = model::format(value, kind);
  if (!std::strcmp(owner->text("decimal"), ","))
    std::replace(text.begin(), text.end(), '.', ',');
  return text;
}

class SolarCard : public tessera::Card {
 public:
  SolarCard(PvOverview *owner, std::shared_ptr<SolarHistory> source)
      : owner_(owner), source_(std::move(source)) {}
  void open(const tessera::CardContext &c) override {
    width_ = c.width;
    int line = ui::line_height(Font::BODY);
    auto label = [&](int x, int y, int width) {
      auto part = ui::label(c.parent, Font::BODY, theme::INK);
      lv_obj_set_pos(part, x, y);
      lv_obj_set_width(part, width);
      return part;
    };
    today_ = label(0, 0, width_);
    max_ = label(0, line, width_);
    detail_ = label(0, 3 * line, width_);
    top_ = 4 * line;
    bottom_ = c.height - line;
    for (int i = 0; i < 7; ++i) {
      bars_[i] = ui::block(c.parent, theme::MARK_AMBER);
      dates_[i] = label(i * width_ / 7, bottom_, width_ / 7);
      lv_obj_set_style_text_align(dates_[i], LV_TEXT_ALIGN_CENTER, 0);
    }
    on_tick(tessera::epoch());
  }
  void on_tick(uint32_t now) override {
    if (source_) source_->tick(now);
    paint(now);
  }
  void on_state(JsonObjectConst data) override {
    if (!source_) return;
    auto e = data["entities"]["today"];
    if (!e.isNull()) source_->today = model::parse(e["state"] | "",
        e["attributes"]["unit_of_measurement"] | "", model::Kind::ENERGY, e["updated"] | 0u);
  }
  void on_tap() override {
    auto p = tessera::tap_point();
    if (p.x < 0 || p.x >= width_ || p.y < top_ || p.y >= bottom_ + ui::line_height(Font::BODY)) return;
    int i = p.x * 7 / width_;
    selected_ = selected_ == i ? -1 : i;
    paint(tessera::epoch());
  }
  void on_theme() override { paint(tessera::epoch()); }
 private:
  void paint(uint32_t now) {
    double today = source_ && model::status(source_->today, now, source_->max_age) == model::Status::OK
                     ? source_->today.value : NAN;
    ui::set_text(today_, std::string(owner_->text("today")) + "   " + amount(owner_, today, model::Kind::ENERGY));
    ui::set_text(max_, std::string(owner_->text("peak")) + "   " + amount(owner_, source_ ? source_->peak : NAN, model::Kind::POWER));
    std::string detail = owner_->text("week");
    double highest = 0;
    if (source_) for (double d : source_->days) if (std::isfinite(d)) highest = std::max(highest, d);
    for (int i = 0; i < 7; ++i) {
      double value = source_ ? source_->days[i] : NAN;
      uint32_t stamp = source_ ? source_->stamps[i] : 0;
      // Anchor missing days around local noon, including on DST transitions.
      if (!stamp && now > 9 * 86400) {
        auto t = tessera::local_time(now);
        stamp = now - (7 - i) * 86400 + (12 - t.hour) * 3600;
      }
      auto date = tessera::local_time(stamp);
      ui::set_text(dates_[i], stamp ? std::to_string(date.day) : "");
      ui::set_color(dates_[i], theme::MUTED);
      if (selected_ == i)
        detail = (stamp ? tessera::date_text(stamp) + " · " : "") + amount(owner_, value, model::Kind::ENERGY);
      if (std::isfinite(value) && bottom_ > top_) {
        int h = highest > 0 ? std::max(1, int(value / highest * (bottom_ - top_))) : 1;
        int left = i * width_ / 7;
        lv_obj_set_pos(bars_[i], left + ui::px(2), bottom_ - h);
        lv_obj_set_size(bars_[i], std::max(1, (i+1)*width_/7-left-2*ui::px(2)), h);
        ui::set_fill(bars_[i], tessera::Tone::NORMAL, selected_ == i ? theme::ACCENT : theme::MARK_AMBER);
        lv_obj_clear_flag(bars_[i], LV_OBJ_FLAG_HIDDEN);
      } else lv_obj_add_flag(bars_[i], LV_OBJ_FLAG_HIDDEN);
    }
    if (selected_ < 0 && (!source_ || source_->ids[1].empty())) detail = owner_->text("need_meter");
    ui::set_text(detail_, detail);
    for (auto *part : {today_, max_, detail_}) ui::set_color(part, theme::INK);
  }
  PvOverview *owner_;
  std::shared_ptr<SolarHistory> source_;
  int width_ = 0, top_ = 0, bottom_ = 0, selected_ = -1;
  lv_obj_t *today_{}, *max_{}, *detail_{};
  std::array<lv_obj_t *, 7> bars_{}, dates_{};
};
}
