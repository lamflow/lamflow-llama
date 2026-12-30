#pragma once

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "lamflow/flow.hpp"

namespace lamflow_llama {

// Formats 1..N incoming Str packets into a single prompt string using
// positional placeholders {0}, {1}, ... (default: "{0}").
// Pairs cleanly with LamFlow v0.8.0 sticky_inputs (e.g. latest camera
// detections + latest Whisper speech transcript).
class PromptTemplate : public lamflow::Kernel {
 public:
  static void GetContract(lamflow::Contract& c) {
    for (size_t i = 0; i < c.NumInputs(); ++i) {
      c.InputSetBuiltin(i, LAMFLOW_TYPE_STR);
    }
    if (c.NumOutputs() > 0) c.OutputSetBuiltin(0, LAMFLOW_TYPE_STR);
  }

  ~PromptTemplate() noexcept(false) override = default;

  lamflow::Status Initialize(lamflow::Context& cc) override {
    template_ = cc.OptionStr("template", "{0}");
    default_empty_ = cc.OptionStr("default_empty", "");
    system_prompt_ = cc.OptionStr("system_prompt", "");
    return lamflow::Status::Ok();
  }

  lamflow::Status Process(lamflow::Context& cc) override {
    const size_t n = cc.NumInputs();
    if (n == 0) return lamflow::Status::Ok();

    std::vector<std::string> values(n);
    bool has_any = false;
    for (size_t i = 0; i < n; ++i) {
      if (cc.InputIsEmpty(i)) {
        values[i] = default_empty_;
        continue;
      }
      auto pkt = cc.Input(i);
      const char* s = nullptr;
      if (pkt.IsEmpty() || !pkt.AsStr(&s) || s == nullptr) {
        values[i] = default_empty_;
        continue;
      }
      has_any = true;
      values[i] = s;
    }
    if (!has_any) return lamflow::Status::Ok();

    std::string rendered;
    rendered.reserve(template_.size() + 128);

    const bool has_system_placeholder =
        template_.find("{system}") != std::string::npos;
    if (!system_prompt_.empty() && !has_system_placeholder) {
      rendered += system_prompt_;
    }

    for (size_t pos = 0; pos < template_.size();) {
      if (template_[pos] == '{') {
        const size_t close = template_.find('}', pos + 1);
        if (close != std::string::npos && close > pos + 1) {
          const std::string key = template_.substr(pos + 1, close - pos - 1);
          if (key == "system") {
            rendered += system_prompt_;
            pos = close + 1;
            continue;
          }
          bool all_digits = true;
          for (char ch : key) {
            if (ch < '0' || ch > '9') {
              all_digits = false;
              break;
            }
          }
          if (all_digits) {
            const size_t idx =
                static_cast<size_t>(std::strtoull(key.c_str(), nullptr, 10));
            if (idx < values.size()) {
              rendered += values[idx];
            } else {
              rendered += default_empty_;
            }
            pos = close + 1;
            continue;
          }
        }
      }
      rendered.push_back(template_[pos++]);
    }

    cc.CounterAdd("PromptTemplate.formatted", 1);
    cc.Emit(0, lamflow::Packet::FromStr(rendered.c_str()).At(cc.InputTimestamp()));
    return lamflow::Status::Ok();
  }

 private:
  std::string template_ = "{0}";
  std::string default_empty_;
  std::string system_prompt_;
};

}  // namespace lamflow_llama
