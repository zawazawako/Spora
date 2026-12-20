#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#include "MidiMappingPanel.h"
#include "UI/Spora/SporaPalette.h"

namespace spora
{
// MIDI Mapping 設定パネルを収める独立ウィンドウ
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
// Standalone のメインウィンドウ。標準の Options ボタンを差し替えて MIDI Mapping 項目を足す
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
        // 標準の Options ボタンは非公開で拡張フックがないため、非表示にして自前ボタンへ置き換える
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
        // StandalonePluginHolder の破棄処理が標準コールバックを外すため、先に元へ戻しておく
        getDeviceManager().addMidiInputDeviceCallback ({}, &pluginHolder->player);
    }
    void resized() override
    {
        StandaloneFilterWindow::resized();
        options.setBounds (8, 6, 72, getTitleBarHeight() - 8);
    }
    // MIDI Mapping ウィンドウを表示して前面に出す
    void showMapping()
    {
        if (! mappingWindow)
            mappingWindow = std::make_unique<MappingWindow> (*midi);
        mappingWindow->setVisible (true);
        mappingWindow->toFront (true);
    }
private:
    // Options メニューを開く。MIDI Mapping 追加とデフォルト復帰時の安全リセットを行う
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
                // マッピング画面が参照し続けるため、プロセッサを作り直さず値と状態だけ初期化する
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

// Standalone アプリケーションのエントリポイント
class StandaloneApp final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JucePlugin_Name; }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted (const juce::String&) override {}
    void initialise (const juce::String& commandLine) override
    {
        // ウィンドウやマッピング画面はエディタより先に作られるため、ここで先にパレットを適用する
        ui::installSporaPalette();

       #if JUCE_DEBUG
        if (commandLine.contains ("--editor-preview"))
        {
            // デバイスを開かず設定も書き換えずにエディタの見た目を検証するプレビューモード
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
            // setContentOwned がエディタ本来のサイズに合わせるため、そのサイズをそのまま使う
            previewWindow->setContentOwned (editor, true);
            previewWindow->centreWithSize (previewWindow->getWidth(), previewWindow->getHeight());
            previewWindow->setVisible (true);
            return;
        }
        if (commandLine.contains ("--midi-mapping-preview"))
        {
            // オーディオ初期化や実機 MIDI 入力なしで MIDI Mapping 画面を検証するプレビューモード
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
    // 各コントロールはセクションパネルの子として配置されるため、子階層まで再帰探索する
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
