cd /Users/cristo/kobo-android/kobo; for v in A B C; do cp build/conf-$v work/a9/boot/android.conf; bin/launchbench $v; done; cp build/conf-A work/a9/boot/android.conf; echo done
