/* SwtdLink.h - SWTD Link: how a SWTD drum machine tells a host (D4WN) what it is made of.
 *
 * The plugin adds a child SWTDLINK to its saved state (getStateInformation). A host reads it from the state
 * and needs no other channel. Version 1:
 *
 *   <SWTDLINK version="1" daw="daw">
 *     <VOICE name="BASS DRUM" note="36" params="BD LEVEL|BD TUNE|..." len="16" steps="100,0,0,0,..."/>
 *     ...
 *   </SWTDLINK>
 *
 *   name    the voice's name, as on the panel
 *   note    the MIDI note that plays it
 *   params  the host names of its knobs (getParameterName), "|" between them; the host finds the knob by name
 *   len     the playing pattern's length for this voice, in steps
 *   steps   one velocity per step (1..127), 0 = no trig: the pattern that plays now
 *   steps may be empty: the machine has no pattern to hand over (the host keeps its own).
 *   daw / dawValue  the state property (on the state's top) that quiets the plugin's own sequencer and the value
 *           that does it ("mode" = "DAW", or "daw" = "1"). A host that plays the pattern itself sets it and loads
 *           the state back, once. A machine without such a mode leaves both out.
 *   dawParam / dawParamValue  the same done by a parameter instead (its host name and the 0..1 value to set),
 *           for machines whose sequencer mode is a knob (dawParam()).
 *
 * Change it here only (swtd-common), then copy it to every plugin (tools/sync.sh). */
#pragma once
#include <juce_data_structures/juce_data_structures.h>
#if JUCE_MODULE_AVAILABLE_juce_audio_processors
 #include <juce_audio_processors/juce_audio_processors.h>
#endif
#include <vector>

namespace swtd::link
{
struct Voice
{
    juce::String name;
    int note = 36;
    juce::StringArray params;
    int length = 16;
    std::vector<int> steps;   /* velocity per step, 0 = none */
};

inline const juce::Identifier tag { "SWTDLINK" };

/* plugin side: add to the state before it is saved */
inline juce::ValueTree make (const std::vector<Voice>& voices, const juce::String& dawProperty, const juce::String& dawValue)
{
    juce::ValueTree t (tag);
    t.setProperty ("version", 1, nullptr);
    if (dawProperty.isNotEmpty()) { t.setProperty ("daw", dawProperty, nullptr); t.setProperty ("dawValue", dawValue, nullptr); }
    for (auto& v : voices)
    {
        juce::ValueTree c ("VOICE");
        c.setProperty ("name", v.name, nullptr);
        c.setProperty ("note", v.note, nullptr);
        c.setProperty ("params", v.params.joinIntoString ("|"), nullptr);
        c.setProperty ("len", v.length, nullptr);
        juce::StringArray st;
        for (int x : v.steps) st.add (juce::String (x));
        c.setProperty ("steps", st.joinIntoString (","), nullptr);
        t.addChild (c, -1, nullptr);
    }
    return t;
}

/* plugin side: add to the state before it is saved (a ValueTree state, or an XmlElement one) */
inline void write (juce::ValueTree& state, const std::vector<Voice>& voices, const juce::String& dawProperty = {}, const juce::String& dawValue = "1")
{
    state.removeChild (state.getChildWithName (tag), nullptr);
    state.addChild (make (voices, dawProperty, dawValue), -1, nullptr);
}

inline void write (juce::XmlElement& state, const std::vector<Voice>& voices, const juce::String& dawProperty = {}, const juce::String& dawValue = "1")
{
    while (auto* old = state.getChildByName (tag.toString())) state.removeChildElement (old, true);
    if (auto x = make (voices, dawProperty, dawValue).createXml()) state.addChildElement (x.release());
}

/* plugin side, after write(): the sequencer goes quiet through a parameter (host name, 0..1 value) */
inline void dawParam (juce::XmlElement& state, const juce::String& paramName, float value)
{
    if (auto* t = state.getChildByName (tag.toString())) { t->setAttribute ("dawParam", paramName); t->setAttribute ("dawParamValue", (double) value); }
}

#if JUCE_MODULE_AVAILABLE_juce_audio_processors
/* the host names of a voice's knobs: every parameter whose id (split at '_') or name (split at spaces) holds one
   of the voice's words, e.g. {"kick"} finds kick_level, send_kick, col_kick; {"bd1"} finds "BD1 ATTACK" */
inline juce::StringArray knobs (juce::AudioProcessor& p, const juce::StringArray& words)
{
    juce::StringArray out;
    for (auto* prm : p.getParameters())
    {
        const juce::String name = prm->getName (128);
        juce::StringArray toks = juce::StringArray::fromTokens (name.toLowerCase(), " ", {});
        if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm))
            toks.addArray (juce::StringArray::fromTokens (w->paramID.toLowerCase(), "_", {}));
        for (auto& wd : words)
            if (toks.contains (wd.toLowerCase())) { out.addIfNotAlreadyThere (name); break; }
    }
    return out;
}
#endif

/* host side: the voices, empty when the plugin has no SWTD Link */
inline std::vector<Voice> read (const juce::ValueTree& state)
{
    std::vector<Voice> out;
    auto t = state.getChildWithName (tag);
    if (! t.isValid() || (int) t["version"] < 1) return out;
    for (auto c : t)
    {
        if (! c.hasType ("VOICE")) continue;
        Voice v;
        v.name = c["name"].toString();
        v.note = juce::jlimit (0, 127, (int) c["note"]);
        v.params = juce::StringArray::fromTokens (c["params"].toString(), "|", {});
        v.params.removeEmptyStrings();
        v.length = juce::jlimit (1, 512, (int) c.getProperty ("len", 16));
        for (auto& s : juce::StringArray::fromTokens (c["steps"].toString(), ",", {}))
            v.steps.push_back (juce::jlimit (0, 127, s.getIntValue()));
        out.push_back (std::move (v));
    }
    return out;
}

inline juce::String dawProperty (const juce::ValueTree& state) { return state.getChildWithName (tag)["daw"].toString(); }
inline juce::String dawValue (const juce::ValueTree& state) { return state.getChildWithName (tag).getProperty ("dawValue", "1").toString(); }
}
