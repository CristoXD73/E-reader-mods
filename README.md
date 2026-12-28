# E-reader mods

A new life for the **Xteink X4 Pro**: my own firmware, an app to send it anything, a map to find it, and an iPhone app to control it. There's also Android with Audible for the Kobo Clara Colour.

<p align="center">
  <img src="xteink/pictures/updating-screen.gif" width="800" alt="The update screen: an animated brain scan next to the word Updating and a percentage">
  <br>
  <sub>Even the updates are nice to look at.</sub>
</p>

**[Light while charging](#it-keeps-you-company-while-it-charges)** · **[Updates](#updates-worth-watching)** · **[Send to Xteink](#send-to-xteink)** · **[Find my Xteink](#find-my-xteink)** · **[iPhone app](#iphone-app)** · **[On the reader](#on-the-reader)** · **[Try it](#try-it)** · **[Kobo](#kobo-clara-colour)**

## It keeps you company while it charges

Most e-readers go dark on the charger. This one doesn't. Plug it in and let it sleep, and the front light stays on with your sleep picture glowing on the desk or nightstand.

<p align="center">
  <img src="xteink/pictures/sleep-pair-lit.png" width="640" alt="The same octopus sleep picture twice: dark without the light, and lit up while plugged in">
</p>

Unplug it and the light goes out, but the picture stays, because e-ink needs no power to hold an image. You can use any picture you like, and you can switch the charging light off if you want a dark room.

## Updates worth watching

New versions arrive over Wi-Fi, with no cable. While one installs, a brain scan slowly turns on the screen beside the percentage, and touch is switched off so nothing gets in the way.

That's the animation at the top of this page.

## Send to Xteink

Send books, pictures, comics and fonts to the reader from your computer's browser. Files are made to fit the screen before they go across.

<p align="center">
  <img src="xteink/pictures/send-app.png" width="820" alt="Three screens of the Send app: the connected reader, the lyric poster maker, and a page of small reading apps">
</p>

- **Send almost anything:** EPUB, PDF, Word documents, comics, photos and fonts.
- **Make sleep screens:** lyric posters, work badges, book covers, to-do lists and more, with a preview on a drawing of the reader.
- **Follow your manga:** add the sites you read, then download chapters or send them straight over.
- **Track your reading:** highlights, reading goals and habits.

## Find my Xteink

Left it somewhere? While it sleeps, the reader sends out a small Bluetooth signal that passing iPhones can pick up, the way an AirTag does. The app puts those sightings on a map.

<p align="center">
  <img src="xteink/pictures/find-my.png" width="600" alt="Two screens of Find my Xteink: the last known place on a dark map, and a numbered trail of the last ten places">
  <br>
  <sub>Shown with made-up places. Map data © OpenStreetMap contributors.</sub>
</p>

- **Last known place**, with the battery level and how exact the location is
- **A trail** of the last ten places
- **Ping** flashes the reader's light, since it has no speaker
- **Wake** keeps it on for ten minutes
- **Directions** open in Apple Maps

It's a separate app, so the reader doesn't show up in Apple's own Find My.

## iPhone app

Xteink Companion talks to the reader directly over Wi-Fi, so your computer can stay off.

<p align="center">
  <img src="xteink/pictures/iphone-app.png" width="600" alt="Two screens of the iPhone app: sending files, and controlling the reader with a live picture of its screen">
  <br>
  <sub>Running in the iPhone simulator.</sub>
</p>

- **Send** books, pictures, comics and fonts from your phone
- **Control** the reader with a live picture of its screen: turn pages, go home, sleep, or change the light
- **Find** the last place your phone was near it
- **Name** your reader whatever you like

The app is in private testing and isn't on the App Store.

## On the reader

The firmware is built on [CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader) 2.1.0.

<p align="center">
  <img src="xteink/pictures/wallpapers-row.png" width="820" alt="The apps page with four different wallpapers: a light bar, a street lamp, a koi and a field">
</p>

- **Desk:** a big clock, your current book, this week's reading time, and sunrise and sunset. Your bookshelf is one page behind it.
- **Wallpapers:** four to choose from for the apps page, separate from your sleep picture.
- **Manga:** reads folders and `.cbz` files, or connects to your own Komga, Kavita or Calibre server.
- **Wordle:** the word of the day, with the next week saved for when you're offline.
- **My Words:** hold any word in a book to see what it means, and keep a list of the ones you looked up.
- **German:** a small flash card game. It [runs in a browser](german-cards/README.md) too.

## Try it

The full package isn't out yet. It will bring together the firmware, the charging light, the update screen and the apps. Here's where each part stands:

| Part | Now |
|---|---|
| Mac simulator | [Download it](https://github.com/CristoXD73/E-reader-mods/releases/download/x4-pro-simulator-v1.0/X4-Pro-Simulator-mac.zip) (needs an Apple chip) |
| Firmware: Desk, Manga, Wordle, My Words, German | [Code and build steps](xteink/README.md) |
| Charging light, update screen, wallpapers | Coming with the full package |
| Send to Xteink, Find my Xteink, iPhone app | Coming with the full package |

**Before you install anything on a real reader,** [back it up and check whether it's locked](xteink/ARRIVAL.md). Installing on a locked reader can break it for good.

## Kobo Clara Colour

Adds an **Audible** button to the Kobo's menu. It starts Android 9 with Audible, and the Home button takes you back to your books. Kobo's own software isn't changed.

**[Install guide for Windows, Mac and Linux](kobo/release/README.md)** · [Downloads](https://github.com/CristoXD73/E-reader-mods/releases/tag/v1.0) · [What else is in the Kobo folder](kobo/README.md)

## Credits

Built with [CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader), its [simulator](https://github.com/crosspoint-reader/crosspoint-simulator) and [NickelMenu](https://pgaskin.net/NickelMenu/). The flash cards have [their own credits](german-cards/LICENSES.md).

This is a personal project. It isn't connected to Xteink, Kobo, Apple, Audible or The New York Times.
