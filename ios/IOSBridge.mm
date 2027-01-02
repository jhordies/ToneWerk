// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 jhordies
//
// iOS bridge: clears the editor size constrainer after launch so JUCE's
// StandaloneFilterWindow can fill the screen, and injects a floating settings
// button that exposes BLE MIDI pairing and the MIDI device selector.
// This file is compiled only on iOS (the CMakeLists.txt includes it only there).

#if JUCE_IOS

#include "../source/PluginProcessor.h"
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#include <juce_audio_utils/juce_audio_utils.h>

namespace
{

// The content shown inside the CallOutBox: a "Connect Bluetooth MIDI" button
// above the MIDI-only AudioDeviceSelectorComponent.
class SettingsPanel : public juce::Component
{
public:
    explicit SettingsPanel (juce::AudioDeviceManager& deviceManager)
        : selector_ (deviceManager,
                     0, 0,   // no audio inputs shown
                     0, 0,   // no audio outputs shown
                     true,   // show MIDI inputs
                     false,  // no MIDI output selector
                     false,
                     false)
    {
        bleButton_.setButtonText ("Connect Bluetooth MIDI");
        bleButton_.onClick = []
        {
            juce::BluetoothMidiDevicePairingDialogue::open (nullptr, nullptr);
        };

        addAndMakeVisible (bleButton_);
        addAndMakeVisible (selector_);

        // Give the selector enough room to list several MIDI ports.
        setSize (340, 320);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (8);
        bleButton_.setBounds (area.removeFromTop (40));
        area.removeFromTop (8);
        selector_.setBounds (area);
    }

private:
    juce::TextButton                 bleButton_;
    juce::AudioDeviceSelectorComponent selector_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsPanel)
};

// A small gear button that floats over the top-right corner of the editor.
// It tracks the editor's size via ComponentListener so it stays anchored even
// when the window is resized (e.g. on device rotation).
//
// Lifetime: constructed with `new`; deletes itself when the editor is destroyed.
class SettingsOverlay : public juce::Component,
                        private juce::ComponentListener
{
public:
    static constexpr int kSize = 44; // minimum tap-target size in points

    static void attachTo (juce::AudioProcessorEditor& editor,
                          juce::AudioDeviceManager& deviceManager)
    {
        // Self-managing: deleted in componentBeingDeleted().
        new SettingsOverlay (editor, deviceManager);
    }

    void resized() override
    {
        button_.setBounds (getLocalBounds());
    }

private:
    SettingsOverlay (juce::AudioProcessorEditor& editor,
                     juce::AudioDeviceManager& deviceManager)
        : editor_ (editor), deviceManager_ (deviceManager)
    {
        button_.setButtonText (juce::CharPointer_UTF8 ("\xe2\x9a\x99")); // U+2699 ⚙
        button_.onClick = [this] { openSettings(); };
        addAndMakeVisible (button_);

        // Add as a child of the editor so hit-testing and z-order work correctly.
        editor_.addAndMakeVisible (this);
        editor_.addComponentListener (this);

        reanchor();
        setAlwaysOnTop (true);
    }

    ~SettingsOverlay() override
    {
        // Guard against double-remove: componentBeingDeleted() may have already
        // removed us before this destructor runs.
        if (!editorDeleted_)
            editor_.removeComponentListener (this);
    }

    void reanchor()
    {
        auto w = editor_.getWidth();
        setBounds (w - kSize - 8, 8, kSize, kSize);
    }

    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override
    {
        if (wasResized)
            reanchor();
    }

    void componentBeingDeleted (juce::Component&) override
    {
        editorDeleted_ = true;
        editor_.removeComponentListener (this);
        delete this;
    }

    void openSettings()
    {
        auto panel = std::make_unique<SettingsPanel> (deviceManager_);

        // Point the call-out at the button itself; nullptr parent → desktop window.
        auto& box = juce::CallOutBox::launchAsynchronously (
            std::move (panel),
            button_,
            nullptr);

        box.setDismissalMouseClicksAreAlwaysConsumed (true);
    }

    juce::AudioProcessorEditor&    editor_;
    juce::AudioDeviceManager&      deviceManager_;
    juce::TextButton               button_;
    bool                           editorDeleted_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsOverlay)
};

} // namespace

// ---------------------------------------------------------------------------

@interface ToneWerkIOSBridge : NSObject
@end

@implementation ToneWerkIOSBridge

// +initialize is called by the ObjC runtime before the class is first used.
// We post async so it fires after the editor is fully constructed.
+ (void)initialize
{
    if (self == [ToneWerkIOSBridge class])
    {
        juce::MessageManager::callAsync ([]
        {
            auto* holder = juce::StandalonePluginHolder::getInstance();
            if (holder == nullptr)
                return;

            auto* editor = holder->processor->getActiveEditor();
            if (editor == nullptr)
                return;

            editor->setConstrainer (nullptr);

            // The overlay manages its own lifetime via ComponentListener.
            SettingsOverlay::attachTo (*editor, holder->deviceManager);
        });
    }
}

@end

#endif // JUCE_IOS
