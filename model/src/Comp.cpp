// LKA Campus session model: comp segment rules. AGPLv3.
#include "Comp.h"
#include <algorithm>

namespace campus::Comp
{
std::vector<CompSegment> normalise (std::vector<CompSegment> in)
{
    in.erase (std::remove_if (in.begin(), in.end(), [] (const CompSegment& s) { return s.length <= 0; }), in.end());
    std::stable_sort (in.begin(), in.end(), [] (const CompSegment& a, const CompSegment& b) { return a.start < b.start; });

    std::vector<CompSegment> out;
    for (auto s : in)
    {
        if (! out.empty())
        {
            auto& last = out.back();
            if (s.start > last.end())
                out.push_back ({ last.end(), s.start - last.end(), {}, -1 }); // inner gap = silence
            else if (s.start < last.end())
            {
                // Overlap: the later segment wins its range (callers normally avoid this).
                const auto cut = last.end() - s.start;
                if (cut >= last.length) out.pop_back();
                else last.length -= cut;
            }
        }
        if (! out.empty() && out.back().take == s.take && out.back().end() == s.start)
            out.back().length += s.length;
        else
            out.push_back (s);
    }

    while (! out.empty() && out.front().take.isEmpty()) out.erase (out.begin());
    while (! out.empty() && out.back().take.isEmpty())  out.pop_back();
    return out;
}

std::vector<CompSegment> assign (std::vector<CompSegment> segments, juce::int64 start, juce::int64 length,
                                 const juce::String& take)
{
    if (length <= 0)
        return normalise (std::move (segments));

    const auto end = start + length;
    std::vector<CompSegment> out;
    for (auto& s : segments)
    {
        if (s.end() <= start || s.start >= end)
        {
            out.push_back (s);
            continue;
        }
        if (s.start < start)
            out.push_back ({ s.start, start - s.start, s.take, s.fade });
        if (s.end() > end)
            out.push_back ({ end, s.end() - end, s.take, -1 }); // a new cut: default crossfade
    }
    out.push_back ({ start, length, take, -1 });
    return normalise (std::move (out));
}

std::vector<CompSegment> silenceTake (std::vector<CompSegment> segments, const juce::String& take)
{
    for (auto& s : segments)
        if (s.take == take)
            s.take = {};
    return normalise (std::move (segments));
}

std::vector<CompSegment> moveBoundary (std::vector<CompSegment> s, size_t index, juce::int64 position, juce::int64 minLength)
{
    if (index == 0 || index >= s.size() || s[index - 1].end() != s[index].start)
        return s;
    minLength = juce::jmax<juce::int64> (1, minLength);
    const auto lo = s[index - 1].start + minLength;
    const auto hi = s[index].end() - minLength;
    if (hi < lo) return s;
    const auto p = juce::jlimit (lo, hi, position);
    const auto end = s[index].end();
    s[index - 1].length = p - s[index - 1].start;
    s[index].start = p;
    s[index].length = end - p;
    return s;
}

int segmentAt (const std::vector<CompSegment>& s, juce::int64 position)
{
    for (size_t i = 0; i < s.size(); ++i)
        if (position >= s[i].start && position < s[i].end())
            return (int) i;
    return -1;
}

std::vector<CompSegment> insertTime (const std::vector<CompSegment>& in, juce::int64 at, juce::int64 length)
{
    if (length <= 0) return in;
    std::vector<CompSegment> out;
    for (auto s : in)
    {
        if (s.end() <= at) out.push_back (s);
        else if (s.start >= at) { s.start += length; out.push_back (s); }
        else
        {
            out.push_back ({ s.start, at - s.start, s.take, s.fade });
            out.push_back ({ at + length, s.end() - at, s.take, -1 });
        }
    }
    return normalise (out);
}

std::vector<CompSegment> deleteTime (const std::vector<CompSegment>& in, juce::int64 start, juce::int64 end)
{
    if (end <= start) return in;
    const auto len = end - start;
    std::vector<CompSegment> out;
    for (auto s : in)
    {
        const auto a = s.start, b = s.end();
        // The parts before and after the deleted range, the after part pulled back.
        if (a < start) out.push_back ({ a, juce::jmin (b, start) - a, s.take, s.fade });
        if (b > end)
        {
            const auto from = juce::jmax (a, end);
            out.push_back ({ from - len, b - from, s.take, from == a ? s.fade : -1 });
        }
    }
    return normalise (out);
}

std::vector<CompSegment> copyRange (const std::vector<CompSegment>& in, juce::int64 start, juce::int64 end, juce::int64 to)
{
    auto out = assign (in, to, end - start, {});
    for (auto& s : in)
    {
        const auto a = juce::jmax (start, s.start), b = juce::jmin (end, s.end());
        if (b > a && s.take.isNotEmpty())
            out = assign (out, to + (a - start), b - a, s.take);
    }
    return out;
}

bool isValid (const std::vector<CompSegment>& s)
{
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i].length <= 0) return false;
        if (i > 0 && s[i].start != s[i - 1].end()) return false;
        if (i > 0 && s[i].take == s[i - 1].take) return false;
    }
    return s.empty() || (s.front().take.isNotEmpty() && s.back().take.isNotEmpty());
}
} // namespace campus::Comp
