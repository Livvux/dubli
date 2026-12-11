// SPDX-License-Identifier: AGPL-3.0-only
#include "ParameterLayout.h"

#include "dubli/ParameterDescriptors.h"

namespace dubli
{

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    const auto* descriptors = getParameterDescriptors();

    for (int i = 0; i < getParameterCount(); ++i)
    {
        const auto& d = descriptors[i];
        const juce::ParameterID parameterId { d.id, 1 };

        switch (d.kind)
        {
            case ParameterKind::floatRange:
                if (d.step > 0.0f)
                {
                    layout.add (std::make_unique<juce::AudioParameterInt> (
                        parameterId, d.name,
                        static_cast<int> (d.minValue), static_cast<int> (d.maxValue),
                        static_cast<int> (d.defaultValue),
                        juce::AudioParameterIntAttributes().withLabel (d.unit)));
                }
                else
                {
                    // JUCE prints seven decimals for a continuous range, which is
                    // what every host would show in its automation lanes.
                    const auto unit = juce::String (d.unit);
                    const auto decimals = unit == "dB" ? 1 : unit.isEmpty() ? 2 : 0;

                    layout.add (std::make_unique<juce::AudioParameterFloat> (
                        parameterId, d.name,
                        juce::NormalisableRange<float> (d.minValue, d.maxValue), d.defaultValue,
                        juce::AudioParameterFloatAttributes()
                            .withLabel (unit)
                            .withStringFromValueFunction ([decimals] (float value, int length)
                            {
                                const auto text = juce::String (value, decimals);
                                return length > 0 ? text.substring (0, length) : text;
                            })));
                }
                break;

            case ParameterKind::boolean:
                layout.add (std::make_unique<juce::AudioParameterBool> (
                    parameterId, d.name, d.defaultValue > 0.5f));
                break;

            case ParameterKind::choice:
            {
                juce::StringArray choices;

                for (int c = 0; c < d.numChoices; ++c)
                    choices.add (d.choices[c]);

                layout.add (std::make_unique<juce::AudioParameterChoice> (
                    parameterId, d.name, choices, static_cast<int> (d.defaultValue)));
                break;
            }
        }
    }

    return layout;
}

} // namespace dubli
