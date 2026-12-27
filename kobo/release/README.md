## Android with Audible on the Kobo Clara Colour

Adds an **Audible** button to the Kobo's menu. Tapping it starts Android with Audible; the Home button goes back to your books.
The Kobo's own system stays unchanged: only `.adds/android9` and `.adds/nm/audible` are added.

### You need
- A **Kobo Clara Colour** with **NickelMenu** installed ([pgaskin.net/NickelMenu](https://pgaskin.net/NickelMenu/)).
- About **2 GB free** on the Kobo.
- **Bluetooth headphones** (the Kobo has no speaker) and Wi-Fi.
- The **Audible app file (.apk)**, which you get yourself. It must be a single `.apk` (not `.apkm`/`.xapk`) that includes `armeabi-v7a`. Version 26.49.03 was tested.

### Install
1. Download **Kobo-Android-files.zip** and your computer's installer below into **Downloads**, and put the Audible `.apk` there too.
2. Connect the Kobo by USB and tap **Connect** on it.
3. Run the installer:
   - **Windows:** double-click `install-windows.bat`. If "Windows protected your PC" appears: **More info**, then **Run anyway**.
   - **Mac:** open `install-mac.zip`, then right-click `install-mac.command` and choose **Open** (needed once, because it is not from the App Store).
   - **Linux:** right-click `install-linux.sh` and choose **Run as a Program**, or run `bash ~/Downloads/install-linux.sh` in a terminal.
4. The installer finds the Kobo, copies everything, checks each file and ejects the Kobo (a few minutes).

### First start
Switch on Wi-Fi, connect your headphones, then tap **Audible** in the NickelMenu menu. The first start sets Android up and installs Audible.
It takes **about 5–10 minutes**, once. Then sign in to Audible. Later starts take about 20 seconds.

### Update
Run the installer again. Android's storage (your sign-in and downloads) is kept. The Audible file is only needed for a new install or to update Audible.

### Remove
Delete the folder `.adds/android9` and the file `.adds/nm/audible` on the Kobo.
