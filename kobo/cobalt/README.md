# Cobalt on the real Kobo (installed 2026-12-14, version 0.3.73, SSH off)
- Remove Cobalt: plug in, tap Connect, then `/Users/cristo/kobo-android/kobo/cobalt/kobo setup --undo --volume /Volumes/KOBOeReader`
- Kobo's own software updates are blocked by these 2 lines in `.kobo/Kobo/Kobo eReader.conf`: `[Services]` and `UpgradeServiceUrl=https://api.kobobooks.com/1.0/UpgradeCheck/%1/%2/%3/9.9.99999/N0?v=%4` (since 14 Dec; before: http://127.0.0.1:9/..., which broke the reader's internet test, see android/OVERNIGHT.md). Delete them to allow updates again.
  Name read from libnickel 4.46 (ServiceSettings::getUpgradeServiceUrl, section "Services"); the Kobo has 4.45. Signing out or a factory reset can remove it.
- Backup from before: `/Users/cristo/kobo-android/kobo-backup-2026-12-14` (private: holds the Kobo account's login)
