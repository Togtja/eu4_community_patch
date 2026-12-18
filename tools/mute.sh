# Sourced by the test scripts: the game started by this script plays into a silent sink of its own, so a test does
# not play the game's music on the speakers. EU4CP_SOUND=1 keeps the sound. Needs pactl (PulseAudio or PipeWire's
# pulse server); without it the sound stays on.
EU4CP_MUTE_MODULE=""
mute_start() {
    [ "${EU4CP_SOUND:-0}" = 1 ] && return 0
    command -v pactl >/dev/null || return 0
    local name="eu4cp_mute_$$"
    EU4CP_MUTE_MODULE=$(pactl load-module module-null-sink "sink_name=$name" \
        "sink_properties=device.description=eu4cp-test-mute" 2>/dev/null) || return 0
    export PULSE_SINK="$name"
}
mute_stop() {
    [ -n "$EU4CP_MUTE_MODULE" ] && pactl unload-module "$EU4CP_MUTE_MODULE" 2>/dev/null
    EU4CP_MUTE_MODULE=""
    return 0
}
