// LKA Campus arrangement lanes: clips, tools, the smart cursor and every drag (Spec 9). AGPLv3.
#pragma once
#include "CampusLook.h"
#include "TimelineState.h"
#include "WaveformCache.h"
#include <GainLine.h>

namespace campus
{
class LaneCanvas final : public juce::Component,
                         public juce::DragAndDropTarget,
                         public juce::FileDragAndDropTarget
{
public:
    LaneCanvas (TimelineState&, WaveformCache&);

    /** Finds an audio-pool item's file (the song folder knows where). */
    std::function<juce::File (const AudioFile&)> resolveAudio;
    /** Files dropped from the desktop onto a lane. */
    std::function<void (const juce::StringArray& files, const juce::String& laneId, juce::int64 tick)> onFilesDropped;
    /** Double-click on a pattern clip (opens the step grid once it exists). */
    std::function<void (const juce::String& patternId)> onOpenPattern;
    /** Alt+double-click on a vocal track's comp (Spec 14): opens the pitch editor on it, or on the
        take whose lane was clicked (takeId), or on an audio clip elsewhere (clipId). */
    std::function<void (const juce::String& trackId, const juce::String& takeId, const juce::String& clipId)> onOpenPitch;
    /** Spec 17: open the clip FX strip for an audio clip or a comp FX range, pointing at an area
        of the screen. */
    std::function<void (const juce::String& ownerId, juce::Rectangle<int> screenArea)> onOpenClipFx;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

    /** Shift+right-click (or right-click in tools where it does not delete): the clip menu. */
    void showClipMenu (const juce::String& clipId);
    /** A mouse drag is under way: clips, comp edges, gain or automation. */
    bool isDragging() const { return drag != Drag::none || autoDrag != AutoDrag::none; }

private:
    enum class Drag { none, move, copy, trimStart, trimEnd, fadeIn, fadeOut, fadeCurveIn, fadeCurveOut,
                      range, box, slice, slip, paint, muteSweep, eraseSweep, audition, pan, zoomBox,
                      compSwipe, compBoundary, compFade, compSilence,
                      gainPoint, gainCurve, gainRange, gainReadout };

    struct Hit
    {
        int row = -1;
        int slot = -1;          // the lane the clip is on (see Slot)
        bool take = false;      // on a vocal track's take lane
        juce::ValueTree clip;
        juce::Rectangle<float> rect;
        bool isValid() const { return clip.isValid(); }
        /** Take lane clips move by their name bar; the rest of the body swipes the comp. */
        bool inNameBar (juce::Point<float> p) const { return p.y < rect.getY() + nameBarHeight; }
    };
    static constexpr float nameBarHeight = 13.0f;

    /** One lane clips sit on: a track's own lane, or one of a vocal track's take lanes. Moving
        a clip up or down steps through these, so clips go freely between take lanes and tracks. */
    struct Slot
    {
        int row = -1;
        juce::String laneId;    // a lane id, or a take id
        int y = 0, height = 0;  // content coordinates
        bool take = false;
    };

    /** How a clip looks while it is being dragged. */
    struct Preview { juce::int64 start = 0, end = 0; int row = -1; double fadeIn = -1, fadeOut = -1, curveIn = 2, curveOut = 2;
                     juce::ValueTree clip; /* set while moving or copying */ };

    std::vector<TimelineRow> rows() const { return state.layoutRows(); }
    std::vector<Slot> slotsOf (const std::vector<TimelineRow>&) const;
    int slotIndexAtY (const std::vector<Slot>&, float y) const;
    int slotOfLane (const std::vector<Slot>&, const juce::String& laneId) const;
    juce::Rectangle<float> slotRect (const std::vector<TimelineRow>&, const Slot&, juce::int64 start, juce::int64 end) const;
    int rowIndexAtY (const std::vector<TimelineRow>&, float y) const;
    juce::Rectangle<float> clipRect (const TimelineRow&, juce::int64 start, juce::int64 end) const;
    Hit hitTestClip (juce::Point<float>) const;
    bool hitsCurveDot (const Hit&, juce::Point<float>, bool& isFadeIn) const;
    FadeWidths fadeWidths (const Clip&) const;
    /** Which part of the clip the mouse is on, its fades' length handles included. */
    ClipZone zoneOf (const Hit&, juce::Point<float>) const;
    juce::int64 tickAt (float x) const { return (juce::int64) std::llround (state.view.xToTick (x)); }

    void beginMoveDrag (const Hit&, bool copy);
    void updateMoveDrag (const juce::MouseEvent&);
    void finishMoveDrag();
    void paintAt (const juce::MouseEvent&);
    void sweepAt (juce::Point<float>);
    void finishSlice();
    void updateBoxSelection();
    void updateCursorAndHelp (juce::Point<float>, const juce::ModifierKeys&);
    juce::String placeOnEmpty (const TimelineRow&, juce::int64 tick);

    /** `take` set: a take lane's clip, in the take's colour, with the parts the comp plays bright. */
    void drawClip (juce::Graphics&, const Clip&, const TimelineRow&, juce::Rectangle<float>, const Preview*, bool ghost,
                   const Take* take = nullptr);
    void drawPatternMiniature (juce::Graphics&, const Clip&, const Track&, juce::Rectangle<float>, juce::int64 start, juce::int64 end);
    // Waveforms (LaneCanvasWave.cpp): drawn at the screen's real pixel size, peaks light and
    // loudness (RMS) solid, left and right apart on tall clips.
    void drawWaveform (juce::Graphics&, const Clip&, juce::Rectangle<float>, juce::int64 start, juce::int64 end, juce::Colour,
                       float heightScale);
    /** heightScale: the track's waveform height (wavezoom), a picture setting only. */
    void paintWave (juce::Graphics&, const wave::Peaks&, juce::Rectangle<float> body, float x0, float x1,
                    const std::function<double (double x)>& fileSampleAt, const std::function<float (double x)>& gainAt,
                    juce::Colour, float heightScale);
    /** Song samples at a fractional tick (a pixel at deep zoom is less than two ticks). */
    static double samplesAtTick (const TempoMap&, double tick);
    void drawFades (juce::Graphics&, const Clip&, juce::Rectangle<float>, const Preview*);
    void drawComp (juce::Graphics&, const Track&, const TimelineRow&);

    // Take lanes and swipe comping (Spec 8): LaneCanvasComp.cpp
    void drawTakeLanes (juce::Graphics&, const TimelineRow&);
    void drawSwipePreview (juce::Graphics&, const TimelineRow&);
    void drawAudioWaveform (juce::Graphics&, const juce::String& audioId, juce::Rectangle<float>, juce::int64 fileStartOnTimeline, juce::Colour,
                            float heightScale, const Clip* withGain = nullptr);
    juce::Rectangle<float> takeLaneRect (const TakeLaneRow&, juce::int64 startSample, juce::int64 endSample) const;
    juce::int64 sampleAt (float x, bool noSnap) const;
    int compBoundaryAt (const TimelineRow&, juce::Point<float>, bool& onFadeHandle) const;
    bool compHover (juce::Point<float>, juce::MouseCursor&, juce::String& help);
    bool compMouseDown (const juce::MouseEvent&);
    bool compMouseDrag (const juce::MouseEvent&);
    bool compMouseUp (const juce::MouseEvent&);
    juce::String compTrack, compTake;
    int compIndex = -1;
    juce::int64 compA = 0, compB = 0, compDownExact = 0;
    std::pair<juce::String, int> hoverBoundary;

    // Clip gain line and clip FX marks (Spec 17): LaneCanvasGain.cpp
    struct GainTarget
    {
        juce::String clipId;
        juce::Rectangle<float> area;        // where the line is drawn (its height maps the levels)
        juce::int64 startSamples = 0;       // the clip's start on the timeline
        juce::int64 offset = 0, length = 0; // the clip's file range
        bool isValid() const { return clipId.isNotEmpty(); }
    };
    GainTarget gainTargetFor (const Clip&, juce::Rectangle<float> area) const;
    /** The clip whose line a click edits (line shown, Draw or Smart, upper half), or none. */
    GainTarget gainTargetAt (juce::Point<float>) const;
    /** The comp lane: the take clip playing under x (Spec 17: editing there edits that take). */
    GainTarget compGainTargetAt (const TimelineRow&, juce::Point<float>) const;
    float gainX (const GainTarget&, juce::int64 fileSample) const;
    juce::int64 gainFileAt (const GainTarget&, float x) const;
    float gainY (const GainTarget&, double db) const;
    double gainDbAt (const GainTarget&, float y) const;
    void drawGainLine (juce::Graphics&, const Clip&, const GainTarget&);
    void drawGainReadout (juce::Graphics&, const Clip&, juce::Rectangle<float> clipRect, bool take);
    juce::Rectangle<float> readoutRect (juce::Rectangle<float> clipRect, bool take) const;
    void drawFxBadge (juce::Graphics&, juce::Rectangle<float> clipRect);
    void drawCompGainAndFx (juce::Graphics&, const Track&, const TimelineRow&);
    juce::String fxRangeAt (const TimelineRow&, juce::Point<float>) const;
    bool readoutHit (juce::Point<float>, juce::String& clipId) const;
    bool gainHover (juce::Point<float>, const juce::ModifierKeys&, juce::MouseCursor&, juce::String& help);
    bool gainMouseDown (const juce::MouseEvent&);
    bool gainMouseDrag (const juce::MouseEvent&);
    bool gainMouseUp (const juce::MouseEvent&);
    bool gainDoubleClick (const juce::MouseEvent&);
    void showCompMenu (const TimelineRow&, juce::Point<float>);
    void openClipFx (const juce::String& ownerId, juce::Point<float> at);
    GainTarget gainEdit;
    int gainIndex = -1;
    gain::Line gainLineAtDown;
    double gainDbAtDown = 0.0;
    juce::String gainRangeTrack;
    std::map<juce::String, gain::Line> rangeOriginals; // clip id -> its line when a range drag began

    // Automation lanes (Spec 18): LaneCanvasAuto.cpp
    struct AutoHit
    {
        int row = -1;
        juce::String laneId;
        ParamRef ref;
        juce::Rectangle<float> area;      // the lane, in component coordinates
        bool isValid() const { return laneId.isNotEmpty(); }
    };
    AutoHit autoHitAt (juce::Point<float>) const;
    AutoHit autoHitForLane (const juce::String& laneId) const;
    float autoY (const AutoHit&, double norm) const;
    double autoNormAt (const AutoHit&, float y) const;
    /** The points a gesture edits: the lane's, or (inside an automation clip) the clip's shape. */
    struct AutoTarget { juce::String clipId; double offset = 0; autom::Points points; };
    AutoTarget autoTargetAt (const AutoHit&, double tick) const;
    void writeAutoTarget (const AutoHit&, const AutoTarget&, const juce::String& what);
    void drawAutoLanes (juce::Graphics&);
    void drawAutoLane (juce::Graphics&, const AutoHit&);
    bool autoHover (juce::Point<float>, const juce::ModifierKeys&, juce::MouseCursor&, juce::String& help);
    bool autoMouseDown (const juce::MouseEvent&);
    bool autoMouseDrag (const juce::MouseEvent&);
    bool autoMouseUp (const juce::MouseEvent&);
    bool autoDoubleClick (const juce::MouseEvent&);
    void showAutoRangeMenu (const AutoHit&);
    void showAutoSegmentMenu (const AutoHit&, const AutoTarget&, int segment);
    void showAutoClipMenu (const AutoHit&, const juce::String& clipId);
    void showAutoLaneMenu (const AutoHit&);
    enum class AutoDrag { none, point, line, curve, range, rangeMove, clipMove, clipCopy, freehand, newPoint };
    AutoDrag autoDrag = AutoDrag::none;
    AutoHit autoEdit;
    AutoTarget autoAtDown;
    int autoIndex = -1;
    double autoNormAtDown = 0, autoCurveAtDown = 0;
    juce::int64 autoClipStartAtDown = 0;
    std::map<juce::int64, double> freehand;
    juce::String autoHoverText;
    juce::Point<float> autoHoverPos;

    TimelineState& state;
    WaveformCache& waveforms;

    Drag drag = Drag::none;
    juce::Point<float> downPos, lastPos;
    juce::int64 downTick = 0;
    double panStartTick = 0.0;                    // the view when a middle-mouse pan began
    int panStartY = 0;
    std::map<juce::String, int> patternUses;      // pattern id -> clips playing it, for one paint
    int downRow = -1, downSlot = -1;
    bool dragMoved = false;
    juce::String anchorClipId;
    juce::int64 anchorStart = 0;
    juce::int64 dragDelta = 0;
    int rowDelta = 0;
    std::map<juce::String, Preview> previews;     // clip id -> where it would go
    std::set<juce::String> swept;                 // mute and delete sweeps touch each clip once
    bool sweepMuteTo = true;
    juce::String paintSource, paintLane;
    juce::int64 paintAnchor = 0, paintLength = 0;
    double curveAtDown = 0;
    float fadeGrabX = 0;                                   // from the mouse to the fade handle grabbed
    std::set<juce::String> selectionAtDown;
    juce::Rectangle<float> dragRect;
    juce::int64 dropTick = -1;
    int dropRow = -1;
    juce::String hoverClipId;
    std::array<juce::MouseCursor, 9> toolCursors;
};
} // namespace campus
