// LKA Campus: the export panel. AGPLv3.
#include "ExportPanel.h"
#include "NameBox.h"

namespace campus
{
using namespace exporting;

namespace
{
juce::Font font (float size, bool bold = false) { return lkc::Fonts::body (size, bold); }

class ExportWindow final : public juce::DocumentWindow
{
public:
    explicit ExportWindow (std::unique_ptr<ExportPanel> panel)
        : juce::DocumentWindow ("Export", Pal::surface(), juce::DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (panel.release(), true);
        setResizable (false, false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }
    void closeButtonPressed() override
    {
        // Cancel deletes the partial file (the panel's destructor cancels a render in progress).
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<ExportWindow> (this)] { delete sp.getComponent(); });
    }
};
} // namespace

void ExportPanel::show (Context c)
{
    auto panel = std::make_unique<ExportPanel> (std::move (c));
    auto* raw = panel.get();
    new ExportWindow (std::move (panel));   // deletes itself when closed
    namebox::focusAndSelectAll (raw->fileName);
}

ExportPanel::ExportPanel (Context c) : ctx (std::move (c))
{
    auto label = [this] (juce::Label& l, const juce::String& text)
    {
        l.setText (text, juce::dontSendNotification);
        l.setFont (font (13.0f, true));
        l.setColour (juce::Label::textColourId, Pal::muted());
        addAndMakeVisible (l);
    };
    label (rangeLabel, "Range"); label (whatLabel, "What"); label (formatLabel, "Format"); label (rateLabel, "Sample rate");
    label (ditherLabel, "Dither"); label (tailLabel, "Tail"); label (speedLabel, "Speed"); label (fileLabel, "File");

    range.addItemList ({ "Whole song", "Loop range", "Selection" }, 1);
    range.setItemEnabled (2, ! ctx.loop.isEmpty());
    range.setItemEnabled (3, ! ctx.selection.isEmpty());
    what.addItemList ({ "Master (after Honor Roll)", "Mix only (before the master's inserts)" }, 1);
    format.addItemList ({ "WAV 16-bit", "WAV 24-bit", "WAV 32-bit float" }, 1);
    tail.addItemList ({ "Auto", "Off", "Fixed" }, 1);
    speed.addItemList ({ "Faster than real time", "Real time" }, 1);
    for (auto* cb : { &range, &what, &format, &tail, &speed })
    {
        cb->onChange = [this] { updateEnablement(); };
        addAndMakeVisible (*cb);
    }
    tailSeconds.setSliderStyle (juce::Slider::IncDecButtons);
    tailSeconds.setRange (0.5, 30.0, 0.5);
    tailSeconds.setTextValueSuffix (" s");
    tailSeconds.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 60, 24);
    addAndMakeVisible (tailSeconds);

    const auto sr = ctx.doc != nullptr ? ctx.doc->getSong().getSampleRate() : 48000;
    rateValue.setText ("The song's rate, " + juce::String (sr / 1000.0, sr == 44100 ? 1 : 0) + " kHz", juce::dontSendNotification);
    rateValue.setFont (font (13.0f));
    addAndMakeVisible (rateValue);
    addAndMakeVisible (dither);
    fileName.setFont (font (13.0f));
    fileName.onTextChange = [this] { updateEnablement(); };
    addAndMakeVisible (fileName);
    folderValue.setFont (font (11.0f));
    folderValue.setColour (juce::Label::textColourId, Pal::muted());
    addAndMakeVisible (folderValue);
    addAndMakeVisible (chooseFolder);
    addAndMakeVisible (showInFolder);
    addAndMakeVisible (exportButton);
    addAndMakeVisible (cancelButton);
    addChildComponent (progressBar);
    addChildComponent (timeLeft);
    report.setMultiLine (true);
    report.setReadOnly (true);
    report.setFont (font (14.0f));
    addChildComponent (report);
    addChildComponent (copyButton);
    addChildComponent (showButton);

    // Hover tips: the choices whose names don't say enough on their own.
    auto tip = [] (juce::SettableTooltipClient& c, const juce::String& text) { c.setTooltip (text); };
    tip (range, "What part of the song to export: the whole song, the loop range, or the selected time");
    tip (what, "Master: the finished sound, through the master's inserts (Honor Roll). Mix only: before them, to master elsewhere");
    tip (format, "24-bit suits most uses; 16-bit for CDs and older players; 32-bit float keeps every peak for more mixing");
    tip (dither, "Dither smooths the step down to 16 or 24 bits. Leave it on unless the file goes back into a mix");
    tip (tail, "Tail: extra time after the end so reverbs and delays ring out. Auto waits for silence");
    tip (tailSeconds, "How long the fixed tail is, in seconds");
    tip (speed, "Faster than real time is usual. Real time is for plug-ins that only work while playing");
    tip (fileName, "The file's name (.wav is added)");
    tip (chooseFolder, "Pick the folder to export to (Exports in the song folder unless you choose)");
    tip (showInFolder, "Open the folder in Explorer when the export is done");
    tip (exportButton, "Export the file with these settings");
    tip (cancelButton, "Close without exporting, or stop an export in progress (deletes the partial file)");
    tip (copyButton, "Copy the loudness report as text");
    tip (showButton, "Show the exported file in Explorer");

    chooseFolder.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Export to", targetFile().getParentDirectory());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult() != juce::File()) { customFolder = fc.getResult().getFullPathName(); updateEnablement(); }
        });
    };
    exportButton.onClick = [this] { startExport(); };
    cancelButton.onClick = [this]
    {
        if (stage == Stage::rendering && exporter != nullptr) { exporter->cancel(); exporter.reset(); stopTimer(); setStage (Stage::settings); return; }
        close();
    };
    copyButton.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (report.getText()); };
    showButton.onClick = [this] { lastFile.revealToUser(); };

    loadSettings (ExportSettings::fromVar (ctx.doc != nullptr ? ctx.doc->getSong().state[P::exportSettings] : juce::var()));
    setSize (560, 470);
    setStage (Stage::settings);
}

