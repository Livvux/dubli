// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginEditor.h"

#include "BinaryData.h"

#include "dubli/ParameterDescriptors.h"
#include "dubli/ScaleTables.h"
#include "dubli/Telemetry.h"

#include <iostream>

namespace dubli
{

/** A WebBrowserComponent that tells us when the page is ready, because
    emitEventIfBrowserIsVisible() must not be called before then. */
class DubliEditor::WebView : public juce::WebBrowserComponent
{
public:
    using juce::WebBrowserComponent::WebBrowserComponent;

    std::function<void()> onPageLoaded;

    void pageFinishedLoading (const juce::String& url) override
    {
        std::cerr << "[dubli] web view page loaded: " << url << std::endl;

        if (onPageLoaded != nullptr)
            onPageLoaded();
    }};

DubliEditor::DubliEditor (DubliProcessor& p)
    : AudioProcessorEditor (&p), dubliProcessor (p)
{
    const auto* descriptors = getParameterDescriptors();
    const auto count = getParameterCount();

    // Relays first: the web view refers to them, so they must outlive it.
    bindings.resize (static_cast<std::size_t> (count));

    for (int i = 0; i < count; ++i)
    {
        const auto& d = descriptors[i];
        auto& binding = bindings[static_cast<std::size_t> (i)];

        switch (d.kind)
        {
            case ParameterKind::floatRange:
                binding.slider = std::make_unique<juce::WebSliderRelay> (d.id);
                break;

            case ParameterKind::boolean:
                binding.toggle = std::make_unique<juce::WebToggleButtonRelay> (d.id);
                break;

            case ParameterKind::choice:
                binding.combo = std::make_unique<juce::WebComboBoxRelay> (d.id);
                break;
        }
    }

    auto options = juce::WebBrowserComponent::Options{}
                       .withNativeIntegrationEnabled()
                       .withResourceProvider ([this] (const auto& path) { return getResource (path); })
                       .withEventListener ("command", [this] (const auto& payload) { handleCommand (payload); });

   #if JUCE_WINDOWS
    // Only Windows needs an explicit backend, and only WebView2 supports the
    // resource provider there. Requesting webview2 on macOS makes
    // areOptionsSupported() return false even though the component would
    // happily fall back to WebKit.
    options = options.withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
                     .withWinWebView2Options (juce::WebBrowserComponent::Options::WinWebView2{}
                                                  .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory)));
   #endif

    for (auto& binding : bindings)
    {
        if (binding.slider != nullptr)
            options = options.withOptionsFrom (*binding.slider);

        if (binding.toggle != nullptr)
            options = options.withOptionsFrom (*binding.toggle);

        if (binding.combo != nullptr)
            options = options.withOptionsFrom (*binding.combo);
    }

    if (juce::WebBrowserComponent::areOptionsSupported (options))
    {
        webView = std::make_unique<WebView> (options);
        webView->onPageLoaded = [this]
        {
            pageLoaded = true;
            publishParameterTable();
            publishState();
        };

        addAndMakeVisible (*webView);
        webView->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());

        // Attachments after the web view, so they are destroyed before it.
        for (int i = 0; i < count; ++i)
        {
            const auto& d = descriptors[i];
            auto& binding = bindings[static_cast<std::size_t> (i)];

            auto* parameter = dubliProcessor.apvts.getParameter (d.id);

            if (parameter == nullptr)
                continue;

            if (binding.slider != nullptr)
                binding.sliderAttachment = std::make_unique<juce::WebSliderParameterAttachment> (
                    *parameter, *binding.slider, nullptr);
            else if (binding.toggle != nullptr)
                binding.toggleAttachment = std::make_unique<juce::WebToggleButtonParameterAttachment> (
                    *parameter, *binding.toggle, nullptr);
            else if (binding.combo != nullptr)
                binding.comboAttachment = std::make_unique<juce::WebComboBoxParameterAttachment> (
                    *parameter, *binding.combo, nullptr);
        }

        startTimerHz (30);
    }
    else
    {
        std::cerr << "[dubli] no web view backend available, showing the native panel" << std::endl;

        fallback.setJustificationType (juce::Justification::centred);
        fallback.setText ("The web view backend is not available on this system.\n"
                          "On Windows, install the Microsoft Edge WebView2 runtime.",
                          juce::dontSendNotification);
        addAndMakeVisible (fallback);
    }

    // Every tab fits without scrolling at 1040×740; a smaller screen gets what
    // fits on it. Read before the limits below resize the editor and store that.
    auto width  = dubliProcessor.editorWidth.load();
    auto height = dubliProcessor.editorHeight.load();

    if (width <= 0 || height <= 0)
    {
        width  = 1040;
        height = 740;

        if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            width  = juce::jmin (width,  display->userArea.getWidth()  * 9 / 10);
            height = juce::jmin (height, display->userArea.getHeight() * 8 / 10);
        }
    }

    // The interface reflows down to the minimum; the host resizes the window.
    setResizable (true, false);
    setResizeLimits (720, 480, 2560, 1600);
    setSize (juce::jlimit (720, 2560, width), juce::jlimit (480, 1600, height));
}

