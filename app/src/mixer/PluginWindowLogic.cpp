// LKA Campus plug-in window rules (see PluginWindowLogic.h). AGPLv3.
#include "PluginWindowLogic.h"

namespace campus::pluginwindow
{
juce::String toString (KeyTarget t) { return t == KeyTarget::plugin ? "plugin" : "campus"; }

KeyTarget keyTargetFromString (const juce::String& s)
{
    return s.trim().equalsIgnoreCase ("plugin") ? KeyTarget::plugin : KeyTarget::campus;
}

juce::String keyButtonText (KeyTarget t) { return t == KeyTarget::plugin ? "Keys: Plug-in" : "Keys: Campus"; }

juce::String keyButtonTooltip (KeyTarget t)
{
    return t == KeyTarget::plugin
        ? "Every key goes to the plug-in (for typing preset names). Click to give Campus its shortcuts back."
        : "Campus shortcuts (Space, Ctrl+S, tool letters...) work while this window has focus; other keys go to the plug-in. Click to give the plug-in every key.";
}

std::optional<juce::KeyPress> keyFromVirtualKey (int v, juce::ModifierKeys mods, juce::juce_wchar mappedChar, bool extended)
{
    using K = juce::KeyPress;
    juce::ignoreUnused (extended);   // JUCE gives both Enter keys as returnKey
    auto make = [&] (int code, juce::juce_wchar text = 0) { return std::optional<K> (K (code, mods, text)); };

    switch (v)
    {
        case vk::shift: case vk::control: case vk::menu: case vk::lwin: case vk::rwin:
            return std::nullopt;
        case vk::space:     return make (K::spaceKey, ' ');
        case vk::returnKey: return make (K::returnKey);
        case vk::escape:    return make (K::escapeKey);
        case vk::back:      return make (K::backspaceKey);
        case vk::tab:       return make (K::tabKey);
        case vk::del:       return make (K::deleteKey);
        case vk::insert:    return make (K::insertKey);
        case vk::home:      return make (K::homeKey);
        case vk::end:       return make (K::endKey);
        case vk::pageUp:    return make (K::pageUpKey);
        case vk::pageDown:  return make (K::pageDownKey);
        case vk::left:      return make (K::leftKey);
        case vk::right:     return make (K::rightKey);
        case vk::up:        return make (K::upKey);
        case vk::down:      return make (K::downKey);
        case vk::multiply:  return make (K::numberPadMultiply);
        case vk::add:       return make (K::numberPadAdd);
        case vk::separator: return make (K::numberPadSeparator);
        case vk::subtract:  return make (K::numberPadSubtract);
        case vk::decimal:   return make (K::numberPadDecimalPoint);
        case vk::divide:    return make (K::numberPadDivide);
        default: break;
    }
    if (v >= vk::lshift && v <= vk::rmenu) return std::nullopt;
    if (v >= vk::numpad0 && v <= vk::numpad9) return make (K::numberPad0 + (v - vk::numpad0));
    if (v >= vk::f1 && v <= vk::f24)
    {
        static const int f[] = { K::F1Key, K::F2Key, K::F3Key, K::F4Key, K::F5Key, K::F6Key, K::F7Key, K::F8Key,
                                 K::F9Key, K::F10Key, K::F11Key, K::F12Key, K::F13Key, K::F14Key, K::F15Key, K::F16Key,
                                 K::F17Key, K::F18Key, K::F19Key, K::F20Key, K::F21Key, K::F22Key, K::F23Key, K::F24Key };
        return make (f[v - vk::f1]);
    }
    if (v >= vk::key0 && v <= vk::key9) return make (v, (juce::juce_wchar) v);
    if (v >= vk::keyA && v <= vk::keyZ)
        return make (v, (juce::juce_wchar) (mods.isShiftDown() ? v : v - 'A' + 'a'));
    if (mappedChar > 0 && mappedChar < 0x7f && mappedChar != ' ')
        return make ((int) mappedChar, mappedChar);   // ",", ".", "-", "=" ...
    return std::nullopt;
}
} // namespace campus::pluginwindow
