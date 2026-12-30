// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#if JUCE_ANDROID
#include "../../source/PluginProcessor.h"
#include <jni.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

// Removes the resize constrainer from the editor so it doesn't fight JUCE's
// setFullScreen(true) on Android. Called from ToneWerkActivity.onCreate via JNI
// once the JUCE message loop is running; callAsync defers until the editor exists.
extern "C" JNIEXPORT void JNICALL
Java_eu_geekaboo_tonewerk_ToneWerkActivity_nativeClearEditorConstrainer (JNIEnv*, jobject)
{
    juce::MessageManager::callAsync ([]
    {
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            if (auto* editor = holder->processor->getActiveEditor())
                editor->setConstrainer (nullptr);
    });
}

extern "C" JNIEXPORT void JNICALL
Java_eu_geekaboo_tonewerk_ToneWerkActivity_nativeShowAudioSettings (JNIEnv*, jobject)
{
    juce::MessageManager::callAsync ([]
    {
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            holder->showAudioSettingsDialog();
    });
}

// Closes the topmost modal DialogWindow (audio/MIDI settings).
extern "C" JNIEXPORT void JNICALL
Java_eu_geekaboo_tonewerk_ToneWerkActivity_nativeDismissDialog (JNIEnv*, jobject)
{
    juce::MessageManager::callAsync ([]
    {
        for (int i = juce::Component::getNumCurrentlyModalComponents() - 1; i >= 0; --i)
        {
            if (auto* dw = dynamic_cast<juce::DialogWindow*> (
                    juce::Component::getCurrentlyModalComponent (i)))
            {
                dw->closeButtonPressed();
                return;
            }
        }
        auto& desktop = juce::Desktop::getInstance();
        for (int i = desktop.getNumComponents() - 1; i >= 0; --i)
        {
            if (auto* dw = dynamic_cast<juce::DialogWindow*> (desktop.getComponent (i)))
            {
                dw->closeButtonPressed();
                return;
            }
        }
    });
}
#endif