DubliEditor::~DubliEditor()
{
    stopTimer();
}

std::optional<DubliEditor::Resource> DubliEditor::getResource (const juce::String& path)
{
    auto make = [] (const char* data, int size, const char* mime) -> std::optional<Resource>
    {
        Resource resource;
        const auto* begin = reinterpret_cast<const std::byte*> (data);
        resource.data.assign (begin, begin + size);
        resource.mimeType = mime;
        return resource;
    };

    if (path == "/" || path == "/index.html")
        return make (BinaryData::index_html, BinaryData::index_htmlSize, "text/html");

    if (path == "/index.js")
        return make (BinaryData::index_js, BinaryData::index_jsSize, "text/javascript");

    return std::nullopt;
}

void DubliEditor::timerCallback()
{
    publishTelemetry();

    // The shell state changes rarely, so a few times a second is plenty.
    if (++stateTicks >= 8)
    {
        stateTicks = 0;
        publishState();
    }
}

void DubliEditor::publishParameterTable()
{
    if (webView == nullptr)
        return;

    const auto* descriptors = getParameterDescriptors();

    juce::Array<juce::var> table;

    for (int i = 0; i < getParameterCount(); ++i)
    {
        const auto& d = descriptors[i];

        auto* entry = new juce::DynamicObject();
        entry->setProperty ("id", d.id);
        entry->setProperty ("name", d.name);
        entry->setProperty ("kind", d.kind == ParameterKind::floatRange ? "slider"
                                   : d.kind == ParameterKind::boolean   ? "toggle"
                                                                        : "combo");

        if (d.kind == ParameterKind::floatRange)
        {
            entry->setProperty ("min", d.minValue);
            entry->setProperty ("max", d.maxValue);
        }

        table.add (juce::var (entry));
    }

    webView->emitEventIfBrowserIsVisible ("parameters", table);

    std::cerr << "[dubli] published the parameter table (" << table.size() << " entries)" << std::endl;
}

void DubliEditor::publishState()
{
    if (webView == nullptr || ! pageLoaded)
        return;

    const auto& shell = dubliProcessor.shellState();

    auto* object = new juce::DynamicObject();

    object->setProperty ("mode", shell.standalone ? "standalone" : "plugin");

    const auto toArray = [] (const auto& values)
    {
        juce::Array<juce::var> array;

        for (const auto& value : values)
            array.add (juce::var (value));

        return array;
    };

    const auto toStringArray = [] (const std::vector<std::string>& values)
    {
        juce::Array<juce::var> array;

        for (const auto& value : values)
            array.add (juce::var (juce::String (value)));

        return array;
    };

    object->setProperty ("inputDevices", toStringArray (shell.inputDevices));
    object->setProperty ("outputDevices", toStringArray (shell.outputDevices));
    object->setProperty ("inputChannels", toStringArray (shell.inputChannels));
    object->setProperty ("activeInputChannels", toArray (shell.activeInputChannels));
    object->setProperty ("sampleRates", toArray (shell.sampleRates));
    object->setProperty ("bufferSizes", toArray (shell.bufferSizes));

    object->setProperty ("inputDevice", juce::String (shell.inputDevice));
    object->setProperty ("outputDevice", juce::String (shell.outputDevice));
    object->setProperty ("sampleRate", shell.sampleRate);
    object->setProperty ("bufferSize", shell.bufferSize);
    object->setProperty ("inputLatencySamples", shell.inputLatencySamples);
    object->setProperty ("outputLatencySamples", shell.outputLatencySamples);

    juce::Array<juce::var> ports;

    for (const auto& [name, identifier] : shell.midiOutputs)
    {
        auto* port = new juce::DynamicObject();
        port->setProperty ("name", juce::String (name));
        port->setProperty ("identifier", juce::String (identifier));
        ports.add (juce::var (port));
    }

    object->setProperty ("midiOutputs", ports);
    object->setProperty ("midiOutput", juce::String (shell.midiOutput));

    object->setProperty ("presets", toStringArray (shell.presets));
    object->setProperty ("currentPreset", juce::String (shell.currentPreset));
    object->setProperty ("recording", shell.recording);
    object->setProperty ("calibrated", shell.calibrated);

    // The scale is a parameter rather than shell state, so work it out here.
    int classes[12] = {};
    const auto root = static_cast<int> (dubliProcessor.getParameterValue (paramScaleRoot));
    const auto type = static_cast<ScaleType> (static_cast<int> (dubliProcessor.getParameterValue (paramScaleType)));
    const auto count = scalePitchClasses (type, root, classes, 12);

    juce::Array<juce::var> scaleArray;

    for (int i = 0; i < count; ++i)
        scaleArray.add (classes[i]);

    object->setProperty ("scalePitchClasses", scaleArray);

    webView->emitEventIfBrowserIsVisible ("state", juce::var (object));
}

