#include "TypographyTypes.h"
#include "../core/WinUtils.h"
#include <algorithm>

namespace byteon {

JsonValue FontSpec::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("family", WideToUtf8(family));
    v.Set("sizePt", static_cast<double>(sizePt));
    v.Set("weight", weight);
    v.Set("italic", italic);
    v.Set("letterSpacing", static_cast<double>(letterSpacing));
    v.Set("tabularNumbers", tabularNumbers);
    v.Set("textScale", static_cast<double>(textScale));
    v.Set("numberAlign", static_cast<int>(numberAlign));
    v.Set("overrideGlobal", overrideGlobal);
    return v;
}

FontSpec FontSpec::FromJson(const JsonValue& v) {
    FontSpec s;
    if (!v.IsObject()) return s;
    if (v.Has("family")) s.family = Utf8ToWide(v.Get("family").AsString("Segoe UI Variable Text"));
    if (v.Has("sizePt")) s.sizePt = std::clamp(static_cast<float>(v.Get("sizePt").AsDouble(9.5)), 6.0f, 36.0f);
    if (v.Has("weight")) s.weight = std::clamp(v.Get("weight").AsInt(500), 100, 900);
    if (v.Has("italic")) s.italic = v.Get("italic").AsBool(false);
    if (v.Has("letterSpacing")) s.letterSpacing = std::clamp(static_cast<float>(v.Get("letterSpacing").AsDouble(0.0)), -2.0f, 8.0f);
    if (v.Has("tabularNumbers")) s.tabularNumbers = v.Get("tabularNumbers").AsBool(true);
    if (v.Has("textScale")) s.textScale = std::clamp(static_cast<float>(v.Get("textScale").AsDouble(1.0)), 0.70f, 1.60f);
    if (v.Has("numberAlign")) s.numberAlign = static_cast<NumberAlignment>(std::clamp(v.Get("numberAlign").AsInt(1), 0, 2));
    if (v.Has("overrideGlobal")) s.overrideGlobal = v.Get("overrideGlobal").AsBool(false);
    return s;
}

JsonValue TypographyConfig::ToJson() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("global", global.ToJson());
    v.Set("cpu", cpu.ToJson());
    v.Set("ram", ram.ToJson());
    v.Set("gpu", gpu.ToJson());
    v.Set("network", network.ToJson());
    v.Set("battery", battery.ToJson());
    v.Set("storage", storage.ToJson());
    v.Set("power", power.ToJson());
    v.Set("floatingPanel", floatingPanel.ToJson());
    v.Set("dashboard", dashboard.ToJson());
    v.Set("tooltip", tooltip.ToJson());
    return v;
}

TypographyConfig TypographyConfig::FromJson(const JsonValue& v) {
    TypographyConfig cfg;
    if (!v.IsObject()) return cfg;
    if (v.Has("global")) cfg.global = FontSpec::FromJson(v.Get("global"));
    if (v.Has("cpu")) cfg.cpu = FontSpec::FromJson(v.Get("cpu"));
    if (v.Has("ram")) cfg.ram = FontSpec::FromJson(v.Get("ram"));
    if (v.Has("gpu")) cfg.gpu = FontSpec::FromJson(v.Get("gpu"));
    if (v.Has("network")) cfg.network = FontSpec::FromJson(v.Get("network"));
    if (v.Has("battery")) cfg.battery = FontSpec::FromJson(v.Get("battery"));
    if (v.Has("storage")) cfg.storage = FontSpec::FromJson(v.Get("storage"));
    if (v.Has("power")) cfg.power = FontSpec::FromJson(v.Get("power"));
    if (v.Has("floatingPanel")) cfg.floatingPanel = FontSpec::FromJson(v.Get("floatingPanel"));
    if (v.Has("dashboard")) cfg.dashboard = FontSpec::FromJson(v.Get("dashboard"));
    if (v.Has("tooltip")) cfg.tooltip = FontSpec::FromJson(v.Get("tooltip"));
    return cfg;
}

} // namespace byteon