ExportPanel::~ExportPanel()
{
    stopTimer();
    if (exporter != nullptr && ! exporter->isFinished()) exporter->cancel();
}

void ExportPanel::loadSettings (const ExportSettings& s)
{
    auto r = s.range;
    if ((r == ExportSettings::Range::loop && ctx.loop.isEmpty()) || (r == ExportSettings::Range::selection && ctx.selection.isEmpty()))
        r = ExportSettings::Range::song;
    range.setSelectedId ((int) r + 1, juce::dontSendNotification);
    what.setSelectedId (s.mixOnly ? 2 : 1, juce::dontSendNotification);
    format.setSelectedId (s.bits == 16 ? 1 : s.bits == 32 ? 3 : 2, juce::dontSendNotification);
    dither.setToggleState (s.dither, juce::dontSendNotification);
    tail.setSelectedId ((int) s.tail + 1, juce::dontSendNotification);
    tailSeconds.setValue (s.tailSeconds, juce::dontSendNotification);
    speed.setSelectedId (s.realTime ? 2 : 1, juce::dontSendNotification);
    customFolder = s.folder;
    showInFolder.setToggleState (s.showInFolder, juce::dontSendNotification);
    fileName.setText (defaultFileName (ctx.songName, s.mixOnly).upToLastOccurrenceOf (".wav", false, true), false);
    updateEnablement();
}

ExportSettings ExportPanel::readSettings() const
{
    ExportSettings s;
    s.range = (ExportSettings::Range) juce::jlimit (0, 2, range.getSelectedId() - 1);
    s.mixOnly = what.getSelectedId() == 2;
    s.bits = format.getSelectedId() == 1 ? 16 : format.getSelectedId() == 3 ? 32 : 24;
    s.dither = dither.getToggleState();
    s.tail = (ExportSettings::Tail) juce::jlimit (0, 2, tail.getSelectedId() - 1);
    s.tailSeconds = tailSeconds.getValue();
    s.realTime = speed.getSelectedId() == 2;
    s.folder = customFolder;
    s.showInFolder = showInFolder.getToggleState();
    return s;
}

