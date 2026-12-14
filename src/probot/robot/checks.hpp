#pragma once
#include <probot/robot/state.hpp>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

// Optional sketch hook. The same user task calls it after each INIT loop.
void preMatchChecks() __attribute__((weak));

namespace probot::checks {
  enum class State : uint8_t { Pending, Ready, Warning, Blocked };
  constexpr size_t MAX_CHECKS = 8;

  namespace detail {
    struct Row {
      char name[24];
      char note[48];
      State state;
    };
    struct Report {
      Row rows[MAX_CHECKS]{};
      uint8_t count = 0;
      bool invalid = false;
      bool ready = true;
    };
    struct Snapshot {
      Report report{};
      uint32_t session = 1;
      bool complete = false;
    };

    inline core::Mux mux;
    inline Snapshot published;
    // Only the user task writes the draft; HTTP sees completed reports only.
    inline Report* draft = nullptr;
    inline robot::OpMode currentMode = robot::OpMode::TELEOP;

    inline void invalidate() {
      core::MuxGuard guard(mux);
      if (++published.session == 0) ++published.session;
      published.complete = false;
    }
    inline uint32_t session() {
      core::MuxGuard guard(mux);
      return published.session;
    }
    inline Snapshot snapshot() {
      core::MuxGuard guard(mux);
      return published;
    }
    inline bool readyLocked() {
      return published.complete && published.report.ready && !published.report.invalid;
    }
    inline bool canStart() {
      if (!::preMatchChecks) return true;
      core::MuxGuard guard(mux);
      return readyLocked();
    }
    inline bool commitStart(uint32_t now, robot::StateService& rs, robot::Phase phase) {
      core::MuxGuard guard(mux);
      if (::preMatchChecks && !readyLocked()) return false;
      return rs.startIfInitialized(now, phase, ::preMatchChecks != nullptr);
    }

    // A complete hook invocation is a fresh checklist, including an empty one
    // for modes with no requirements. Never publish across a selection change.
    inline void evaluate(uint32_t expected, robot::OpMode mode, void (*hook)()) {
      Report report{};
      currentMode = mode;
      draft = &report;
      hook();
      draft = nullptr;
      core::MuxGuard guard(mux);
      if (published.session != expected) return;
      published.report = report;
      published.complete = true;
    }

    inline bool validText(const char* text, size_t capacity, bool allowEmpty) {
      if (!text) return false;
      bool content = false;
      for (size_t i = 0; i < capacity; ++i) {
        unsigned char ch = static_cast<unsigned char>(text[i]);
        if (!ch) return allowEmpty || content;
        if (ch < 32 || ch == 127) return false;
        if (ch != ' ') content = true;
      }
      return false;
    }

    // Names and notes are validated before publication. Only quotes and
    // backslashes need escaping. Capacity covers eight worst-case rows.
    constexpr size_t JSON_CAPACITY = 1536;
    inline bool toJson(const Snapshot& s, char* out, size_t size) {
      if (size < JSON_CAPACITY) return false;
      char* p = out;
      p += snprintf(p, size, "{\"session\":%lu,\"complete\":%s,\"invalid\":%s,\"ready\":%s,\"items\":[",
                    (unsigned long)s.session, s.complete ? "true" : "false",
                    s.complete && s.report.invalid ? "true" : "false",
                    s.complete && s.report.ready && !s.report.invalid ? "true" : "false");
      auto quoted = [&p](const char* text) {
        *p++ = '"';
        for (; *text; ++text) {
          if (*text == '"' || *text == '\\') *p++ = '\\';
          *p++ = *text;
        }
        *p++ = '"';
      };
      for (uint8_t i = 0; s.complete && i < s.report.count; ++i) {
        const auto& row = s.report.rows[i];
        if (i) *p++ = ',';
        *p++ = '[';
        quoted(row.name);
        *p++ = ',';
        *p++ = char('0' + static_cast<uint8_t>(row.state));
        *p++ = ',';
        quoted(row.note);
        *p++ = ']';
      }
      memcpy(p, "]}", 3);
      return true;
    }
  }

  inline robot::OpMode mode() { return detail::currentMode; }

  inline bool set(const char* name, State state, const char* note = "") {
    auto* report = detail::draft;
    if (!report) return false;
    if (report->count >= MAX_CHECKS ||
        !detail::validText(name, sizeof(detail::Row::name), false) ||
        !detail::validText(note, sizeof(detail::Row::note), true) ||
        static_cast<uint8_t>(state) > static_cast<uint8_t>(State::Blocked)) {
      report->invalid = true;
      return false;
    }
    for (uint8_t i = 0; i < report->count; ++i) {
      if (strcmp(report->rows[i].name, name) == 0) {
        report->invalid = true;
        return false;
      }
    }
    auto& row = report->rows[report->count++];
    strcpy(row.name, name);
    strcpy(row.note, note);
    row.state = state;
    if (state == State::Blocked || state == State::Pending) report->ready = false;
    return true;
  }
  inline bool set(const char* name, bool ready, const char* note = "") {
    return set(name, ready ? State::Ready : State::Blocked, ready ? "" : note);
  }
}
