// LKA Campus: File > Export (Spec 12, "The export panel"). Pressing Export with nothing changed
// gives the right file for most users: the whole song through Honor Roll, 24-bit WAV at the
// song's rate, dithered, with an automatic tail, in Exports/ inside the song folder. AGPLv3.
#pragma once
#include "CampusLook.h"
#include "Exporter.h"
#include "Tips.h"

namespace campus
{
class ExportPanel final : public juce::Component, private juce::Timer
{
public:
    struct Context
    {
        SongDocument* doc = nullptr;
        juce::File songFolder;               // empty for a song never saved
        juce::String songName;
        engine::ProcessorFactory factory;
        exporting::RenderRange loop, selection; // song samples (empty when there is none)
        juce::int64 contentEnd = 0;
        std::function<void()> beforeRender;  // stop playback, write VST3 state into the song
        decltype (engine::SnapshotOptions::clipProcessor) clipProcessor;   // inline VPitch (Spec 14)
    };

    explicit ExportPanel (Context);
    ~ExportPanel() override;

    /** Opens the panel in its own window. */
    static void show (Context);

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    enum class Stage { settings, rendering, done };
    void timerCallback() override;
    void loadSettings (const exporting::ExportSettings&);
    exporting::ExportSettings readSettings() const;
    juce::File targetFile() const;
    void startExport();
    void beginRender (const juce::File& target);
    void finishRender();
    void setStage (Stage);
    void updateEnablement();
    void close();

    Context ctx;
    Stage stage = Stage::settings;
    juce::Label rangeLabel, whatLabel, formatLabel, rateLabel, rateValue, ditherLabel, tailLabel, speedLabel, fileLabel, folderValue;
    juce::ComboBox range, what, format, tail, speed;
    juce::ToggleButton dither { "On" }, showInFolder { "Show in folder after export" };
    juce::Slider tailSeconds;
    juce::TextEditor fileName;
    juce::TextButton chooseFolder { "Folder..." }, exportButton { "Export" }, cancelButton { "Cancel" },
                     copyButton { "Copy" }, showButton { "Show in folder" };
    double progress = 0.0;
    juce::ProgressBar progressBar { progress };
    juce::Label timeLeft;
    juce::TextEditor report;
    juce::String customFolder;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<Exporter> exporter;
    juce::File lastFile;
    juce::TooltipWindow tipWindow { this, tips::delayMs };   // the Export window is its own window
};
} // namespace campus
