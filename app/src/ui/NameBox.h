#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace campus::namebox
{
/** Every box that names something (a track, take, pattern, row, tag, new vocal track, export file)
    opens the same way: it has the keys and its whole text is selected, so typing replaces the name
    at once. Enter confirms and Esc cancels; each caller wires those up for its own box.

    Focus is taken now and again on the next turn of the message loop, because the popup menu or
    double-click that opened the box (or a dialog entering its modal state) can still move focus
    after the box appears, which on Windows left the old name unselected and the keys elsewhere.
    The second pass leaves the box alone if the user has already typed into it. */
inline void focusAndSelectAll (juce::TextEditor& box)
{
    box.setSelectAllWhenFocused (true);
    if (box.isShowing()) box.grabKeyboardFocus();
    box.selectAll();

    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<juce::TextEditor> (&box), original = box.getText()]
    {
        if (sp == nullptr || ! sp->isShowing() || sp->getText() != original) return;
        if (! sp->hasKeyboardFocus (false)) sp->grabKeyboardFocus();
        sp->selectAll();
    });
}

/** For a dialog made with AlertWindow::addTextEditor: call right after enterModalState. The
    dialog's buttons carry Enter and Esc, and its boxes pass those keys up to them. */
inline void focusAndSelectAll (juce::AlertWindow& dialog, const juce::String& boxName)
{
    if (auto* box = dialog.getTextEditor (boxName))
        focusAndSelectAll (*box);
}

/** An inline name box (track and take headers, tempo): Enter or clicking away commits, Esc
    cancels. Whichever comes first wins, so Esc followed by the box losing focus as it closes can
    never commit the half-typed name. A focus loss that has already been undone (the box got the
    keys back, as focusAndSelectAll does when a menu steals them while the box opens) is ignored,
    so the box doesn't close itself before the user can type. */
inline void wireCommitCancel (juce::TextEditor& box, std::function<void (bool commit)> finish)
{
    auto done = std::make_shared<bool> (false);
    auto once = [done, finish = std::move (finish)] (bool commit)
    {
        if (*done) return;
        *done = true;
        finish (commit);
    };
    box.onReturnKey = [once] { once (true); };
    box.onEscapeKey = [once] { once (false); };
    box.onFocusLost = [once, sp = juce::Component::SafePointer<juce::TextEditor> (&box)]
    {
        if (sp != nullptr && sp->hasKeyboardFocus (false)) return;
        once (true);
    };
}
} // namespace campus::namebox
