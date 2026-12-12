// LKA Campus plug-in window key hook (see PluginKeyHook.h). AGPLv3.
#if defined (_WIN32)   // windows.h first, before JUCE
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif
#include "PluginKeyHook.h"
#include "PluginWindowLogic.h"
#include <set>

namespace campus
{
#if JUCE_WINDOWS
struct PluginKeyHook::Impl
{
    explicit Impl (Callbacks c) : cb (std::move (c))
    {
        current = this;
        hook = SetWindowsHookExW (WH_GETMESSAGE, &Impl::getMessageProc, nullptr, GetCurrentThreadId());
    }
    ~Impl()
    {
        if (hook != nullptr) UnhookWindowsHookEx (hook);
        if (current == this) current = nullptr;
    }

    static LRESULT CALLBACK getMessageProc (int code, WPARAM wParam, LPARAM lParam)
    {
        // PM_REMOVE only: a PeekMessage that leaves the message queued would see it twice.
        if (code == HC_ACTION && wParam == PM_REMOVE && current != nullptr && ! current->busy)
        {
            auto* msg = reinterpret_cast<MSG*> (lParam);
            if (current->take (*msg)) msg->message = WM_NULL;   // the plug-in never sees it
        }
        return CallNextHookEx (nullptr, code, wParam, lParam);
    }

    bool inPluginWindow (HWND h) const
    {
        if (h == nullptr || ! cb.isPluginWindow) return false;
        // The editor is a child of the plug-in window; its own pop-ups may be owned by it instead.
        return cb.isPluginWindow (GetAncestor (h, GA_ROOT)) || cb.isPluginWindow (GetAncestor (h, GA_ROOTOWNER));
    }

    bool take (const MSG& m)
    {
        const bool down = m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN;
        const bool up = m.message == WM_KEYUP || m.message == WM_SYSKEYUP;
        if (! down && ! up) return false;
        if (! inPluginWindow (m.hwnd)) return false;
        const int vk = (int) m.wParam;
        const juce::ScopedValueSetter<bool> guard (busy, true);
        if (up)
        {
            if (taken.erase (vk) == 0) return false;
            if (cb.onKeyUp) cb.onKeyUp();
            return true;
        }
        int flags = 0;
        if (GetKeyState (VK_SHIFT) < 0) flags |= juce::ModifierKeys::shiftModifier;
        if (GetKeyState (VK_CONTROL) < 0) flags |= juce::ModifierKeys::ctrlModifier;
        if (GetKeyState (VK_MENU) < 0 || (m.message == WM_SYSKEYDOWN && (m.lParam & (1 << 29)) != 0))
            flags |= juce::ModifierKeys::altModifier;
        const auto mapped = (juce::juce_wchar) (MapVirtualKeyW ((UINT) vk, MAPVK_VK_TO_CHAR) & 0x7fff);
        const bool extended = (m.lParam & (1 << 24)) != 0;
        auto key = pluginwindow::keyFromVirtualKey (vk, juce::ModifierKeys (flags), mapped, extended);
        if (! key.has_value() || ! cb.onKey || ! cb.onKey (*key)) return false;
        taken.insert (vk);
        return true;
    }

    Callbacks cb;
    HHOOK hook = nullptr;
    bool busy = false;
    std::set<int> taken;
    static inline Impl* current = nullptr;
};

bool PluginKeyHook::isSupported() { return true; }
#else
struct PluginKeyHook::Impl
{
    explicit Impl (Callbacks) {}
};

bool PluginKeyHook::isSupported() { return false; }
#endif

PluginKeyHook::PluginKeyHook (Callbacks c) : impl (std::make_unique<Impl> (std::move (c))) {}
PluginKeyHook::~PluginKeyHook() = default;
} // namespace campus
