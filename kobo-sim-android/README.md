
## This copy: Kobo's real kernel
This copy runs Kobo's own unmodified 4.9.77 kernel from firmware 4.46. `device/kernel-parts/` holds the stand-in screen, touch and disk drivers (simdrv) and the board description.
Not simulated: the Wi-Fi/Bluetooth chip (its drivers are hidden), processor speed control (touch speed-up is switched off), sound, the front light, e-paper ghosting. Free memory reads about 100 MB higher than on the real device.
