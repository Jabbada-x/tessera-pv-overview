#pragma once
#include "pv_overview.h"
#include "pv_model.h"
#include <array>
#include <ctime>

namespace esphome::pv_overview {
// Shared by a visible tile and its detail card. Each source has its own request
// and cache so a missing energy counter cannot suppress the power maximum.
class SolarHistory {
 public:
  explicit SolarHistory(PvOverview *plugin) : owner(plugin), next(owner->histories_) {
    owner->histories_ = this;
    days.fill(NAN);
  }
  ~SolarHistory() {
    auto link = &owner->histories_;
    while (*link != this) link = &(*link)->next;
    *link = next;
  }
  void tick(uint32_t now) {
    if (!now) return;
    auto local = tessera::local_time(now);
    int date = local.year * 10000 + local.month * 100 + local.day;
    if (date != date_) {
      date_ = date;
      peak = NAN;
      days.fill(NAN);
      stamps.fill(0);
      requests_ = {};
    }
    for (int i = 0; i < 2; ++i) {
      auto &r = requests_[i];
      if (ids[i].empty() || now < r.due) continue;
      if (r.pending) { retry(i, now); continue; }
      JsonDocument req;
      auto data = req["data"].to<JsonObject>();
      data["statistic_ids"].to<JsonArray>().add(ids[i].c_str());
      if (!r.metadata) {
        req["ask"] = "recorder/get_statistics_metadata";
      } else {
        req["ask"] = "recorder/statistics_during_period";
        data["period"] = "day";
        data["types"].to<JsonArray>().add(i == 0 ? "max" : "change");
        time_t start = now - (i == 0 ? 2 : 9) * 86400;
        struct tm utc{};
        gmtime_r(&start, &utc);
        char stamp[24];
        strftime(stamp, sizeof(stamp), "%Y-%m-%dT%H:%M:%SZ", &utc);
        data["start_time"] = stamp;
      }
      r.pending = tessera::send(owner, req.as<JsonObjectConst>());
      r.due = now + 30;
      if (!r.pending) retry(i, now);
    }
  }
  void receive(JsonObjectConst msg) {
    auto now = tessera::epoch();
    for (int i = 0; i < 2; ++i) {
      auto &r = requests_[i];
      if (!r.pending || (msg["re"] | 0u) != r.pending) continue;
      r.pending = 0;
      if (!(msg["ok"] | false)) { retry(i, now); return; }
      auto result = msg["result"];
      if (!r.metadata) {
        auto meta = result[0];
        auto unit = model::parse("1", meta["display_unit_of_measurement"] | "",
                                 i == 0 ? model::Kind::POWER : model::Kind::ENERGY, 0);
        if (unit.status != model::Status::OK || (i == 1 && !(meta["has_sum"] | false))) {
          retry(i, now);
          return;
        }
        r.scale = unit.value;
        r.metadata = true;
        r.due = 0;
        return;
      }
      if (i == 0) peak = NAN;
      else { days.fill(NAN); stamps.fill(0); }
      for (JsonPairConst pair : result.as<JsonObjectConst>()) {
        for (JsonObjectConst row : pair.value().as<JsonArrayConst>()) {
          double start = row["start"].as<double>();
          if (start >= 1e11) start /= 1000;
          if (!(start > 0 && start <= UINT32_MAX)) continue;
          int offset = tessera::days_from_today(static_cast<uint32_t>(start));
          auto field = row[i == 0 ? "max" : "change"];
          if (!field.is<double>()) continue;
          double value = field.as<double>() * r.scale;
          if (!std::isfinite(value) || value < 0) continue;
          if (i == 0 && offset == 0) peak = value;
          if (i == 1 && offset >= -7 && offset < 0) {
            days[7 + offset] = value;
            stamps[7 + offset] = static_cast<uint32_t>(start);
          }
        }
      }
      r.metadata = false;
      r.due = now + 900;
    }
  }
  PvOverview *owner;
  SolarHistory *next;
  std::array<tessera::Text, 2> ids;
  std::array<double, 7> days;
  std::array<uint32_t, 7> stamps{};
  model::Reading today;
  double peak = NAN;
  uint32_t max_age = 0;
 private:
  struct Request {
    uint32_t pending = 0, due = 0;
    double scale = 1;
    bool metadata = false;
  };
  void retry(int i, uint32_t now) {
    requests_[i] = {};
    requests_[i].due = now + 120;
    if (i == 0) peak = NAN;
    else { days.fill(NAN); stamps.fill(0); }
  }
  int date_ = 0;
  std::array<Request, 2> requests_{};
};
}
