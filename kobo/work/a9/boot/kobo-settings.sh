#!/system/bin/sh
# kobo-settings.sh: Android settings that suit an e-ink Kobo, applied once Android has finished starting.
#  - no animations: every animation frame is a slow, ghosting e-ink refresh
#  - at most 6 idle apps kept in memory (Android's default is 32; the Kobo has 449 MB)
# a9boot restarts services that end, so this one sleeps afterwards instead of exiting.
# Wait until Android has finished starting: asking for the settings service before it exists makes the
# `cmd` helper crash (and each crash runs a slow crash dump while Android is still starting).
until [ "$(getprop sys.boot_completed)" = 1 ]; do sleep 1; done
# Once per Android storage, at its very first start (the installer's storage is empty): switch off what cannot work here. The wallpaper needs a graphics chip
# and would crash System UI again and again; LineageOS usage reports and the temporary-file clean-up only cost time. Android keeps this from then on.
FIRST=; if [ ! -f /data/kobo/setup-done ]; then FIRST=1
  for c in com.android.systemui/.ImageWallpaper com.android.launcher3 org.lineageos.lineageparts/.lineagestats.ReportingServiceManager org.lineageos.lineageparts/.lineagestats.StatsUploadJobService com.android.packageinstaller/.TemporaryFileManager; do
    pm disable "$c" 2>&1 | head -n 1 | sed 's/^/kobo-settings: /'; done
  mkdir -p /data/kobo && touch /data/kobo/setup-done
fi
# Apps the installer left (start-android.sh moved them here): install them before the app to open, which may be one of them. Each file goes once it is in.
# One that Android refuses is renamed .failed, so it is not tried at every start.
for f in /data/kobo/install/*.apk; do [ -f "$f" ] || continue; n=0
  until r=$(pm install -r "$f" 2>&1); echo "$r" | grep -q Success || [ $n -ge 2 ]; do sleep 10; n=$((n+1)); done
  echo "kobo-settings: installing ${f##*/}: $(echo "$r" | tail -n 1)"; echo "$r" | grep -q Success && rm -f "$f" || mv "$f" "$f.failed"; done
# The very first start ends here: Android stops and start-android.sh starts it again at once. In that start System UI waits until Audible is up ("late"),
# as at every later start; in this one it could not, and with Audible's own first start on top it stalled ("System UI isn't responding").
# Android writes the switched-off parts down about 10 s after the change: wait for that.
if [ -n "$FIRST" ]; then sleep 15; touch /data/kobo/restart; sync; echo "kobo-settings: Android is set up, it starts again"; kill $(pidof a9boot); sleep 600; fi
# First open the app named in android.conf (prop kobo.open): every second counts. Right after the start Android says it "does not exist" until its storage
# is unlocked. The settings below are kept from the start before, so they can wait until the app is up.
A=$(getprop kobo.open); n=0
while [ -n "$A" ] && [ $n -lt 80 ]; do case "$(am start -n "$A" 2>&1)" in *Error*|*Exception*) sleep 1; n=$((n+1));; *) echo "kobo-settings: opened $A"; break;; esac; done
# There is no home screen here, only an empty black page. When Audible is gone (Back on its first page, or a crash), a9screen says so: open it again.
if [ -n "$A" ]; then rm -f /dev/a9empty; mkfifo /dev/a9empty && chown 1000 /dev/a9empty && exec 3<>/dev/a9empty && ( while read x <&3; do sleep 1; echo "kobo-settings: Audible was gone, opening it again"; am start -n "$A" >/dev/null 2>&1; sleep 4; done ) & fi
# System UI (status bar, Back and Home) costs the start about 30 s, so it waits until the app is on the screen ("late" in android.conf). It always comes, after 2 minutes at the latest.
L=$(getprop kobo.late); if [ -n "$L" ]; then n=0; while [ ! -s /dev/a9up ] && [ $n -lt 60 ]; do sleep 2; n=$((n+1)); done; sleep 3
  # Audible with an account goes on working for a while after its first page. System UI in between got no processor time: "System UI isn't responding".
  # So wait until a third of the processor is free, twice in a row (90 seconds at most). The round Home button works before it can be seen (a9touch).
  free_() { set -- $(head -n 1 /proc/stat); echo $5; }
  n=0; c=0; while [ $c -lt 2 ] && [ $n -lt 45 ]; do i=$(free_); sleep 2; [ $(($(free_) - i)) -ge 130 ] && c=$((c+1)) || c=0; n=$((n+1)); done; echo "kobo-settings: calm after $((n*2)) s"
  n=0; until pm enable "$L" 2>&1 | grep -q enabled || [ $n -ge 20 ]; do sleep 3; n=$((n+1)); done; 
  # Android started an empty process for it at the beginning, which crashes when its parts appear later. End that one: Android starts a complete one by itself.
  P=$(pidof "$L"); [ -n "$P" ] && { kill -9 $P; sleep 4; }
  am startservice -n "$L/.SystemUIService" >/dev/null 2>&1; echo "kobo-settings: $L is on"; fi
# Nobody went through Android's first setup here, and until that is marked as done Android ignores every play and pause key: from headphones, and the one
# that a9touch sends before a nap. (Not device_provisioned: that would also bring the square button to life.)
n=0; until [ "$(settings get secure user_setup_complete 2>/dev/null)" = 1 ] || [ $n -ge 20 ]; do settings put secure user_setup_complete 1 2>/dev/null; n=$((n+1)); sleep 1; done; echo "kobo-settings: play and pause keys are on"
[ -n "$A" ] && sleep 60
until settings get global window_animation_scale 2>/dev/null | grep -qE '^([0-9.]+|null)$'; do sleep 3; done
for k in window_animation_scale transition_animation_scale animator_duration_scale; do settings put global $k 0; done
settings put global activity_manager_constants max_cached_processes=6
locksettings set-disabled true >/dev/null 2>&1      # no lock screen: at every start it put the screen to sleep after 15 seconds, before Audible was there
settings put secure doze_enabled 0                # no "ambient display"
settings put global stay_on_while_plugged_in 0    # Android keeps the screen on while charging, and takes a battery it cannot read for "charging"
settings put system screen_off_timeout 600000      # asleep after 10 minutes without a touch (was 1); the book goes on playing
# no tap and lock clicks: Android decodes all those little sounds at every start, and they would play in your headphones
# headphone loudness: Android starts at 5 of 15, which is very quiet. 9 is a careful guess (nobody has listened yet); the headphones have their own buttons for the rest
[ "$(settings get system volume_music_speaker)" = null ] && settings put system volume_music_speaker 9      # read at the next start
for k in sound_effects_enabled lockscreen_sounds_enabled haptic_feedback_enabled dtmf_tone; do settings put system $k 0; done
echo "kobo-settings: applied"
exec sleep 2147483647
