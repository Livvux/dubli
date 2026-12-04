// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include "PluginProcessor.h"

#include <memory>
#include <optional>
#include <vector>

namespace dubli
{

/** The plugin's editor: a web view that renders engine telemetry and edits
    every parameter through JUCE's parameter relays, with a native panel to fall
    back on when no web view backend is available.

    The web view is a view only. All state lives in the processor, so closing
    and reopening the editor loses nothing and never interrupts processing. */
class DubliEditor : public juce::AudioProcessorEditor,
                    private juce::Timer
{
public:
    explicit DubliEditor (DubliProcessor&);
    ~DubliEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using Resource = juce::WebBrowserComponent::Resource;

    class WebView;

    struct Binding
    {
        std::unique_ptr<juce::WebSliderRelay>       slider;
        std::unique_ptr<juce::WebToggleButtonRelay> toggle;
        std::unique_ptr<juce::WebComboBoxRelay>     combo;

        std::unique_ptr<juce::WebSliderParameterAttachment>       sliderAttachment;
        std::unique_ptr<juce::WebToggleButtonParameterAttachment> toggleAttachment;
        std::unique_ptr<juce::WebComboBoxParameterAttachment>     comboAttachment;
    };

    void timerCallback() override;
    std::optional<Resource> getResource (const juce::String& path);
    void publishTelemetry();
    void publishState();
    void publishParameterTable();
    void handleCommand (const juce::var& payload);

    /** Named to avoid shadowing AudioProcessorEditor's own `processor` member. */
    DubliProcessor& dubliProcessor;

    /** Declared before the web view so the relays outlive it. */
    std::vector<Binding> bindings;

    std::unique_ptr<WebView> webView;
    bool pageLoaded = false;
    int stateTicks = 0;

    juce::Label fallback;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DubliEditor)
};

} // namespace dubli