juce::File ExportPanel::targetFile() const
{
    juce::File dir = customFolder.isNotEmpty() ? juce::File (customFolder)
                   : ctx.songFolder != juce::File() ? ctx.songFolder.getChildFile ("Exports")
                   : juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Campus Exports");
    auto name = safeFileName (fileName.getText().trim().isEmpty() ? defaultFileName (ctx.songName, readSettings().mixOnly) : fileName.getText());
    if (! name.endsWithIgnoreCase (".wav")) name << ".wav";
    return dir.getChildFile (name);
}

void ExportPanel::updateEnablement()
{
    // The default name follows Master / Mix only until the user types their own.
    const auto master = defaultFileName (ctx.songName, false).upToLastOccurrenceOf (".wav", false, true);
    const auto mix = defaultFileName (ctx.songName, true).upToLastOccurrenceOf (".wav", false, true);
    const auto want = what.getSelectedId() == 2 ? mix : master;
    if ((fileName.getText() == master || fileName.getText() == mix) && fileName.getText() != want)
        fileName.setText (want, false);
    dither.setEnabled (format.getSelectedId() != 3);
    tailSeconds.setEnabled (tail.getSelectedId() == 3);
    const auto f = targetFile();
    folderValue.setText (ctx.songFolder != juce::File() && f.isAChildOf (ctx.songFolder)
                             ? f.getRelativePathFrom (ctx.songFolder).replaceCharacter ('\\', '/')
                             : f.getFullPathName(),
                         juce::dontSendNotification);
}

void ExportPanel::setStage (Stage s)
{
    stage = s;
    const bool settings = s == Stage::settings, rendering = s == Stage::rendering, done = s == Stage::done;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &rangeLabel, &whatLabel, &formatLabel, &rateLabel, &rateValue, &ditherLabel,
                                                                        &tailLabel, &speedLabel, &fileLabel, &folderValue, &range, &what, &format,
                                                                        &tail, &speed, &dither, &tailSeconds, &fileName, &chooseFolder, &showInFolder })
        c->setVisible (settings);
    exportButton.setVisible (settings);
    progressBar.setVisible (rendering);
    timeLeft.setVisible (rendering);
    report.setVisible (done);
    copyButton.setVisible (done);
    showButton.setVisible (done);
    cancelButton.setButtonText (done ? "Close" : "Cancel");
    resized();
    repaint();
}

void ExportPanel::startExport()
{
    if (ctx.doc == nullptr || ctx.factory == nullptr)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Export").withMessage ("Export needs the audio engine, which is off in this window.").withButton ("OK", 0), nullptr);
        return;
    }
    const auto target = targetFile();
    if (target.exists())
    {
        // Spec 12: never overwrite without asking.
        auto sp = juce::Component::SafePointer<ExportPanel> (this);
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Export")
                                          .withMessage (target.getFileName() + " already exists.")
                                          .withButton ("Replace it", 1)
                                          .withButton ("Keep both", 2)
                                          .withButton ("Cancel", 0),
                                      [sp, target] (int r)
        {
            if (sp == nullptr) return;
            if (r == 1) sp->beginRender (target);
            else if (r == 2) sp->beginRender (freeFile (target));
        });
        return;
    }
    beginRender (target);
}

void ExportPanel::beginRender (const juce::File& target)
{
    const auto s = readSettings();
    SongEditor (*ctx.doc).setExportSettings (s.toVar());   // Spec 12: saved with the song
    if (ctx.beforeRender) ctx.beforeRender();

    Exporter::Job job;
    job.doc = ctx.doc;
    job.songFolder = ctx.songFolder;
    job.factory = ctx.factory;
    job.clipProcessor = ctx.clipProcessor;
    job.settings = s;
    job.range = rangeFor (s.range, ctx.contentEnd, ctx.loop, ctx.selection);
    job.target = target;
    exporter = std::make_unique<Exporter> (job);
    if (auto r = exporter->begin(); r.failed())
    {
        exporter.reset();
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Export").withMessage (r.getErrorMessage()).withButton ("OK", 0), nullptr);
        return;
    }
    lastFile = target;
    progress = 0.0;
    setStage (Stage::rendering);
    startTimerHz (30);
}

