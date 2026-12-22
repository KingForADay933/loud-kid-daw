// LKA Campus auto-hiding browser tests: when the panel at the window's edge opens and closes.
// Headless. AGPLv3.
#include "../src/ui/EdgePanel.h"
#include <cstdio>

using campus::EdgePanel;

namespace
{
int* gChecks = nullptr;
int* gFailures = nullptr;

void expect (bool ok, const char* what)
{
    ++*gChecks;
    if (! ok)
    {
        ++*gFailures;
        std::printf ("  [FAIL] %s\n", what);
    }
}

/** Runs the panel at 60 Hz with the same input for `ms`. */
struct Rig
{
    EdgePanel panel;
    EdgePanel::Input in;
    std::uint32_t now = 0xffffff00u;   // the millisecond counter wraps round during the test

    void run (std::uint32_t ms)
    {
        for (std::uint32_t t = 0; t < ms; t += 16) { now += 16; in.nowMs = now; panel.update (in); }
    }
    void onEdge()  { in.overEdge = true;  in.overPanel = false; }
    void onPanel() { in.overEdge = false; in.overPanel = true; }
    void press()   { in.mouseDown = true; ++in.clicks; }
    void away()    { in.overEdge = false; in.overPanel = false; }
    void openByHover() { away(); run (50); onEdge(); run (400); onPanel(); run (50); }
};
} // namespace

void runEdgePanelTests (int& checks, int& failures)
{
    gChecks = &checks;
    gFailures = &failures;
    std::printf ("Auto-hide browser\n");
    {
        Rig r;
        r.onEdge(); r.run (80); r.away(); r.run (300);
        expect (! r.panel.isOpen(), "passing over the edge doesn't open it");
        r.onEdge(); r.run (250);
        expect (r.panel.isOpen(), "resting on the edge opens it");
        r.onPanel(); r.run (5000);
        expect (r.panel.isOpen(), "it stays while the mouse is on it");
        r.away(); r.run (200); r.onPanel(); r.run (50); r.away(); r.run (200);
        expect (r.panel.isOpen(), "slipping off for a moment doesn't close it");
        r.run (400);
        expect (! r.panel.isOpen(), "moving away closes it");
    }
    {
        Rig r;
        r.press(); r.onEdge(); r.run (1000);
        expect (! r.panel.isOpen(), "a drag to the edge doesn't open it");
    }
    {
        Rig r;
        r.openByHover();
        r.press(); r.run (50); r.away(); r.run (1000);
        expect (r.panel.isOpen(), "a press that began on it holds it open");
        r.in.dragging = true; r.run (16);
        expect (! r.panel.isOpen(), "dragging a sound off it gets it out of the way at once");
        r.onEdge(); r.run (1000);
        expect (! r.panel.isOpen(), "and it stays away during the drag");
        r.in.dragging = r.in.mouseDown = false; r.away(); r.run (50); r.onEdge(); r.run (400);
        expect (r.panel.isOpen(), "the edge opens it again after the drop");
    }
    {
        Rig r;
        r.openByHover();
        r.in.menuOpen = true; r.away(); r.press(); r.run (50); r.in.mouseDown = false; r.run (2000);
        expect (r.panel.isOpen(), "its menus hold it open");
        r.in.menuOpen = false; r.run (600);
        expect (! r.panel.isOpen(), "closing the menu away from it lets it close");
    }
    {
        Rig r;
        r.panel.show (true); r.away(); r.run (5000);
        expect (r.panel.isOpen(), "opened by a key, it stays with the mouse elsewhere");
        ++r.in.clicks; r.run (16);   // pressed and released between two updates
        expect (! r.panel.isOpen(), "a quick click elsewhere closes it");
    }
    {
        Rig r;
        r.panel.show (true); r.away(); r.in.menuOpen = true; r.run (50);
        ++r.in.clicks; r.in.menuOpen = false; r.run (1000);
        expect (r.panel.isOpen(), "picking from its menu isn't a click elsewhere");
    }
    {
        Rig r;
        r.openByHover();
        r.in.typing = true; r.run (50); r.in.typing = false; r.away(); r.run (2000);
        expect (r.panel.isOpen(), "after a search it stays for stepping through the results");
    }
    {
        Rig r;
        r.openByHover(); r.onEdge(); r.panel.hide(); r.run (1000);
        expect (! r.panel.isOpen(), "closed with the mouse on the edge, it doesn't spring back");
        r.away(); r.run (50); r.onEdge(); r.run (400);
        expect (r.panel.isOpen(), "leaving the edge and coming back opens it");
    }
}
