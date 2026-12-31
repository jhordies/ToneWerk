// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 jhordies
//
// iOS bridge: clears the editor size constrainer after launch so JUCE's
// StandaloneFilterWindow can fill the screen. Same pattern as AndroidBridge.cpp
// but uses the ObjC runtime — no Java activity needed.
// This file is compiled only on iOS (the CMakeLists.txt includes it only there).

#if JUCE_IOS

#include "../source/PluginProcessor.h"
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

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
            if (auto* holder = juce::StandalonePluginHolder::getInstance())
                if (auto* editor = holder->processor->getActiveEditor())
                    editor->setConstrainer (nullptr);
        });
    }
}

@end

#endif // JUCE_IOS
