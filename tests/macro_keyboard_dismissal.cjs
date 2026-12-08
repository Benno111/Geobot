// Source-wiring regression check. Native IME behavior still needs device testing.
const fs = require("node:fs");
const path = require("node:path");

function checkKeyboardDismissal(source) {
  const cases = [
    ["Mobile-only keyboard dismissal with null-safe search input", /void dismissMacroSearchKeyboard\(LoadMacroLayer\* layer\) \{\s*#if defined\(GEODE_IS_ANDROID\) \|\| defined\(GEODE_IS_IOS\)\s*if \(layer->searchInput\)\s*layer->searchInput->unfocus\(\);\s*#else\s*\(void\)layer;\s*#endif\s*\}/],
    ["Load dismisses before loading or confirmation", /void MacroCell::onLoad\(CCObject\*\) \{\s*dismissMacroSearchKeyboard\(static_cast<LoadMacroLayer\*>\(loadLayer\)\);\s*if \(Global::get\(\)\.macro\.inputs\.empty\(\) \|\| isMerge\)/],
    ["Individual selection dismisses before toggling", /void MacroCell::onSelect\(CCObject\*\) \{\s*dismissMacroSearchKeyboard\(static_cast<LoadMacroLayer\*>\(loadLayer\)\);\s*selectMacro\(true\);/],
    ["Select All dismisses before toggling", /void LoadMacroLayer::onSelectAll\(CCObject\* obj\) \{\s*dismissMacroSearchKeyboard\(this\);\s*bool on/]
  ];
  return cases.filter(([,pattern])=>!pattern.test(source)).map(([name])=>name);
}

const source = fs.readFileSync(path.join(__dirname, "../src/ui/load_macro_layer.cpp"), "utf8");
const failures = checkKeyboardDismissal(source);
if (failures.length) {
    for (const failure of failures) console.error("FAIL: " + failure);
    process.exitCode = 1;
} else {
    console.log("PASS: macro selection keyboard dismissal wiring");
}