void ExportPanel::timerCallback()
{
    if (exporter == nullptr) { stopTimer(); return; }
    const bool more = exporter->renderSome (25);
    progress = exporter->getProgress();
    const double left = exporter->getSecondsLeft();
    timeLeft.setText (left < 0 ? juce::String ("Starting...") : "About " + formatDuration (left) + " left", juce::dontSendNotification);
    if (! more) finishRender();
}

void ExportPanel::finishRender()
{
    stopTimer();
    const auto result = exporter->getResult();
    const auto rep = exporter->getReport();
    exporter.reset();
    if (result.failed())
    {
        setStage (Stage::settings);
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Export").withMessage (result.getErrorMessage()).withButton ("OK", 0), nullptr);
        return;
    }
    report.setText (rep.toText(), false);
    setStage (Stage::done);
    if (readSettings().showInFolder) lastFile.revealToUser();
}

void ExportPanel::close()
{
    if (auto* w = findParentComponentOfClass<juce::DocumentWindow>()) w->closeButtonPressed();
}

void ExportPanel::paint (juce::Graphics& g)
{
    g.fillAll (Pal::surface());
    g.setColour (Pal::text());
    g.setFont (font (18.0f, true));
    const auto title = stage == Stage::done ? "Exported" : stage == Stage::rendering ? "Exporting..." : "Export the song";
    g.drawText (title, getLocalBounds().reduced (18, 14).removeFromTop (26), juce::Justification::centredLeft);
}

void ExportPanel::resized()
{
    auto r = getLocalBounds().reduced (18, 14);
    r.removeFromTop (36);
    auto buttons = r.removeFromBottom (32);
    cancelButton.setBounds (buttons.removeFromRight (100));
    buttons.removeFromRight (8);
    exportButton.setBounds (buttons.removeFromRight (120));
    showButton.setBounds (buttons.removeFromLeft (130));
    buttons.removeFromLeft (8);
    copyButton.setBounds (buttons.removeFromLeft (80));
    r.removeFromBottom (10);

    if (stage == Stage::settings)
    {
        auto row = [&] (juce::Label& l) { auto rr = r.removeFromTop (30); r.removeFromTop (6); l.setBounds (rr.removeFromLeft (110)); return rr; };
        range.setBounds (row (rangeLabel).removeFromLeft (220));
        what.setBounds (row (whatLabel));
        format.setBounds (row (formatLabel).removeFromLeft (220));
        rateValue.setBounds (row (rateLabel));
        dither.setBounds (row (ditherLabel).removeFromLeft (120));
        auto t = row (tailLabel);
        tail.setBounds (t.removeFromLeft (120));
        t.removeFromLeft (8);
        tailSeconds.setBounds (t.removeFromLeft (130));
        speed.setBounds (row (speedLabel).removeFromLeft (220));
        auto f = row (fileLabel);
        chooseFolder.setBounds (f.removeFromRight (90));
        f.removeFromRight (6);
        fileName.setBounds (f);
        auto fv = r.removeFromTop (18);
        fv.removeFromLeft (110);
        folderValue.setBounds (fv);
        r.removeFromTop (8);
        showInFolder.setBounds (r.removeFromTop (26).withTrimmedLeft (106));
    }
    else if (stage == Stage::rendering)
    {
        auto mid = r.withSizeKeepingCentre (r.getWidth(), 60);
        progressBar.setBounds (mid.removeFromTop (28));
        mid.removeFromTop (6);
        timeLeft.setBounds (mid);
    }
    else
    {
        report.setBounds (r);
    }
}
} // namespace campus
