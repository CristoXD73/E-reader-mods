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
echo "kobo-settings: applied"
exec sleep 2147483647
