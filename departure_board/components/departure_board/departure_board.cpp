#include "departure_board.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace esphome::departure_board {
namespace {

using tessera::Font;
using tessera::Hue;
namespace ui = tessera::ui;

constexpr size_t MAX_DEPARTURES = 12;
constexpr size_t MAX_ROWS = 4;
constexpr int CANCELLED = -1;
constexpr int SECONDS_PER_MINUTE = 60;

struct Departure {
  uint32_t epoch{};
  std::string line;
  std::string destination;
  int delay_seconds{};
};

struct Row {
  lv_obj_t *pill{};
  lv_obj_t *line{};
  lv_obj_t *service{};
  lv_obj_t *countdown{};
  lv_obj_t *destination{};
  lv_obj_t *disruption{};

  void show(bool visible) const {
    ui::show(pill, visible);
    ui::show(line, visible);
    ui::show(service, visible);
    ui::show(countdown, visible);
    ui::show(destination, visible);
    ui::show(disruption, visible);
  }
};

enum class DataStatus { CHOOSE, WAITING, UNAVAILABLE, READY };
enum class Source { AGGREGATED, DIRECT };

Hue line_hue(std::string_view line) {
  if (line.starts_with("R")) return Hue::RED;
  if (line.starts_with("S")) return Hue::GREEN;
  if (line.starts_with("U")) return Hue::BLUE;
  if (line.starts_with("ICE") || line.starts_with("IC") || line.starts_with("EC")) return Hue::PURPLE;
  return Hue::INDIGO;
}

class BoardTile : public tessera::Tile {
 public:
  BoardTile(const tessera::Plugin *plugin, Source source) : plugin_(plugin), source_(source) {}

