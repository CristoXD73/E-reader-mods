#!/system/bin/sh
# kobo-settings.sh: Android settings that suit an e-ink Kobo, applied once Android has finished starting.
#  - no animations: every animation frame is a slow, ghosting e-ink refresh
#  - at most 6 idle apps kept in memory (Android's default is 32; the Kobo has 449 MB)
# a9boot restarts services that end, so this one sleeps afterwards instead of exiting.
# Wait until Android has finished starting: asking for the settings service before it exists makes the
# `cmd` helper crash (and each crash runs a slow crash dump while Android is still starting).
until [ "$(getprop sys.boot_completed)" = 1 ]; do sleep 5; done
until settings get global window_animation_scale 2>/dev/null | grep -qE '^([0-9.]+|null)$'; do sleep 3; done
for k in window_animation_scale transition_animation_scale animator_duration_scale; do settings put global $k 0; done
settings put global activity_manager_constants max_cached_processes=6
settings put system screen_off_timeout 600000      # asleep after 10 minutes without a touch (was 1); the book goes on playing
# no tap and lock clicks: Android decodes all those little sounds at every start, and they would play in your headphones
# headphone loudness: Android starts at 5 of 15, which is very quiet. 9 is a careful guess (nobody has listened yet); the headphones have their own buttons for the rest
[ "$(settings get system volume_music_speaker)" = null ] && settings put system volume_music_speaker 9      # read at the next start
for k in sound_effects_enabled lockscreen_sounds_enabled haptic_feedback_enabled dtmf_tone; do settings put system $k 0; done
echo "kobo-settings: applied"
# Open the app named in android.conf (prop kobo.open). Right after the start Android says it "does not exist" until its storage is unlocked.
A=$(getprop kobo.open); n=0
while [ -n "$A" ] && [ $n -lt 40 ]; do case "$(am start -n "$A" 2>&1)" in *Error*|*Exception*) sleep 2; n=$((n+1));; *) echo "kobo-settings: opened $A"; break;; esac; done
exec sleep 2147483647
