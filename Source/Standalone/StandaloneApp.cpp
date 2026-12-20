#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#include "MidiMappingPanel.h"
#include "UI/Spora/SporaPalette.h"

namespace spora
{
struct MappingWindow final : juce::DocumentWindow
{
    explicit MappingWindow (StandaloneMidi& m)
        : DocumentWindow ("Spora MIDI Mapping", electronica::palette().background, closeButton), midi (m)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new MidiMappingPanel (m), true);
        centreWithSize (780, 670);
    }

    void closeButtonPressed() override
    {
        midi.cancelLearn();
        setVisible (false);
    }


    StandaloneMidi& midi;
};
class StandaloneWindow final : public juce::StandaloneFilterWindow
{
public:
    explicit StandaloneWindow (juce::PropertiesFile& settings)
        : StandaloneFilterWindow ("Spora", electronica::palette().background,
                                  std::make_unique<juce::StandalonePluginHolder> (&settings, false)),
          deviceAccess (getDeviceManager())
    {
        getDeviceManager().removeMidiInputDeviceCallback ({}, &pluginHolder->player);
        midi = std::make_unique<StandaloneMidi> (static_cast<SporaAudioProcessor&> (*getAudioProcessor()),
            deviceAccess, settings.getFile().getSiblingFile ("Spora-midi-mapping.xml"), true, &settings);
        // JUCE has no extension hook for the private stock Options button.
        for (auto* child : getChildren())
            if (auto* button = dynamic_cast<juce::TextButton*> (child))
                if (button->getButtonText() == "Options")
                    button->setVisible (false);
        juce::Component::addAndMakeVisible (options);
        options.onClick = [this] { showOptions(); };
        resized();
    }
    ~StandaloneWindow() override
    {
        mappingWindow.reset();
        midi.reset();
        // Holder teardown will remove its usual callback; leave its contract intact.
        getDeviceManager().addMidiInputDeviceCallback ({}, &pluginHolder->player);
    }
    void resized() override
    {
        StandaloneFilterWindow::resized();
        options.setBounds (8, 6, 72, getTitleBarHeight() - 8);
    }
    void showMapping()
    {
        if (! mappingWindow)
            mappingWindow = std::make_unique<MappingWindow> (*midi);
        mappingWindow->setVisible (true);
        mappingWindow->toFront (true);
    }
private:
    void showOptions()
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Audio/MIDI Settings...");
        menu.addItem (5, "MIDI Mapping...");
        menu.addSeparator();
        menu.addItem (2, "Save current state...");
        menu.addItem (3, "Load a saved state...");
        menu.addItem (4, "Reset to default state");
        juce::Component::SafePointer<StandaloneWindow> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&options), [safe] (int result)
        {
            if (! safe)
                return;
            if (result == 5)
                safe->showMapping();
            else if (result == 4)
            {
                // Preserve processor identity while the mapping/dialog references it.
                safe->pluginHolder->stopPlaying();
                for (auto* p : safe->getAudioProcessor()->getParameters())
                    p->setValueNotifyingHost (p->getDefaultValue());
                static_cast<SporaAudioProcessor*> (safe->getAudioProcessor())->requestPanic();
                safe->midi->rearm();
                safe->pluginHolder->startPlaying();
            }
            else
                safe->handleMenuResult (result);
        });
    }
    ManagedMidiDevices deviceAccess;
    juce::TextButton options { "Options" };
    std::unique_ptr<StandaloneMidi> midi;
    std::unique_ptr<MappingWindow> mappingWindow;
};

class StandaloneApp final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JucePlugin_Name; }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted (const juce::String&) override {}
    void initialise (const juce::String& commandLine) override
    {
        // Windows and the mapping panel are built before any editor exists, and
        // the shared components read the palette in their constructors.
        ui::installSporaPalette();

       #if JUCE_DEBUG
        if (commandLine.contains ("--editor-preview"))
        {
            // Visual verification without opening devices or writing app settings.
            previewProcessor = std::make_unique<SporaAudioProcessor>();
            auto* editor = previewProcessor->createEditor();
            if (commandLine.contains ("advanced"))
                if (auto* button = dynamic_cast<juce::TextButton*> (findByID (*editor, "sporaAdvancedPage")))
                    button->onClick();
            struct EditorPreviewWindow final : juce::DocumentWindow
            {
                EditorPreviewWindow() : DocumentWindow ("Spora Editor Preview", electronica::palette().background, closeButton) {}
                void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
            };
            previewWindow = std::make_unique<EditorPreviewWindow>();
            previewWindow->setUsingNativeTitleBar (true);
            // setContentOwned already sized the window to the editor; asking for
            // a fixed size here would stretch the editor and make the capture
            // disagree with what a host shows.
            previewWindow->setContentOwned (editor, true);
            previewWindow->centreWithSize (previewWindow->getWidth(), previewWindow->getHeight());
            previewWindow->setVisible (true);
            return;
        }
        if (commandLine.contains ("--midi-mapping-preview"))
        {
            // No audio initialisation or physical MIDI input in UI verification.
            previewProcessor = std::make_unique<SporaAudioProcessor>();
            previewDevices = std::make_unique<PreviewDevices>();
            previewMidi = std::make_unique<StandaloneMidi> (*previewProcessor, *previewDevices,
                juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("Spora-mapping-preview", ".xml"));
            previewWindow = std::make_unique<MappingWindow> (*previewMidi);
            previewWindow->setVisible (true);
            return;
        }
       #endif
        juce::PropertiesFile::Options opts;
        opts.applicationName = "Spora";
        opts.filenameSuffix = ".settings";
        opts.osxLibrarySubFolder = "Application Support";
        properties.setStorageParameters (opts);
        window = std::make_unique<StandaloneWindow> (*properties.getUserSettings());
        window->setVisible (true);
        if (commandLine.contains ("--midi-mapping"))
            window->showMapping();
    }
    void shutdown() override
    {
       #if JUCE_DEBUG
        previewWindow.reset();
        previewMidi.reset();
        previewDevices.reset();
        previewProcessor.reset();
       #endif
        window.reset();
        properties.saveIfNeeded();
    }

    void systemRequestedQuit() override
    {
        if (window)
            window->pluginHolder->savePluginState();
        quit();
    }

private:
   #if JUCE_DEBUG
    // The editor's controls live inside their section panels, so a preview
    // switch has to look deeper than the direct children.
    static juce::Component* findByID (juce::Component& parent, const juce::String& id)
    {
        for (auto* child : parent.getChildren())
        {
            if (child->getComponentID() == id)
                return child;

            if (auto* found = findByID (*child, id))
                return found;
        }

        return nullptr;
    }
   #endif

    juce::ApplicationProperties properties;
    std::unique_ptr<StandaloneWindow> window;
   #if JUCE_DEBUG
    struct PreviewDevices final : MidiDevices
    {
        juce::Array<juce::MidiDeviceInfo> list() override { return {}; }
        bool enabled (const juce::String&) override { return false; }
        void attach (const juce::String&, juce::MidiInputCallback*) override {}
        void detach (const juce::String&, juce::MidiInputCallback*) override {}
    };
    std::unique_ptr<SporaAudioProcessor> previewProcessor;
    std::unique_ptr<PreviewDevices> previewDevices;
    std::unique_ptr<StandaloneMidi> previewMidi;
    std::unique_ptr<juce::DocumentWindow> previewWindow;
   #endif
};
}
JUCE_CREATE_APPLICATION_DEFINE (spora::StandaloneApp)