void DubliEditor::handleCommand (const juce::var& payload)
{
    auto* object = payload.getDynamicObject();

    if (object == nullptr)
        return;

    const auto type = object->getProperty ("type").toString();

    std::cerr << "[dubli] command from the interface: " << type << std::endl;

    if (type == "uiError")
    {
        std::cerr << "[dubli] interface error: " << object->getProperty ("message").toString() << std::endl;
        return;
    }

    if (type == "uiReady")
    {
        const auto missing = object->getProperty ("missing");

        if (missing.isArray() && missing.getArray()->size() > 0)
            std::cerr << "[dubli] interface ready, but the shell is missing: "
                      << missing.toString() << std::endl;
        else
            std::cerr << "[dubli] interface ready, every control is bound" << std::endl;

        return;
    }

    if (type == "requestState")
    {
        // The interface asks for everything it needs to draw itself; publishing
        // once at page load is not enough, because it may not be listening yet.
        publishParameterTable();
        publishState();
    }

    ShellCommand command;
    command.type = type.toStdString();

    if (type == "setInputDevice" || type == "setOutputDevice" || type == "loadPreset" || type == "savePreset")
        command.text = object->getProperty ("name").toString().toStdString();
    else if (type == "setMidiOutput")
        command.text = object->getProperty ("identifier").toString().toStdString();
    else if (type == "setSampleRate")
        command.number = static_cast<double> (object->getProperty ("rate"));
    else if (type == "setBufferSize")
        command.number = static_cast<double> (object->getProperty ("size"));
    else if (type == "setInputChannels")
        if (auto* channels = object->getProperty ("channels").getArray())
            for (const auto& channel : *channels)
                command.channels.push_back (static_cast<int> (channel));

    dubliProcessor.handleCommand (command);
    publishState();
}

void DubliEditor::publishTelemetry()
{
    if (webView == nullptr || ! pageLoaded)
        return;

    Telemetry telemetry;

    if (! dubliProcessor.getEngine().readTelemetry (telemetry))
        return;

    auto* object = new juce::DynamicObject();

    object->setProperty ("f0",        telemetry.f0Hz);
    object->setProperty ("confidence", telemetry.confidence);
    object->setProperty ("rmsDb",     telemetry.rmsDb);
    object->setProperty ("peakDb",    telemetry.peakDb);
    object->setProperty ("gate",      telemetry.gateOpen);
    object->setProperty ("bend",      telemetry.bendSemitones);
    object->setProperty ("latencyMs", telemetry.latencyMs);
    object->setProperty ("state",     static_cast<int> (telemetry.state));

    juce::Array<juce::var> held;

    for (int i = 0; i < telemetry.heldNoteCount && i < 4; ++i)
        held.add (telemetry.heldNotes[i]);

    object->setProperty ("held", held);

    webView->emitEventIfBrowserIsVisible ("telemetry", juce::var (object));
}

void DubliEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
}

void DubliEditor::resized()
{
    dubliProcessor.editorWidth  = getWidth();
    dubliProcessor.editorHeight = getHeight();

    if (webView != nullptr)
        webView->setBounds (getLocalBounds());

    fallback.setBounds (getLocalBounds());
}

} // namespace dubli