  void create(const tessera::TileContext &context) override {
    width_ = context.width;
    status_ = context.entity && *context.entity ? DataStatus::WAITING : DataStatus::CHOOSE;
    gap_ = std::max(3, ui::px(5));
    station_ = std::string_view(context.options["layout"] | "classic") == "station";

    const int headline_height = ui::cap_height(Font::HEADLINE);
    const int body_height = ui::cap_height(Font::BODY);
    const int compact_width = ui::text_width("00:00  |  RB100", Font::TITLE) +
                              ui::text_width(tessera::format(plugin_->text("countdown"), 120), Font::BODY) + gap_;
    stacked_ = width_ < compact_width && context.height >= ui::cap_height(Font::TITLE) + 2 * body_height + 2 * gap_;
    hero_font_ = width_ >= ui::px(160) && context.height >= headline_height + body_height + 3 * gap_
                     ? Font::HEADLINE
                     : Font::TITLE;
    if (stacked_ && context.height < ui::cap_height(hero_font_) + 2 * body_height + 2 * gap_) hero_font_ = Font::TITLE;
    int minimum_row = ui::cap_height(hero_font_) + body_height + 3 * gap_ + (stacked_ ? body_height + gap_ : 0);
    if (station_) {
      station_wide_ = width_ >= ui::px(290);
      hero_font_ = station_wide_ ? Font::HEADLINE : Font::TITLE;
      station_gap_ = station_wide_ ? gap_ : std::max(2, gap_ / 2);
      station_time_height_ = ui::cap_height(hero_font_);
      pill_width_ = ui::text_width("RB100", hero_font_) + 3 * gap_;
      pill_height_ = station_time_height_ + 2 * station_gap_;
      station_row_height_ = station_wide_
          ? std::max(pill_height_, station_time_height_ + gap_ + body_height)
          : std::max(pill_height_, station_time_height_) + 2 * body_height + 2 * station_gap_;
      minimum_row = station_row_height_ + (station_wide_ ? 3 * gap_ : gap_);
    }
    const int heading_space = ui::cap_height(Font::TITLE) + 2 * gap_;
    const bool heading_fits = context.height >= heading_space + 3 * minimum_row;
    const int start = heading_fits ? heading_space : std::max(2, ui::px(2));
    capacity_ = std::clamp<size_t>((context.height - start) / std::max(1, minimum_row), 1, MAX_ROWS);
    row_pitch_ = std::min((context.height - start) / static_cast<int>(capacity_), minimum_row + 4 * gap_);
    start_ = start;

    message_ = ui::label(context.parent, Font::TITLE);
    if (heading_fits) {
      heading_ = ui::label(context.parent, Font::TITLE, theme::MUTED);
      ui::set_text(heading_, plugin_->text("heading"));
      ui::put(heading_, 0, 0, width_);
    }
    for (size_t i = 0; i < capacity_; ++i) {
      Row &row = rows_[i];
      if (station_) {
        row.pill = ui::block(context.parent, theme::INK);
        lv_obj_set_style_radius(row.pill, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(row.pill, LV_OPA_COVER, 0);
        lv_obj_set_size(row.pill, pill_width_, pill_height_);
        row.line = ui::label(context.parent, hero_font_, theme::ON_ACCENT);
        lv_obj_set_style_text_align(row.line, LV_TEXT_ALIGN_CENTER, 0);
      }
      row.service = ui::label(context.parent, hero_font_);
      row.countdown = ui::label(context.parent, Font::BODY);
      row.destination = ui::label(context.parent, station_wide_ ? Font::TITLE : Font::BODY);
      row.disruption = ui::label(context.parent, Font::BODY);
    }
    on_theme();
  }

  void on_state(JsonObjectConst data) override {
    count_ = 0;
    const char *state = data["state"] | "";
    if (!*state) {
      if (data["wait"].is<const char *>()) status_ = DataStatus::UNAVAILABLE;
      return;
    }
    const JsonObjectConst attributes = data["attributes"].as<JsonObjectConst>();
    if (std::string(state) == "unavailable" || std::string(state) == "unknown") {
      status_ = DataStatus::UNAVAILABLE;
      return;
    }
    if (source_ == Source::DIRECT) {
      read_direct(attributes);
      if (heading_) {
        const char *name = data["name"] | "";
        const bool fits = *name && ui::text_width(name, Font::TITLE) <= width_;
        ui::set_text(heading_, fits ? name : plugin_->text("heading"));
      }
    } else {
      read_aggregated(attributes);
    }
  }

  void read_aggregated(JsonObjectConst attributes) {
    const JsonArrayConst epochs = attributes["board_epochs"].as<JsonArrayConst>();
    const JsonArrayConst lines = attributes["board_lines"].as<JsonArrayConst>();
    const JsonArrayConst destinations = attributes["board_destinations"].as<JsonArrayConst>();
    const JsonArrayConst delays = attributes["board_delays"].as<JsonArrayConst>();
    if (epochs.isNull()) {
      status_ = DataStatus::UNAVAILABLE;
      return;
    }
    status_ = DataStatus::READY;
    const size_t limit = std::min({MAX_DEPARTURES, epochs.size(), lines.size(), destinations.size(), delays.size()});
    for (size_t i = 0; i < limit; ++i) {
      const auto epoch = epochs[i].as<uint32_t>();
      const char *line = lines[i] | "";
      if (epoch && *line) departures_[count_++] = {epoch, line, destinations[i] | "", delays[i].as<int>()};
    }
  }

  void on_tick(uint32_t now) override {
    size_t shown = 0;
    for (size_t i = 0; i < count_ && shown < capacity_; ++i) {
      const auto &departure = departures_[i];
      if (now && static_cast<int64_t>(departure.epoch) + SECONDS_PER_MINUTE <= now) continue;
      render_row(rows_[shown], departure, now, start_ + static_cast<int>(shown) * row_pitch_);
      ++shown;
    }
    for (size_t i = shown; i < capacity_; ++i) rows_[i].show(false);
    if (heading_) ui::show(heading_, shown > 0);
    ui::show(message_, shown == 0);
    if (shown == 0) {
      const char *key = status_ == DataStatus::CHOOSE ? "choose"
                        : status_ == DataStatus::WAITING ? "waiting"
                        : status_ == DataStatus::UNAVAILABLE ? "unavailable"
                                                             : "empty";
      ui::set_text(message_, plugin_->text(key));
      ui::put(message_, 0, 0, width_);
    }
  }

  void on_theme() override {
    if (heading_) ui::set_color(heading_, theme::MUTED);
    ui::set_color(message_, theme::INK);
    for (size_t i = 0; i < capacity_; ++i) {
      const Row &row = rows_[i];
      ui::set_color(row.service, theme::INK);
      if (row.line) ui::set_color(row.line, theme::ON_ACCENT);
      ui::set_color(row.countdown, theme::INK);
      ui::set_color(row.destination, theme::INK);
      ui::set_tone(row.disruption, tessera::Tone::ALERT, theme::INK);
    }
  }

 private:
  void read_direct(JsonObjectConst attributes) {
    static constexpr std::array<const char *, 3> EPOCH_KEYS{"at_0", "at_1", "at_2"};
    static constexpr std::array<const char *, 3> LINE_KEYS{"line_0", "line_1", "line_2"};
    static constexpr std::array<const char *, 3> DESTINATION_KEYS{"to_0", "to_1", "to_2"};
    const JsonArrayConst entries = attributes["entries"].as<JsonArrayConst>();
    if (entries.isNull()) {
      status_ = DataStatus::UNAVAILABLE;
      return;
    }
    status_ = DataStatus::READY;
    const JsonArrayConst delays = attributes["delays"].as<JsonArrayConst>();
    const JsonArrayConst cancellations = attributes["cancellations"].as<JsonArrayConst>();
    // Missing keys compact a mapped list. Use a list only when its rows still align.
    const bool aligned_delays = delays.size() == entries.size();
    const bool aligned_cancellations = cancellations.size() == entries.size();
    for (size_t i = 0; i < std::min(entries.size(), EPOCH_KEYS.size()); ++i) {
      const auto epoch = attributes[EPOCH_KEYS[i]].as<uint32_t>();
      const char *line = attributes[LINE_KEYS[i]] | "";
      if (!epoch || !*line) continue;
      const auto cancelled = aligned_cancellations && cancellations[i].as<int>() != 0;
      const int delay = aligned_delays ? std::max(0, delays[i].as<int>()) : 0;
      departures_[count_++] = {epoch, line, attributes[DESTINATION_KEYS[i]] | "", cancelled ? CANCELLED : delay};
    }
  }

  void right_label(lv_obj_t *label, const std::string &text, int y, int width) const {
    ui::set_text(label, text);
    ui::show(label, !text.empty());
    if (!text.empty()) ui::put(label, width_ - width, y, width);
  }

  std::string fit_destination(const Departure &departure, Font font, int width) const {
    std::string name = departure.destination.empty() ? plugin_->text("unknown_destination") : departure.destination;
    const size_t qualifier = name.rfind(" (");
    if (ui::text_width(name, font) > width && qualifier != std::string::npos && name.back() == ')') name.resize(qualifier);
    return name;
  }

  int station_meta_width() const { return station_wide_ ? std::min(width_ / 3, ui::px(126)) : width_; }

  void render_station(const Row &row, const Departure &departure, const char *clock, const std::string &remaining,
                      const std::string &disruption, bool cancelled, int y) const {
    const int body_height = ui::cap_height(Font::BODY);
    const int pill_y = station_wide_ ? y + (station_row_height_ - pill_height_) / 2 : y;
    row.show(true);
    const auto fill = lv_color_mix(ui::pigment(line_hue(departure.line)), ui::color(theme::SCRIM), 205);
    lv_obj_set_style_bg_color(row.pill, fill, 0);
    ui::put(row.pill, 0, pill_y);
    ui::set_text(row.line, departure.line);
    ui::put(row.line, 0, pill_y + station_gap_, pill_width_);

    const int time_y = station_wide_ ? y : y + (pill_height_ - station_time_height_) / 2;
    right_label(row.service, clock, time_y, ui::text_width(clock, hero_font_));
    ui::set_tone(row.countdown, cancelled ? tessera::Tone::ALERT : tessera::Tone::NORMAL, theme::INK);

    const int destination_x = station_wide_ ? pill_width_ + 2 * gap_ : 0;
    const int time_lane = station_wide_ ? station_meta_width() : 0;
    const int destination_width = width_ - destination_x - time_lane - (station_wide_ ? gap_ : 0);
    const Font destination_font = station_wide_ ? Font::TITLE : Font::BODY;
    const int destination_y = station_wide_ ? y + (station_row_height_ - ui::cap_height(destination_font)) / 2
                                            : y + std::max(pill_height_, station_time_height_) + station_gap_;
    ui::set_text(row.destination, fit_destination(departure, destination_font, destination_width));
    ui::put(row.destination, destination_x, destination_y, destination_width);

    const int meta_y = station_wide_ ? y + station_time_height_ + gap_ : destination_y + body_height + station_gap_;
    const int delay_width = ui::text_width(disruption, Font::BODY);
    right_label(row.disruption, disruption, meta_y, delay_width);
    ui::show(row.countdown, !remaining.empty());
    if (!remaining.empty()) {
      const int before_delay = delay_width + (disruption.empty() ? 0 : gap_);
      const int countdown_width = std::min(ui::text_width(remaining, Font::BODY),
                                           (station_wide_ ? time_lane : width_) - before_delay);
      ui::set_text(row.countdown, remaining);
      ui::put(row.countdown, station_wide_ ? width_ - before_delay - countdown_width : 0, meta_y, countdown_width);
    }
  }

  void render_row(const Row &row, const Departure &departure, uint32_t now, int y) const {
    const auto local = tessera::local_time(departure.epoch);
    char clock[6];
    std::snprintf(clock, sizeof(clock), "%02d:%02d", local.hour, local.minute);
    const std::string title = std::string(clock) + "  |  " + departure.line;
    const bool cancelled = departure.delay_seconds == CANCELLED;
    const std::string disruption = departure.delay_seconds > 0
        ? tessera::format(plugin_->text("delay"), (static_cast<long>(departure.delay_seconds) + 59) / 60)
        : "";
    std::string remaining;
    if (now && !cancelled) {
      const auto seconds = static_cast<int64_t>(departure.epoch) - now;
      const auto minutes = (seconds + 30) / SECONDS_PER_MINUTE;
      remaining = minutes > 0 ? tessera::format(plugin_->text("countdown"), static_cast<long>(minutes))
                              : plugin_->text("now");
      if (station_ && minutes > 0 && !disruption.empty() &&
          ui::text_width(remaining, Font::BODY) + gap_ + ui::text_width(disruption, Font::BODY) > station_meta_width()) {
        remaining = tessera::format(plugin_->text("countdown_short"), static_cast<long>(minutes));
      }
    }
    if (cancelled) remaining = plugin_->text("cancelled");
    if (station_) {
      render_station(row, departure, clock, remaining, disruption, cancelled, y);
      return;
    }

    const int remaining_width = ui::text_width(remaining, Font::BODY);
    const int title_width = width_ - (stacked_ || remaining.empty() ? 0 : remaining_width + gap_);
    const Font title_font = ui::text_width(title, hero_font_) <= title_width ? hero_font_ : Font::TITLE;
    ui::show(row.service, true);
    ui::set_font(row.service, title_font);
    ui::set_text(row.service, title);
    const int title_bottom = ui::put(row.service, 0, y, title_width);
    ui::set_tone(row.countdown, cancelled ? tessera::Tone::ALERT : tessera::Tone::NORMAL, theme::INK);
    const int detail_y = y + ui::cap_height(hero_font_) + gap_;
    const int status_y = stacked_ ? detail_y + ui::cap_height(Font::BODY) + gap_ : detail_y;
    if (stacked_) {
      ui::show(row.countdown, !remaining.empty());
      if (!remaining.empty()) {
        ui::set_text(row.countdown, remaining);
        ui::put(row.countdown, 0, status_y, remaining_width);
      }
    } else {
      right_label(row.countdown, remaining, std::max(y, title_bottom - ui::cap_height(Font::BODY)), remaining_width);
    }

    const int disruption_width = ui::text_width(disruption, Font::BODY);
    const int destination_width = width_ - (stacked_ || disruption.empty() ? 0 : disruption_width + gap_);
    ui::show(row.destination, true);
    ui::set_text(row.destination, fit_destination(departure, Font::BODY, destination_width));
    ui::put(row.destination, 0, detail_y, destination_width);
    right_label(row.disruption, disruption, status_y, disruption_width);
  }

  const tessera::Plugin *plugin_;
  const Source source_;
  std::array<Departure, MAX_DEPARTURES> departures_;
  std::array<Row, MAX_ROWS> rows_;
  size_t count_{};
  size_t capacity_{};
  int width_{};
  int start_{};
  int gap_{};
  int row_pitch_{};
  int pill_width_{};
  int pill_height_{};
  int station_gap_{};
  int station_time_height_{};
  int station_row_height_{};
  bool station_{};
  bool station_wide_{};
  bool stacked_{};
  Font hero_font_{Font::TITLE};
  DataStatus status_{DataStatus::CHOOSE};
  lv_obj_t *heading_{};
  lv_obj_t *message_{};
};

}  // namespace

void DepartureBoard::setup() {
  add_tile("board", [this]() { return new BoardTile(this, Source::AGGREGATED); });
  add_tile("source", [this]() { return new BoardTile(this, Source::DIRECT); });
}

}  // namespace esphome::departure_board
