#include "StandaloneMidi.h"

// Message-thread-only persistence and legacy migration. Kept separate from
// receiver lifetime and dispatch; no file operations enter the MIDI/audio path.
namespace spora
{
void StandaloneMidi::load()
{
    if (! file.existsAsFile()) return;
    if (file.getSize() > 65536) { saveError = "Mapping settings too large; ignored"; return; }
    juce::FileInputStream stream (file);
    juce::MemoryBlock bytes;
    stream.readIntoMemoryBlock (bytes, 65537);
    const auto text = juce::String::fromUTF8 (static_cast<const char*> (bytes.getData()), static_cast<int> (bytes.getSize()));
    if (stream.getStatus().failed() || bytes.getSize() > 65536 || text.containsIgnoreCase ("<!DOCTYPE"))
    { saveError = "Unreadable or unsupported mapping settings; ignored"; return; }
    auto xml = juce::XmlDocument::parse (text);
    if (! xml || ! xml->hasTagName ("MidiMapping") || xml->getStringAttribute ("version") != "1")
    { saveError = "Invalid mapping settings; ignored"; return; }
    selected = xml->getStringAttribute ("selected");
    if (selected.length() > 1024) selected.clear();
    for (auto* item : xml->getChildIterator())
    {
        if (! item->hasTagName ("Device") || profiles.size() >= 16) continue;
        const auto id = item->getStringAttribute ("id");
        if (id.isEmpty() || id.length() > 1024) continue;
        bool duplicate = false;
        for (const auto& p : profiles) if (p.id == id) duplicate = true;
        if (duplicate) continue;
        Profile p { id, mapping::emptyBindings() };
        for (auto* entry : item->getChildIterator())
        {
            const auto mode = entry->getStringAttribute ("mode");
            const auto noteText = entry->getStringAttribute ("note", "0");
            if (noteText != "0" && noteText != "1") continue;
            if (! entry->hasTagName ("Binding") || (mode != "pickup" && mode != "relativeTwosComplement" && mode != "hold" && mode != "toggle" && mode != "press")) continue;
            // Strict integer parsing: malformed text must not silently become CC0.
            const auto ch = entry->getStringAttribute ("channel"), cc = entry->getStringAttribute ("cc");
            if (ch.isEmpty() || cc.isEmpty() || ! ch.containsOnly ("0123456789") || ! cc.containsOnly ("0123456789")
                || ch.length() > 2 || cc.length() > 3) continue;
            mapping::Binding b { ch.getIntValue(), cc.getIntValue(), mode == "pickup" ? mapping::Mode::pickup : mode == "relativeTwosComplement" ? mapping::Mode::relative
                : mode == "hold" ? mapping::Mode::hold : mode == "toggle" ? mapping::Mode::toggle : mapping::Mode::press,
                entry->getBoolAttribute ("note") };
            if (! mapping::valid (b)) continue;
            bool occupied = false;
            for (const auto& old : p.bindings) if (old.channel == b.channel && old.cc == b.cc && old.note == b.note) occupied = true;
            if (occupied) continue;
            for (int i = 0; i < mapping::targetCount; ++i)
                if (entry->getStringAttribute ("parameter") == mapping::ids[i] && p.bindings[i].channel == 0 && mapping::validMode (i, b.mode, b.note)) p.bindings[i] = b;
        }
        profiles.push_back (std::move (p));
    }
    if (selected.isNotEmpty() && profile() == nullptr) selected.clear();
}
bool StandaloneMidi::save()
{
    juce::XmlElement xml ("MidiMapping");
    xml.setAttribute ("version", "1"); xml.setAttribute ("selected", selected);
    for (const auto& p : profiles)
    {
        auto* item = xml.createNewChildElement ("Device"); item->setAttribute ("id", p.id);
        for (int i = 0; i < mapping::targetCount; ++i)
        {
            const auto b = p.bindings[i]; if (! mapping::valid (b)) continue;
            auto* entry = item->createNewChildElement ("Binding");
            entry->setAttribute ("parameter", mapping::ids[i]); entry->setAttribute ("channel", b.channel);
            entry->setAttribute ("cc", b.cc); entry->setAttribute ("note", b.note);
            entry->setAttribute ("mode", b.mode == mapping::Mode::pickup ? "pickup" : b.mode == mapping::Mode::relative ? "relativeTwosComplement"
                : b.mode == mapping::Mode::hold ? "hold" : b.mode == mapping::Mode::toggle ? "toggle" : "press");
        }
    }
    if (xml.toString().getNumBytesAsUTF8() > 65536)
    { saveError = "Mapping settings exceed 64KiB; changes remain active"; return false; }
    juce::TemporaryFile temporary (file);
    const bool ok = file.getParentDirectory().createDirectory().wasOk()
        && xml.writeTo (temporary.getFile()) && temporary.overwriteTargetFileWithTemporary();
    saveError = ok ? juce::String {} : "Could not save mapping settings; changes remain active";
    return ok;
}
void StandaloneMidi::migrateLegacy (juce::PropertiesFile& legacy)
{
    const auto text = legacy.getValue ("midiMappingsV1");
    if (text.isEmpty()) return;
    if (text.getNumBytesAsUTF8() > 65536 || text.containsIgnoreCase ("<!DOCTYPE"))
    { saveError = "Legacy mapping settings unsupported; ignored"; return; }
    auto xml = juce::XmlDocument::parse (text);
    if (! xml || ! xml->hasTagName ("MidiMappings")) return;
    selected = legacy.getValue ("midiMappingDevice");
    if (selected.length() > 1024) selected.clear();
    for (auto* item : xml->getChildIterator())
    {
        const auto id = item->getStringAttribute ("id");
        if (! item->hasTagName ("Device") || id.isEmpty() || id.length() > 1024 || profiles.size() >= 16) continue;
        bool duplicate = false;
        for (const auto& p : profiles) duplicate |= p.id == id;
        if (duplicate) continue;
        Profile p { id, mapping::emptyBindings() };
        for (auto* entry : item->getChildIterator())
        {
            if (! entry->hasTagName ("Binding")) continue;
            const auto ch = entry->getStringAttribute ("channel"), cc = entry->getStringAttribute ("number");
            if (ch.isEmpty() || ch.length() > 2 || ! ch.containsOnly ("0123456789")
                || cc.isEmpty() || cc.length() > 3 || ! cc.containsOnly ("0123456789")) continue;
            for (int i = 0; i < mapping::targetCount; ++i)
            {
                if (entry->getStringAttribute ("target") != mapping::ids[i]) continue;
                const int oldMode = entry->getIntAttribute ("mode");
                if (oldMode < 1 || oldMode > 4) continue;
                const auto mode = i == mapping::panic ? mapping::Mode::press
                    : oldMode == 3 ? mapping::Mode::hold : oldMode == 4 ? mapping::Mode::toggle : mapping::Mode::pickup;
                mapping::Binding b { ch.getIntValue(), cc.getIntValue(), mode, entry->getBoolAttribute ("note") };
                if (! mapping::valid (b) || ! mapping::validMode (i, mode, b.note)) continue;
                bool occupied = false;
                for (const auto& old : p.bindings) occupied |= old.channel == b.channel && old.cc == b.cc && old.note == b.note;
                if (! occupied && p.bindings[i].channel == 0) p.bindings[i] = b;
            }
        }
        profiles.push_back (std::move (p));
    }
    if (save()) profiles.clear(); // normal loader now validates the new file
    // Keep old settings untouched as a recoverable migration source.
}
}
